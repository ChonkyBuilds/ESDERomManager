#include "ui/MediaCompareDialog.hpp"

#include "adb/AdbClient.hpp"
#include "app/AppSettings.hpp"
#include "util/ShellQuote.hpp"
#include "util/Format.hpp"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImageReader>
#include <QLabel>
#include <QMessageBox>
#include <QPromise>
#include <QPushButton>
#include <QUrl>
#include <QVBoxLayout>
#include <QtConcurrent>

#include <functional>

namespace
{
bool isVideo(const QString& path)
{
    static const QStringList exts = {QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("avi"), QStringLiteral("webm"),
                                     QStringLiteral("mov"), QStringLiteral("m4v"), QStringLiteral("wmv"), QStringLiteral("flv"),
                                     QStringLiteral("mpg"), QStringLiteral("mpeg"), QStringLiteral("ogv")};
    return exts.contains(QFileInfo(path).suffix().toLower());
}

// 1 when both files hold the same bytes, 0 when they differ, -1 when one cannot be read or stop() said so.
int compareFiles(const QString& a, const QString& b, const std::function<bool()>& stop)
{
    QFile fa(a), fb(b);
    if (!fa.open(QIODevice::ReadOnly) || !fb.open(QIODevice::ReadOnly))
        return -1;
    if (fa.size() != fb.size())
        return 0;
    while (!fa.atEnd())
    {
        if (stop())
            return -1;
        const QByteArray chunk = fa.read(1 << 20);
        if (chunk.isEmpty() || fb.read(chunk.size()) != chunk)
            return 0;
    }
    return 1;
}
} // namespace

MediaPreviewCache::MediaPreviewCache()
    : m_closing(std::make_shared<std::atomic_bool>(false))
{
    m_pool.setMaxThreadCount(2);
}

MediaPreviewCache::~MediaPreviewCache()
{
    // Running pulls write into the folder: stop them before it is removed.
    m_closing->store(true);
    m_pool.waitForDone();
    m_dir.reset();
}

QString MediaPreviewCache::dir()
{
    if (!m_dir)
        m_dir = std::make_unique<QTemporaryDir>(QDir::tempPath() + QStringLiteral("/ESDERomManager-preview-XXXXXX"));
    return m_dir->isValid() ? m_dir->path() : QString();
}

MediaCompareDialog::MediaCompareDialog(const MediaCompareRequest& request, MediaPreviewCache* cache, QWidget* parent)
    : QDialog(parent)
    , m_request(request)
    , m_cache(cache)
{
    setWindowTitle(QStringLiteral("Compare media"));
    auto* layout = new QVBoxLayout(this);

    auto* title = new QLabel(request.title, this);
    QFont f = title->font();
    f.setPointSizeF(f.pointSizeF() * 1.2);
    f.setBold(true);
    title->setFont(f);
    title->setWordWrap(true);
    title->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(title);

    auto* sides = new QHBoxLayout;
    sides->addWidget(createSide(m_local, QStringLiteral("Desktop")));
    sides->addWidget(createSide(m_device, QStringLiteral("Device")));
    layout->addLayout(sides, 1);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Close, this);
    m_close = buttons->button(QDialogButtonBox::Close);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    connect(m_local.sync, &QPushButton::clicked, this, &MediaCompareDialog::syncToDevice);
    connect(m_device.sync, &QPushButton::clicked, this, &MediaCompareDialog::syncToDesktop);
    auto* bottom = new QHBoxLayout;
    bottom->addWidget(m_status, 1);
    bottom->addWidget(buttons);
    layout->addLayout(bottom);

    resize(960, 600);
    const QByteArray geometry = AppSettings::windowState(QStringLiteral("mediaCompareGeometry"));
    if (!geometry.isEmpty())
        restoreGeometry(geometry);

    m_local.view->setToolTip(QDir::toNativeSeparators(request.localPath));
    if (QFileInfo::exists(request.localPath))
        showFile(m_local, request.localPath);
    else
        showMessage(m_local, QStringLiteral("The file is no longer in the desktop library"));

    if (request.serial.isEmpty())
        showMessage(m_device, QStringLiteral("No device connected"));
    else if (request.remotePath.isEmpty())
        showMessage(m_device, QStringLiteral("Not on the device"));
    else
    {
        m_device.view->setToolTip(request.remotePath);
        startPull(cache);
    }
    updateSyncButtons();
}

MediaCompareDialog::~MediaCompareDialog()
{
    m_future.cancel(); // the pull stops at its next packet
    AppSettings::setWindowState(QStringLiteral("mediaCompareGeometry"), saveGeometry());
}

