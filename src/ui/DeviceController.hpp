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

Q_SIGNALS:
    void serverStatusChanged(bool running, const QString& message);
    void devicesChanged();
    void currentDeviceChanged();
    void profileNeeded();
    void stateChanged();
    void scanningChanged(bool scanning);
    void statusMessage(const QString& message);

private:
    void startServer();
    void onDevicesChanged(const QVector<AdbDevice>& devices);

    AdbDeviceTracker m_tracker;
    QString m_adbPath;
    QString m_serial;
    DeviceProfile m_profile;
    DeviceState m_state;
    bool m_scanning = false;
    bool m_rescanRequested = false;
    int m_profileRequest = 0;
};
