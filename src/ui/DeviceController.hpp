#pragma once

#include "adb/AdbClient.hpp"
#include "sync/DeviceState.hpp"

#include <QObject>

// Owns the adb server connection, the device list, the selected device, its
// folder profile and the latest scan of its ROM/media folders.
class DeviceController : public QObject
{
    Q_OBJECT
public:
    explicit DeviceController(QObject* parent = nullptr);

    void start();
    QString adbPath() const
    {
        return m_adbPath;
    }
    void setAdbPath(const QString& path);
    bool isServerRunning() const
    {
        return m_tracker.isConnected();
    }

    const QVector<AdbDevice>& devices() const
    {
        return m_tracker.devices();
    }
    QString currentSerial() const
    {
        return m_serial;
    }
    AdbDevice currentDevice() const;
    bool hasDevice() const
    {
        return !m_serial.isEmpty() && !m_profile.id.isEmpty();
    }
    void setCurrentSerial(const QString& serial);

    const DeviceProfile& profile() const
    {
        return m_profile;
    }
    void setProfile(const DeviceProfile& profile);

    const DeviceState& state() const
    {
        return m_state;
    }
    bool isScanning() const
    {
        return m_scanning;
    }
    void refreshState();
    // Records a media file the app copied to the device, without a rescan. oldKey (may be empty) is removed.
    void setMediaFile(const QString& oldKey, const QString& newKey, qint64 size);

    // Connecting to the device (resolving its id) or reading its folders.
    bool isBusy() const
    {
        return m_connecting || m_scanning;
    }
    QString busyText() const
    {
        return m_busyText;
    }
    QString busyDetail() const
    {
        return m_busyDetail;
    }
    // Stops waiting for the device's id or scan and deselects it, as before it was connected. adb calls already
    // running finish in the background and their results are dropped. The device is not selected automatically
    // again until it reconnects.
    void cancel();

Q_SIGNALS:
    void serverStatusChanged(bool running, const QString& message);
    void devicesChanged();
    void currentDeviceChanged();
    void profileNeeded();
    void stateChanged();
    void scanningChanged(bool scanning);
    void statusMessage(const QString& message);
    void busyChanged();

private:
    void startServer();
    void onDevicesChanged(const QVector<AdbDevice>& devices);
    QString deviceName() const;
    void setBusyText(const QString& text, const QString& detail = {});

    AdbDeviceTracker m_tracker;
    QString m_adbPath;
    QString m_serial;
    DeviceProfile m_profile;
    DeviceState m_state;
    bool m_scanning = false;
    bool m_connecting = false;
    QString m_busyText;
    QString m_busyDetail;
    QString m_dismissedSerial; // cancelled by the user
    bool m_rescanRequested = false;
    int m_profileRequest = 0;
};
