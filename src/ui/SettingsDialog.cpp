#include "ui/SettingsDialog.hpp"

#include "adb/AdbLocator.hpp"
#include "app/AppSettings.hpp"
#include "esde/EsdeSystems.hpp"
#include "library/LibraryScanner.hpp"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QDir>
#include <QEventLoop>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QProgressDialog>
#include <QPushButton>
#include <QSaveFile>
#include <QTabWidget>
#include <QTemporaryFile>
#include <QVBoxLayout>

SettingsDialog::SettingsDialog(QWidget* parent)
    : QDialog(parent)
{
    setWindowTitle(QStringLiteral("Settings"));
    resize(620, 0);
    auto* layout = new QVBoxLayout(this);
    auto* tabs = new QTabWidget(this);
    layout->addWidget(tabs);

    // --- Sync -----------------------------------------------------------
    const SyncOptions opts = AppSettings::syncOptions();
    auto* syncPage = new QWidget(tabs);
    auto* syncLayout = new QVBoxLayout(syncPage);
    auto* mediaBox = new QGroupBox(QStringLiteral("Media copied to the device"), syncPage);
    auto* grid = new QGridLayout(mediaBox);
    int i = 0;
    for (const QString& type : EsdeSystems::mediaTypes())
    {
        auto* cb = new QCheckBox(type, mediaBox);
        cb->setChecked(opts.mediaTypes.contains(type));
        if (type == QLatin1String("videos"))
            cb->setToolTip(QStringLiteral("Videos can be much larger than the games themselves."));
        m_mediaTypes.insert(type, cb);
        grid->addWidget(cb, i / 3, i % 3);
        ++i;
    }
    syncLayout->addWidget(mediaBox);

    auto* metaBox = new QGroupBox(QStringLiteral("Metadata"), syncPage);
    auto* metaLayout = new QVBoxLayout(metaBox);
    m_gamelists = new QCheckBox(QStringLiteral("Write gamelist.xml (names, descriptions, ...) for synced systems"), metaBox);
    m_gamelists->setChecked(opts.syncGamelists);
    m_playStats = new QCheckBox(QStringLiteral("Keep play count / last played recorded on the device"), metaBox);
    m_playStats->setChecked(opts.preservePlayStats);
    m_collections = new QCheckBox(QStringLiteral("Sync custom collections (merged from the computer and the device, saved on both)"), metaBox);
    m_collections->setChecked(opts.syncCollections);
    m_enableCollections = new QCheckBox(QStringLiteral("Enable copied collections in ES-DE on the device"), metaBox);
    m_enableCollections->setChecked(opts.enableCollections);
    metaLayout->addWidget(m_gamelists);
    metaLayout->addWidget(m_playStats);
    metaLayout->addWidget(m_collections);
    metaLayout->addWidget(m_enableCollections);
    syncLayout->addWidget(metaBox);

    auto* behaviourBox = new QGroupBox(QStringLiteral("Behaviour"), syncPage);
    auto* behaviourLayout = new QVBoxLayout(behaviourBox);
    m_restartEsde = new QCheckBox(QStringLiteral("Restart ES-DE on the device after syncing (recommended)"), behaviourBox);
    m_restartEsde->setToolTip(QStringLiteral("ES-DE reads its gamelists only when it starts. Until it restarts it shows the old library, and "
                                             "playing a game or editing a collection there can overwrite parts of the sync. "
                                             "ES-DE is restarted only if it is running and the sync changed something."));
    m_restartEsde->setChecked(opts.restartEsde);
    m_cleanFolders = new QCheckBox(QStringLiteral("Remove folders left empty after deleting games"), behaviourBox);
    m_cleanFolders->setChecked(opts.cleanEmptyFolders);
    m_orphanMedia = new QCheckBox(QStringLiteral("Delete media on the device whose game is not on the device"), behaviourBox);
    m_orphanMedia->setChecked(opts.deleteOrphanMedia);
    behaviourLayout->addWidget(m_restartEsde);
    behaviourLayout->addWidget(m_cleanFolders);
    behaviourLayout->addWidget(m_orphanMedia);
    syncLayout->addWidget(behaviourBox);
    syncLayout->addStretch();
    tabs->addTab(syncPage, QStringLiteral("Sync"));

    // --- Library --------------------------------------------------------
    auto* libPage = new QWidget(tabs);
    auto* libLayout = new QFormLayout(libPage);
    m_ignored = new QLineEdit(AppSettings::ignoredExtensions().join(QStringLiteral(", ")), libPage);
    libLayout->addRow(QStringLiteral("Ignored file types:"), m_ignored);
    auto* resetIgnored = new QPushButton(QStringLiteral("Reset to defaults"), libPage);
    connect(resetIgnored, &QPushButton::clicked, this,
            [this]() { m_ignored->setText(LibraryScanner::defaultIgnoredExtensions().join(QStringLiteral(", "))); });
    libLayout->addRow(QString(), resetIgnored);
    auto* note = new QLabel(QStringLiteral("Only files ES-DE accepts for their system count as games (its list of file "
                                           "extensions per system, plus custom_systems/es_systems.xml). Files with the "
                                           "extensions above are skipped as well, also in system folders ES-DE does not know. "
                                           "Files inside a game folder are always copied with it. Rescan the library after "
                                           "changing."), libPage);
    note->setWordWrap(true);
    libLayout->addRow(note);

    m_excluded = new QLineEdit(AppSettings::excludedSystems().join(QStringLiteral(", ")), libPage);
    libLayout->addRow(QStringLiteral("Excluded systems:"), m_excluded);
    auto* resetExcluded = new QPushButton(QStringLiteral("Reset to defaults"), libPage);
    connect(resetExcluded, &QPushButton::clicked, this,
            [this]() { m_excluded->setText(LibraryScanner::defaultExcludedSystems().join(QStringLiteral(", "))); });
    libLayout->addRow(QString(), resetExcluded);
    auto* excludedNote = new QLabel(QStringLiteral("System folders left alone on both sides: their games are not listed, copied "
                                                   "or deleted, and their gamelists and media on the device are not changed. "
                                                   "The defaults hold shortcuts to software installed on one machine, such as PC "
                                                   "games and the Android apps ES-DE imports, which can't run on the other side."),
                                    libPage);
    excludedNote->setWordWrap(true);
    libLayout->addRow(excludedNote);
    tabs->addTab(libPage, QStringLiteral("Library"));

    // --- ADB ------------------------------------------------------------
    auto* adbPage = new QWidget(tabs);
    auto* adbLayout = new QVBoxLayout(adbPage);
    auto* adbRow = new QHBoxLayout;
    m_adb = new QLineEdit(AppSettings::adbPath(), adbPage);
    m_adb->setPlaceholderText(AdbLocator::findAdb().isEmpty() ? QStringLiteral("adb not found")
                                                              : QStringLiteral("Automatic: %1").arg(AdbLocator::findAdb()));
    auto* browse = new QPushButton(QStringLiteral("Browse..."), adbPage);
    connect(browse, &QPushButton::clicked, this, [this]() {
        const QString f = QFileDialog::getOpenFileName(this, QStringLiteral("adb executable"), QDir::homePath());
        if (!f.isEmpty())
            m_adb->setText(QDir::toNativeSeparators(f));
    });
    adbRow->addWidget(new QLabel(QStringLiteral("adb executable:"), adbPage));
    adbRow->addWidget(m_adb, 1);
    adbRow->addWidget(browse);
    adbLayout->addLayout(adbRow);
    auto* download = new QPushButton(QStringLiteral("Download Android platform-tools from Google"), adbPage);
    connect(download, &QPushButton::clicked, this, [this]() {
        const QString adb = downloadPlatformTools(this);
        if (!adb.isEmpty())
            m_adb->setText(adb);
    });
    adbLayout->addWidget(download);
    auto* adbNote = new QLabel(QStringLiteral("Leave empty to detect adb automatically (PATH, ANDROID_HOME, Android SDK)."), adbPage);
    adbNote->setWordWrap(true);
    adbLayout->addWidget(adbNote);
    adbLayout->addStretch();
    tabs->addTab(adbPage, QStringLiteral("ADB"));

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);
    layout->addWidget(buttons);
}