QWidget* MediaCompareDialog::createSide(Side& side, const QString& heading)
{
    auto* box = new QGroupBox(heading, this);
    auto* layout = new QVBoxLayout(box);
    side.view = new QLabel(box);
    side.view->setAlignment(Qt::AlignCenter);
    side.view->setWordWrap(true);
    side.view->setMinimumSize(200, 150);
    side.view->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    side.view->setStyleSheet(QStringLiteral("QLabel { background: palette(base); border-radius: 6px; }"));
    side.view->installEventFilter(this);
    side.info = new QLabel(box);
    side.info->setWordWrap(true);
    side.info->setTextInteractionFlags(Qt::TextSelectableByMouse);
    side.open = new QPushButton(QStringLiteral("Open"), box);
    side.open->hide();
    side.sync = new QPushButton(QStringLiteral("Sync using this version"), box);
    connect(side.open, &QPushButton::clicked, this, [this, &side]() {
        if (!QDesktopServices::openUrl(QUrl::fromLocalFile(side.path)))
            QMessageBox::warning(this, windowTitle(),
                                 QStringLiteral("No app is set up to open .%1 files.").arg(QFileInfo(side.path).suffix()));
    });
    layout->addWidget(side.view, 1);
    layout->addWidget(side.info);
    auto* buttons = new QHBoxLayout;
    buttons->addWidget(side.open);
    buttons->addStretch();
    buttons->addWidget(side.sync);
    layout->addLayout(buttons);
    return box;
}

void MediaCompareDialog::showFile(Side& side, const QString& path, const QString& displayName)
{
    side.path = path;
    side.pixmap = QPixmap();
    const QFileInfo fi(path);
    QStringList info = {displayName.isEmpty() ? fi.fileName() : displayName};

    QImageReader reader(path);
    reader.setAutoTransform(true);
    if (!isVideo(path) && reader.canRead())
    {
        const QSize sz = reader.size();
        if (sz.isValid())
        {
            info << QStringLiteral("%1 × %2").arg(sz.width()).arg(sz.height());
            if (sz.width() > 2400 || sz.height() > 2400)
                reader.setScaledSize(sz.scaled(2400, 2400, Qt::KeepAspectRatio));
        }
        const QImage img = reader.read();
        if (!img.isNull())
            side.pixmap = QPixmap::fromImage(img);
    }
    info << Format::size(fi.size());
    side.info->setText(info.join(QStringLiteral(" · ")));

    if (!side.pixmap.isNull())
    {
        side.view->setText(QString());
        side.open->setText(QStringLiteral("Open"));
        updatePixmap(side);
    }
    else
    {
        side.view->setPixmap(QPixmap());
        if (isVideo(path))
        {
            side.view->setText(QStringLiteral("Video\n\nPress Play to watch it in your default video player"));
            side.open->setText(QStringLiteral("Play"));
        }
        else
        {
            side.view->setText(QStringLiteral("No preview for .%1 files").arg(fi.suffix()));
            side.open->setText(QStringLiteral("Open"));
        }
    }
    side.open->show();
}

void MediaCompareDialog::showMessage(Side& side, const QString& message)
{
    side.path.clear();
    side.pixmap = QPixmap();
    side.view->setPixmap(QPixmap());
    side.view->setText(message);
    side.info->clear();
    side.open->hide();
}

