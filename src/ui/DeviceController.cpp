#include "ui/DeviceController.hpp"

#include "util/Format.hpp"

#include "adb/AdbLocator.hpp"
#include "app/AppSettings.hpp"

#include <QFutureWatcher>
#include <QPromise>
#include <QtConcurrent>

DeviceController::DeviceController(QObject* parent)
    : QObject(parent)
{
    connect(&m_tracker, &AdbDeviceTracker::devicesChanged, this, &DeviceController::onDevicesChanged);
    connect(&m_tracker, &AdbDeviceTracker::serverConnectionChanged, this, [this](bool connected) {
        Q_EMIT serverStatusChanged(connected, connected ? QStringLiteral("adb server running")
                                                        : QStringLiteral("adb server not reachable"));
    });
}

void DeviceController::start()
{
    m_adbPath = AdbLocator::findAdb(AppSettings::adbPath());
    startServer();
}

void DeviceController::setAdbPath(const QString& path)
{
    AppSettings::setAdbPath(path);
    m_adbPath = AdbLocator::findAdb(path);
    if (!m_tracker.isConnected())
        startServer();
}

void DeviceController::startServer()
{
    const QString adb = m_adbPath;
    auto* watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher]() {
        const QString error = watcher->result();
        watcher->deleteLater();
        if (!error.isEmpty())
            Q_EMIT serverStatusChanged(false, error);
        // Start tracking either way: if the server comes up later we connect then.
        m_tracker.start();
    });
    watcher->setFuture(QtConcurrent::run([adb]() {
        QString error;
        AdbLocator::ensureServer(adb, &error);
        return error;
    }));
}

AdbDevice DeviceController::currentDevice() const
{
    for (const AdbDevice& d : devices())
    {
        if (d.serial == m_serial)
            return d;
    }
    return {};
}

void DeviceController::onDevicesChanged(const QVector<AdbDevice>& devices)
{
    Q_EMIT devicesChanged();
    bool currentOnline = false;
    for (const AdbDevice& d : devices)
        currentOnline |= (d.serial == m_serial && d.isOnline());
    if (!m_serial.isEmpty() && !currentOnline)
    {
        setCurrentSerial(QString());
    }
    QVector<AdbDevice> online;
    bool dismissedOnline = false;
    for (const AdbDevice& d : devices)
    {
        if (d.isOnline())
        {
            online << d;
            dismissedOnline |= d.serial == m_dismissedSerial;
        }
    }
    // A cancelled device is not picked again automatically until it disconnects and comes back.
    if (!dismissedOnline)
        m_dismissedSerial.clear();
    if (m_serial.isEmpty() && online.size() == 1 && online.first().serial != m_dismissedSerial)
        setCurrentSerial(online.first().serial);
}

void DeviceController::cancel()
{
    if (!isBusy())
        return;
    const QString name = deviceName();
    m_dismissedSerial = m_serial;
    setCurrentSerial(QString());
    Q_EMIT statusMessage(QStringLiteral("Cancelled connecting to %1").arg(name));
}

void DeviceController::setCurrentSerial(const QString& serial)
{
    if (serial == m_serial)
        return;
    m_serial = serial;
    m_profile = DeviceProfile();
    m_state = DeviceState();
    const int request = ++m_profileRequest;
    // A scan still running belongs to the previous device: its result is dropped when it ends.
    const bool wasScanning = m_scanning;
    m_scanning = false;
    m_rescanRequested = false;
    if (!serial.isEmpty())
        m_dismissedSerial.clear();
    m_connecting = !serial.isEmpty();
    setBusyText(QStringLiteral("Connecting to %1...").arg(deviceName()));
    if (wasScanning)
        Q_EMIT scanningChanged(false);
    Q_EMIT currentDeviceChanged();
    Q_EMIT stateChanged();
    if (serial.isEmpty())
        return;

    // Resolve a stable id: wireless serials (ip:port) change every session.
    const AdbDevice dev = currentDevice();
    auto* watcher = new QFutureWatcher<QString>(this);
    connect(watcher, &QFutureWatcher<QString>::finished, this, [this, watcher, request, dev]() {
        const QString id = watcher->result();
        watcher->deleteLater();
        if (request != m_profileRequest)
            return;
        m_profile = AppSettings::deviceProfile(id);
        if (m_profile.name.isEmpty())
            m_profile.name = dev.model;
        Q_EMIT currentDeviceChanged();
        if (!m_profile.isConfigured())
        {
            m_connecting = false; // before the Device folders dialog opens
            Q_EMIT busyChanged();
            Q_EMIT profileNeeded();
        }
        else
        {
            refreshState(); // starts the scan first, so the busy dialog doesn't flicker
            m_connecting = false;
            Q_EMIT busyChanged();
        }
    });
    watcher->setFuture(QtConcurrent::run([serial]() {
        QString id = AdbClient::getprop(serial, QStringLiteral("ro.serialno"));
        if (id.isEmpty() || id == QLatin1String("unknown"))
            id = AdbClient::getprop(serial, QStringLiteral("ro.boot.serialno"));
        if (id.isEmpty() || id == QLatin1String("unknown"))
        {
            const ShellResult r = AdbClient::shell(serial, QStringLiteral("settings get secure android_id"), 10000);
            id = r.ok ? r.out().trimmed() : QString();
        }
        if (id.isEmpty())
            id = serial;
        return id;
    }));
}

