#pragma once

#include "adb/AdbTypes.hpp"

#include <QObject>
#include <QStringList>
#include <QTimer>

#include <functional>
#include <memory>


// Speaks the adb server protocol directly (TCP 127.0.0.1:5037), see
// https://android.googlesource.com/platform/packages/modules/adb/+/HEAD/SERVICES.TXT
// and SYNC.TXT. All functions are blocking and may be called from any thread;
// each call opens its own connection to the server.
class AdbClient
{
public:
    static void setServerPort(quint16 port);
    static quint16 serverPort();

    // Generic host request answered with OKAY + length-prefixed string.
    static bool hostQuery(const QString& request, QString* response, QString* error, int timeoutMs = 10000);

    static bool isServerRunning();
    static bool devices(QVector<AdbDevice>* devices, QString* error);
    static bool connectDevice(const QString& hostPort, QString* message);
    static bool disconnectDevice(const QString& hostPort, QString* message);
    static bool pair(const QString& hostPort, const QString& code, QString* message);
    static bool mdnsServices(QVector<MdnsService>* services, QString* error);

    // Device feature list (cached per serial).
    static QStringList features(const QString& serial);
    static bool hasFeature(const QString& serial, const QString& feature);
    static void clearFeatureCache(const QString& serial);

    // Runs a shell command. Uses shell protocol v2 when available so that
    // stdout/stderr/exit code are reported separately.
    static ShellResult shell(const QString& serial, const QString& command, int timeoutMs = 120000);
    static QString getprop(const QString& serial, const QString& property);
};

// A sync-service session (push/pull/list/stat) on one device.
class AdbSync
{
public:
    // Called with the number of bytes transferred since the last call.
    // Return false to cancel the transfer.
    using Progress = std::function<bool(qint64 bytesDelta)>;

    explicit AdbSync(QString serial);
    ~AdbSync();
    AdbSync(const AdbSync&) = delete;
    AdbSync& operator=(const AdbSync&) = delete;

    // Operations reopen the session automatically when it was closed (adbd
    // closes it after every failure).
    bool open(QString* error = nullptr);
    void close();
    bool isOpen() const;

    // Returns false with *notFound=true when the path does not exist.
    bool stat(const QString& remotePath, RemoteEntry* entry, QString* error = nullptr, bool* notFound = nullptr);
    bool list(const QString& remotePath, QVector<RemoteEntry>* entries, QString* error = nullptr);

    bool push(const QString& localPath, const QString& remotePath, const Progress& progress = {}, QString* error = nullptr);
    bool pushData(const QByteArray& data, const QString& remotePath, QString* error = nullptr);
    bool pull(const QString& remotePath, const QString& localPath, const Progress& progress = {}, QString* error = nullptr);
    bool pullData(const QString& remotePath, QByteArray* data, QString* error = nullptr, bool* notFound = nullptr);

    bool wasCancelled() const
    {
        return m_cancelled;
    }

private:
    bool sendRequest(const char id[4], const QByteArray& payload);
    bool readId(char id[4], quint32* value);
    bool readFailMessage(quint32 length, QString* error);
    bool pushStream(class QIODevice* source, qint64 mtime, const QString& remotePath, const Progress& progress, QString* error);
    bool setError(QString* error, const QString& message);

    struct Connection;
    QString m_serial;
    std::unique_ptr<Connection> m_conn;
    bool m_statV2 = false;
    bool m_listV2 = false;
    bool m_cancelled = false;
};

// Keeps a host:track-devices-l connection open and reports device changes.
// Lives in the GUI thread (asynchronous socket).
class QTcpSocket;

class AdbDeviceTracker : public QObject
{
    Q_OBJECT
public:
    explicit AdbDeviceTracker(QObject* parent = nullptr);
    ~AdbDeviceTracker() override;

    void start();
    void stop();
    bool isConnected() const
    {
        return m_connected;
    }
    const QVector<AdbDevice>& devices() const
    {
        return m_devices;
    }

Q_SIGNALS:
    void devicesChanged(const QVector<AdbDevice>& devices);
    void serverConnectionChanged(bool connected);

private:
    void connectToServer();
    void onReadyRead();
    void onDisconnected();
    void setConnected(bool connected);

    QTcpSocket* m_socket = nullptr;
    QTimer m_reconnectTimer;
    QByteArray m_buffer;
    bool m_handshakeDone = false;
    bool m_connected = false;
    bool m_running = false;
    QVector<AdbDevice> m_devices;
};