void MediaCompareDialog::updatePixmap(Side& side)
{
    if (side.pixmap.isNull())
        return;
    const QSize target = side.view->size() - QSize(8, 8);
    if (target.width() < 16 || target.height() < 16)
        return;
    const qreal dpr = devicePixelRatioF();
    QPixmap scaled = side.pixmap;
    // Small images (logos, marquees) are shown at their own size rather than blown up.
    if (side.pixmap.width() > target.width() * dpr || side.pixmap.height() > target.height() * dpr)
        scaled = side.pixmap.scaled(target * dpr, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    scaled.setDevicePixelRatio(dpr);
    side.view->setPixmap(scaled);
}

bool MediaCompareDialog::eventFilter(QObject* watched, QEvent* event)
{
    // The views get their final size from the layout only once the dialog is shown, so follow them, not the dialog.
    if (event->type() == QEvent::Resize)
    {
        if (watched == m_local.view)
            updatePixmap(m_local);
        else if (watched == m_device.view)
            updatePixmap(m_device);
    }
    return QDialog::eventFilter(watched, event);
}

void MediaCompareDialog::startPull(MediaPreviewCache* cache)
{
    const QString cacheDir = cache->dir();
    if (cacheDir.isEmpty())
    {
        showMessage(m_device, QStringLiteral("Cannot create a temporary folder for the device's copy"));
        return;
    }
    m_pulling = true;
    showMessage(m_device, QStringLiteral("Copying from the device..."));
    m_device.view->setToolTip(m_request.remotePath);
    m_status->setText(QStringLiteral("Copying the device's file (%1)...").arg(Format::size(m_request.remoteSize)));

    const MediaCompareRequest req = m_request;
    const std::shared_ptr<const std::atomic_bool> closing = cache->closing();
    m_future = QtConcurrent::run(cache->pool(), [req, cacheDir, closing](QPromise<PullResult>& promise) {
        const auto stop = [&]() { return promise.isCanceled() || closing->load(); };
        PullResult result;
        // One folder per device file and size, so a changed file is pulled again; the name says it is the device's
        // copy in the video player's title bar.
        const QByteArray id = QCryptographicHash::hash((req.serial + QLatin1Char('\n') + req.remotePath + QLatin1Char('\n') +
                                                        QString::number(req.remoteSize)).toUtf8(),
                                                       QCryptographicHash::Sha1)
                                  .toHex()
                                  .left(16);
        const QFileInfo remote(req.remotePath);
        const QString folder = cacheDir + QLatin1Char('/') + QString::fromLatin1(id);
        const QString target = folder + QLatin1Char('/') + remote.completeBaseName() + QStringLiteral(" (device).") + remote.suffix();
        const QFileInfo cached(target);
        if (!cached.exists() || cached.size() != req.remoteSize)
        {
            QDir().mkpath(folder);
            const QString part = target + QStringLiteral(".part");
            qint64 done = 0;
            promise.setProgressRange(0, 100);
            AdbSync sync(req.serial);
            QString error;
            const bool ok = sync.pull(
                req.remotePath, part,
                [&](qint64 delta) {
                    done += delta;
                    if (req.remoteSize > 0)
                        promise.setProgressValue(int(qMin<qint64>(100, done * 100 / req.remoteSize)));
                    return !stop();
                },
                &error);
            if (!ok)
            {
                result.error = error;
                promise.addResult(result);
                return;
            }
            QFile::remove(target);
            if (!QFile::rename(part, target))
            {
                QFile::remove(part);
                result.error = QStringLiteral("Cannot write %1").arg(QDir::toNativeSeparators(target));
                promise.addResult(result);
                return;
            }
        }
        result.path = target;
        result.identical = compareFiles(req.localPath, target, stop);
        promise.addResult(result);
    });

    auto* watcher = new QFutureWatcher<PullResult>(this);
    connect(watcher, &QFutureWatcher<PullResult>::progressValueChanged, this, [this](int percent) {
        m_device.view->setText(QStringLiteral("Copying from the device... %1%").arg(percent));
    });
    connect(watcher, &QFutureWatcher<PullResult>::finished, this, [this, watcher]() {
        watcher->deleteLater();
        pullFinished();
    });
    watcher->setFuture(m_future);
}

void MediaCompareDialog::pullFinished()
{
    if (m_future.isCanceled() || m_future.resultCount() == 0)
        return;
    m_pulling = false;
    const PullResult result = m_future.result();
    m_identical = result.identical;
    if (result.path.isEmpty())
    {
        showMessage(m_device, QStringLiteral("Cannot copy the file from the device:\n%1").arg(result.error));
        m_status->clear();
    }
    else
    {
        showFile(m_device, result.path, QFileInfo(m_request.remotePath).fileName());
        if (result.identical == 1)
            m_status->setText(QStringLiteral("✔ The two files are identical."));
        else if (result.identical == 0)
            m_status->setText(QStringLiteral("The files differ."));
        else
            m_status->clear();
    }
    updateSyncButtons(); // after showFile: the device button needs the pulled file
}

void MediaCompareDialog::reject()
{
    if (!m_copying)
        QDialog::reject();
}

void MediaCompareDialog::updateSyncButtons()
{
    const bool same = m_identical == 1;
    const bool localExists = !m_local.path.isEmpty();
    m_local.sync->setVisible(localExists && !m_request.serial.isEmpty());
    m_local.sync->setEnabled(!m_copying && !m_pulling && !same);
    m_local.sync->setToolTip(same ? QStringLiteral("The device already has this version")
                                  : QStringLiteral("Copy the desktop version to the device, replacing the device's copy"));
    m_device.sync->setVisible(!m_device.path.isEmpty() && localExists);
    m_device.sync->setEnabled(!m_copying && !same);
    m_device.sync->setToolTip(same ? QStringLiteral("The desktop already has this version")
                                   : QStringLiteral("Copy the device version to the desktop library, replacing the desktop file"));
    m_close->setEnabled(!m_copying);
}

void MediaCompareDialog::runCopy(const QString& status, std::function<CopyResult()> work, std::function<void(const CopyResult&)> done)
{
    m_copying = true;
    updateSyncButtons();
    m_status->setText(status);
    auto* watcher = new QFutureWatcher<CopyResult>(this);
    connect(watcher, &QFutureWatcher<CopyResult>::finished, this, [this, watcher, done]() {
        watcher->deleteLater();
        m_copying = false;
        const CopyResult result = watcher->result();
        if (!result.copied)
            m_status->clear();
        done(result);
        updateSyncButtons();
        if (!result.message.isEmpty())
            QMessageBox::warning(this, windowTitle(), result.message);
    });
    // Not cancelled when the app quits: the cache waits for it, so no half-written file is left behind. The dialog
    // can't be closed meanwhile.
    watcher->setFuture(QtConcurrent::run(m_cache->pool(), std::move(work)));
}

void MediaCompareDialog::syncToDevice()
{
    const QString question = m_request.remotePath.isEmpty()
                                 ? QStringLiteral("Copy the desktop version to the device?")
                                 : QStringLiteral("Replace the device's copy with the desktop version?");
    if (QMessageBox::question(this, windowTitle(), question) != QMessageBox::Yes)
        return;
    const MediaCompareRequest req = m_request;
    const qint64 size = QFileInfo(req.localPath).size();
    runCopy(
        QStringLiteral("Copying the desktop version to the device..."),
        [req]() {
            CopyResult result;
            AdbSync sync(req.serial);
            QString error;
            if (!sync.push(req.localPath, req.targetRemotePath, {}, &error))
            {
                result.message = QStringLiteral("Could not copy the file to the device:\n%1").arg(error);
                return result;
            }
            result.copied = true;
            // The device's copy had another extension: remove it, or ES-DE could keep showing it.
            if (!req.remotePath.isEmpty() && req.remotePath != req.targetRemotePath)
            {
                const ShellResult r = AdbClient::shell(req.serial, QStringLiteral("rm -f %1").arg(Shell::quote(req.remotePath)), 20000);
                if (!r.success())
                    result.message = QStringLiteral("The desktop version was copied, but the old copy %1 could not be removed.").arg(req.remotePath);
            }
            return result;
        },
        [this, size](const CopyResult& result) {
            if (!result.copied)
                return;
            const QString oldKey = m_request.deviceKey;
            m_request.remotePath = m_request.targetRemotePath;
            m_request.deviceKey = m_request.targetKey;
            m_request.remoteSize = size;
            m_identical = 1;
            showFile(m_device, m_request.localPath, QFileInfo(m_request.targetRemotePath).fileName());
            m_device.view->setToolTip(m_request.remotePath);
            m_status->setText(QStringLiteral("✔ The device now has the desktop version."));
            // When the old copy could not be removed it is still on the device: keep its key.
            Q_EMIT deviceMediaReplaced(result.message.isEmpty() ? oldKey : QString(), m_request.targetKey, size);
        });
}

void MediaCompareDialog::syncToDesktop()
{
    if (QMessageBox::question(this, windowTitle(), QStringLiteral("Replace the desktop file with the device version?")) != QMessageBox::Yes)
        return;
    const QString pulled = m_device.path;
    const QString oldLocal = m_request.localPath;
    // Same folder and stem, with the device file's extension. Built from the string, not QFileInfo, so the folder
    // part stays exactly as the library wrote it and MainWindow can map the path back to the library.
    const QString target = oldLocal.left(oldLocal.lastIndexOf(QLatin1Char('/')) + 1) + QFileInfo(m_request.remotePath).fileName();
    const qint64 size = QFileInfo(pulled).size();
    runCopy(
        QStringLiteral("Copying the device version to the desktop..."),
        [pulled, oldLocal, target]() {
            CopyResult result;
            const QString part = target + QStringLiteral(".part");
            QFile::remove(part);
            if (!QFile::copy(pulled, part))
            {
                result.message = QStringLiteral("Cannot write %1.").arg(QDir::toNativeSeparators(part));
                return result;
            }
            if (QFile::exists(target) && !QFile::remove(target))
            {
                QFile::remove(part);
                result.message = QStringLiteral("Cannot replace %1. Is it open in another app?").arg(QDir::toNativeSeparators(target));
                return result;
            }
            if (!QFile::rename(part, target))
            {
                QFile::remove(part);
                result.message = QStringLiteral("Cannot write %1.").arg(QDir::toNativeSeparators(target));
                return result;
            }
            result.copied = true;
            // The desktop file had another extension: remove it so the library has one version.
            if (QFileInfo(oldLocal) != QFileInfo(target) && !QFile::remove(oldLocal))
                result.message = QStringLiteral("The device version was copied, but the old file %1 could not be removed.")
                                     .arg(QDir::toNativeSeparators(oldLocal));
            return result;
        },
        [this, target, size](const CopyResult& result) {
            if (!result.copied)
                return;
            m_request.localPath = target;
            m_identical = 1;
            showFile(m_local, target);
            m_local.view->setToolTip(QDir::toNativeSeparators(target));
            m_status->setText(QStringLiteral("✔ The desktop now has the device version."));
            Q_EMIT desktopMediaReplaced(target, size);
        });
}