void SettingsDialog::accept()
{
    SyncOptions o;
    for (auto it = m_mediaTypes.constBegin(); it != m_mediaTypes.constEnd(); ++it)
    {
        if (it.value()->isChecked())
            o.mediaTypes.insert(it.key());
    }
    o.syncGamelists = m_gamelists->isChecked();
    o.preservePlayStats = m_playStats->isChecked();
    o.syncCollections = m_collections->isChecked();
    o.enableCollections = m_enableCollections->isChecked();
    o.restartEsde = m_restartEsde->isChecked();
    o.cleanEmptyFolders = m_cleanFolders->isChecked();
    o.deleteOrphanMedia = m_orphanMedia->isChecked();
    AppSettings::setSyncOptions(o);

    QStringList exts;
    for (const QString& e : m_ignored->text().split(QLatin1Char(','), Qt::SkipEmptyParts))
    {
        const QString t = e.trimmed().toLower().remove(QLatin1Char('.'));
        if (!t.isEmpty())
            exts << t;
    }
    AppSettings::setIgnoredExtensions(exts);

    QStringList systems;
    for (const QString& s : m_excluded->text().split(QLatin1Char(','), Qt::SkipEmptyParts))
    {
        const QString t = s.trimmed().toLower();
        if (!t.isEmpty() && !systems.contains(t))
            systems << t;
    }
    AppSettings::setExcludedSystems(systems);
    AppSettings::setAdbPath(QDir::fromNativeSeparators(m_adb->text().trimmed()));
    QDialog::accept();
}