QString DeviceController::deviceName() const
{
    if (!m_profile.name.isEmpty())
        return m_profile.name;
    const AdbDevice dev = currentDevice();
    return dev.model.isEmpty() ? QStringLiteral("the device") : dev.model;
}

void DeviceController::setBusyText(const QString& text, const QString& detail)
{
    m_busyText = text;
    m_busyDetail = detail;
    Q_EMIT busyChanged();
}

void DeviceController::setMediaFile(const QString& oldKey, const QString& newKey, qint64 size)
{
    if (!m_state.valid)
        return;
    if (!oldKey.isEmpty())
        m_state.mediaFiles.remove(oldKey);
    m_state.mediaFiles.insert(newKey, size);
    Q_EMIT stateChanged();
}

void DeviceController::setProfile(const DeviceProfile& profile)
{
    m_profile = profile;
    AppSettings::setDeviceProfile(profile);
    Q_EMIT currentDeviceChanged();
    refreshState();
}

void DeviceController::refreshState()
{
    if (m_serial.isEmpty() || !m_profile.isConfigured())
        return;
    if (m_scanning)
    {
        m_rescanRequested = true;
        return;
    }
    m_scanning = true;
    m_rescanRequested = false;
    setBusyText(QStringLiteral("Reading files from %1...").arg(deviceName()));
    Q_EMIT scanningChanged(true);
    Q_EMIT statusMessage(QStringLiteral("Reading device contents..."));

    struct Result
    {
        bool ok = false;
        DeviceState state;
        QString error;
    };
    const QString serial = m_serial;
    const DeviceProfile profile = m_profile;
    const int request = m_profileRequest;
    auto* watcher = new QFutureWatcher<Result>(this);
    connect(watcher, &QFutureWatcher<Result>::progressTextChanged, this, [this, request](const QString& text) {
        if (m_scanning && request == m_profileRequest)
            setBusyText(m_busyText, text);
    });
    connect(watcher, &QFutureWatcher<Result>::finished, this, [this, watcher, request]() {
        Result r = watcher->result();
        watcher->deleteLater();
        if (request != m_profileRequest)
            return; // cancelled, or another device was selected, which owns m_scanning now
        m_scanning = false;
        Q_EMIT scanningChanged(false);
        Q_EMIT busyChanged();
        if (r.ok)
        {
            m_state = std::move(r.state);
            Q_EMIT statusMessage(QStringLiteral("Device scanned: %1 in ROM folder").arg(Format::count(m_state.romFiles.size(), QStringLiteral("file"))));
        }
        else
        {
            m_state = DeviceState();
            Q_EMIT statusMessage(QStringLiteral("Could not read the device: %1").arg(r.error));
        }
        Q_EMIT stateChanged();
        if (m_rescanRequested)
            refreshState();
    });
    watcher->setFuture(QtConcurrent::run([serial, profile](QPromise<Result>& promise) {
        // The scanner's steps become the busy dialog's detail line. A promise only reports rising progress values.
        int step = 0;
        promise.setProgressRange(0, 100);
        Result r;
        r.ok = DeviceScanner::scan(serial, profile, &r.state, &r.error,
                                   [&](const QString& status) { promise.setProgressValueAndText(++step, status); });
        promise.addResult(std::move(r));
    }));
}
