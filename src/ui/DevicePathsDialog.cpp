#include "ui/DevicePathsDialog.hpp"

#include "adb/AdbClient.hpp"
#include "esde/EsdeSettings.hpp"
#include "ui/RemoteFolderDialog.hpp"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QFutureWatcher>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QVBoxLayout>
#include <QtConcurrent>

namespace
{
QString cleanRemote(QString p)
{
    p = p.trimmed();
    p.replace(QLatin1Char('\\'), QLatin1Char('/'));
    while (p.size() > 1 && p.endsWith(QLatin1Char('/')))
        p.chop(1);
    return p;
}

QStringList existingDirs(const QString& serial, const QString& candidatesShellGlob)
{
    const ShellResult r = AdbClient::shell(
        serial, QStringLiteral("for d in %1; do [ -d \"$d\" ] && echo \"$d\"; done").arg(candidatesShellGlob), 15000);
    if (!r.ok)
        return {};
    QStringList out;
    for (const QString& line : r.out().split(QLatin1Char('\n'), Qt::SkipEmptyParts))
    {
        const QString d = line.trimmed();
        if (!d.isEmpty() && !out.contains(d))
            out << d;
    }
    return out;
}
} // namespace

DevicePathsDialog::DevicePathsDialog(const QString& serial, const DeviceProfile& profile, QWidget* parent)
    : QDialog(parent)
    , m_serial(serial)
    , m_profile(profile)
{
    setWindowTitle(QStringLiteral("Device folders — %1").arg(profile.name.isEmpty() ? serial : profile.name));
    resize(620, 0);
    auto* layout = new QVBoxLayout(this);
    auto* intro = new QLabel(QStringLiteral(
        "Tell the manager where ES-DE keeps its data on this device and where your ROMs go. "
        "<b>Auto-detect</b> reads ES-DE's own settings on the device."), this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto makeRow = [this](QLineEdit*& edit, const QString& value, const QString& title) {
        auto* w = new QWidget(this);
        auto* l = new QHBoxLayout(w);
        l->setContentsMargins(0, 0, 0, 0);
        edit = new QLineEdit(value, w);
        auto* b = new QPushButton(QStringLiteral("Browse..."), w);
        QLineEdit* e = edit;
        connect(b, &QPushButton::clicked, this, [this, e, title]() {
            const QString start = e->text().isEmpty() ? (m_esde->text().isEmpty() ? QStringLiteral("/storage/emulated/0") : m_esde->text())
                                                      : e->text();
            const QString p = RemoteFolderDialog::getFolder(this, m_serial, title, start);
            if (!p.isEmpty())
                e->setText(p);
        });
        l->addWidget(edit, 1);
        l->addWidget(b);
        return w;
    };

    auto* form = new QFormLayout;
    form->addRow(QStringLiteral("ES-DE folder:"), makeRow(m_esde, profile.esdeDir, QStringLiteral("ES-DE folder on the device")));
    form->addRow(QStringLiteral("ROM folder:"), makeRow(m_roms, profile.romDir, QStringLiteral("ROM folder on the device")));
    form->addRow(QStringLiteral("Media folder:"), makeRow(m_media, profile.mediaDir, QStringLiteral("Media folder on the device")));
    m_media->setPlaceholderText(QStringLiteral("Default: <ES-DE folder>/downloaded_media"));
    layout->addLayout(form);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    layout->addWidget(m_status);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    m_detect = buttons->addButton(QStringLiteral("Auto-detect"), QDialogButtonBox::ActionRole);
    connect(m_detect, &QPushButton::clicked, this, &DevicePathsDialog::runDetection);
    connect(buttons, &QDialogButtonBox::accepted, this, &DevicePathsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &DevicePathsDialog::reject);
    layout->addWidget(buttons);

    if (!profile.isConfigured())
        runDetection();
}

DeviceProfile DevicePathsDialog::profile() const
{
    DeviceProfile p = m_profile;
    p.esdeDir = cleanRemote(m_esde->text());
    p.romDir = cleanRemote(m_roms->text());
    p.mediaDir = cleanRemote(m_media->text());
    return p;
}

void DevicePathsDialog::accept()
{
    const DeviceProfile p = profile();
    if (!p.isConfigured() || !p.romDir.startsWith(QLatin1Char('/')) || !p.esdeDir.startsWith(QLatin1Char('/')))
    {
        QMessageBox::warning(this, windowTitle(), QStringLiteral("Please enter absolute paths for the ES-DE and ROM folders."));
        return;
    }
    QDialog::accept();
}

void DevicePathsDialog::runDetection()
{
    m_detect->setEnabled(false);
    m_status->setText(QStringLiteral("Looking for ES-DE on the device..."));
    auto* watcher = new QFutureWatcher<Detection>(this);
    connect(watcher, &QFutureWatcher<Detection>::finished, this, [this, watcher]() {
        const Detection d = watcher->result();
        watcher->deleteLater();
        m_detect->setEnabled(true);
        if (!d.esdeDir.isEmpty())
            m_esde->setText(d.esdeDir);
        if (!d.romDir.isEmpty())
            m_roms->setText(d.romDir);
        m_media->setText(d.mediaDir);
        m_status->setText(d.message);
    });
    const QString serial = m_serial;
    watcher->setFuture(QtConcurrent::run([serial]() { return detect(serial); }));
}

DevicePathsDialog::Detection DevicePathsDialog::detect(const QString& serial)
{
    Detection d;
    const QStringList esdeDirs = existingDirs(serial, QStringLiteral("/storage/emulated/0/ES-DE /sdcard/ES-DE /storage/*/ES-DE"));
    if (esdeDirs.isEmpty())
    {
        d.message = QStringLiteral("ES-DE was not found in the usual places. Has ES-DE been started once on this device? "
                                   "Pick the folders manually.");
    }
    else
    {
        d.esdeDir = esdeDirs.first();
        if (d.esdeDir.startsWith(QLatin1String("/sdcard/")))
            d.esdeDir.replace(0, 7, QStringLiteral("/storage/emulated/0"));
        AdbSync sync(serial);
        QByteArray content;
        QString err;
        if (sync.pullData(d.esdeDir + QStringLiteral("/settings/es_settings.xml"), &content, &err))
        {
            const auto settings = EsdeSettings::parse(content);
            d.romDir = cleanRemote(settings.value(QStringLiteral("ROMDirectory")));
            d.mediaDir = cleanRemote(settings.value(QStringLiteral("MediaDirectory")));
        }
        d.message = QStringLiteral("Found ES-DE at %1.").arg(d.esdeDir);
    }
    if (d.romDir.isEmpty())
    {
        const QStringList romDirs = existingDirs(serial, QStringLiteral("/storage/emulated/0/ROMs /storage/*/ROMs /storage/*/roms"));
        if (!romDirs.isEmpty())
        {
            d.romDir = romDirs.first();
            d.message += QStringLiteral(" Guessed ROM folder %1.").arg(d.romDir);
        }
        else
        {
            d.message += QStringLiteral(" No ROM folder found; choose where ROMs should go.");
        }
    }
    else
    {
        d.message += QStringLiteral(" ROM folder from ES-DE settings: %1.").arg(d.romDir);
    }
    if (!d.mediaDir.isEmpty())
        d.message += QStringLiteral(" Custom media folder: %1.").arg(d.mediaDir);
    return d;
}