QString SettingsDialog::downloadPlatformTools(QWidget* parent)
{
    const QUrl url = AdbLocator::platformToolsUrl();
    if (QMessageBox::question(parent, QStringLiteral("Download platform-tools"),
                              QStringLiteral("Download Android SDK Platform-Tools from\n%1\n\n"
                                             "By downloading you agree to the Android SDK terms and conditions "
                                             "(https://developer.android.com/studio/terms).")
                                  .arg(url.toString())) != QMessageBox::Yes)
        return {};

    QNetworkAccessManager nam;
    QNetworkRequest request(url);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::NoLessSafeRedirectPolicy);
    QNetworkReply* reply = nam.get(request);

    QTemporaryFile tmp;
    tmp.setFileTemplate(QDir::tempPath() + QStringLiteral("/platform-tools-XXXXXX.zip"));
    if (!tmp.open())
    {
        QMessageBox::warning(parent, QStringLiteral("Download failed"), QStringLiteral("Cannot create a temporary file."));
        reply->deleteLater();
        return {};
    }

    QProgressDialog progress(QStringLiteral("Downloading platform-tools..."), QStringLiteral("Cancel"), 0, 100, parent);
    progress.setWindowModality(Qt::WindowModal);
    progress.setMinimumDuration(0);
    QObject::connect(reply, &QNetworkReply::readyRead, &progress, [&]() { tmp.write(reply->readAll()); });
    QObject::connect(reply, &QNetworkReply::downloadProgress, &progress, [&](qint64 done, qint64 total) {
        if (total > 0)
            progress.setValue(static_cast<int>(done * 100 / total));
    });
    QEventLoop loop;
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&progress, &QProgressDialog::canceled, reply, &QNetworkReply::abort);
    loop.exec();
    tmp.write(reply->readAll());
    tmp.flush();
    progress.close();

    const bool failed = reply->error() != QNetworkReply::NoError;
    const QString errorText = reply->errorString();
    reply->deleteLater();
    if (failed)
    {
        QMessageBox::warning(parent, QStringLiteral("Download failed"), errorText);
        return {};
    }
    tmp.close();
    QString error;
    if (!AdbLocator::installPlatformToolsZip(tmp.fileName(), &error))
    {
        QMessageBox::warning(parent, QStringLiteral("Install failed"), error);
        return {};
    }
#ifdef Q_OS_WIN
    const QString adb = AdbLocator::downloadedPlatformToolsDir() + QStringLiteral("/adb.exe");
#else
    const QString adb = AdbLocator::downloadedPlatformToolsDir() + QStringLiteral("/adb");
#endif
    QMessageBox::information(parent, QStringLiteral("platform-tools installed"),
                             QStringLiteral("adb installed to\n%1").arg(QDir::toNativeSeparators(adb)));
    return QDir::toNativeSeparators(adb);
}
