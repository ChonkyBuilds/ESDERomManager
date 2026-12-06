#include "adb/AdbClient.hpp"

#include "adb/AdbParsers.hpp"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QBuffer>
#include <QHash>
#include <QHostAddress>
#include <QMutex>
#include <QTcpSocket>
#include <QtEndian>

#include <atomic>

namespace
{
std::atomic<quint16> g_serverPort{5037};

constexpr int kConnectTimeoutMs = 3000;
constexpr int kIoTimeoutMs = 60000;
constexpr qint64 kSyncDataMax = 64 * 1024;
constexpr qint64 kWriteHighWater = 4 * 1024 * 1024;

QMutex g_featureMutex;
QHash<QString, QStringList> g_featureCache;

// Blocking helper around a QTcpSocket connected to the adb server.
class ServerConnection
{
public:
    QTcpSocket socket;
    QString error;

    bool connect()
    {
        socket.connectToHost(QHostAddress::LocalHost, g_serverPort.load());
        if (!socket.waitForConnected(kConnectTimeoutMs))
        {
            error = QStringLiteral("Cannot connect to the adb server on port %1: %2").arg(g_serverPort.load()).arg(socket.errorString());
            return false;
        }
        socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);
        return true;
    }

    bool writeAll(const QByteArray& data, int timeoutMs = kIoTimeoutMs)
    {
        if (socket.write(data) != data.size())
        {
            error = QStringLiteral("Write to adb failed: %1").arg(socket.errorString());
            return false;
        }
        while (socket.bytesToWrite() > 0)
        {
            if (!socket.waitForBytesWritten(timeoutMs))
            {
                error = QStringLiteral("Write to adb failed: %1").arg(socket.errorString());
                return false;
            }
        }
        return true;
    }

    bool readExact(char* buffer, qint64 size, int timeoutMs = kIoTimeoutMs)
    {
        qint64 got = 0;
        while (got < size)
        {
            if (socket.bytesAvailable() == 0 && !socket.waitForReadyRead(timeoutMs))
            {
                if (socket.bytesAvailable() == 0)
                {
                    error = socket.state() == QAbstractSocket::ConnectedState
                                ? QStringLiteral("Timed out waiting for adb")
                                : QStringLiteral("adb closed the connection");
                    return false;
                }
            }
            const qint64 n = socket.read(buffer + got, size - got);
            if (n < 0)
            {
                error = QStringLiteral("Read from adb failed: %1").arg(socket.errorString());
                return false;
            }
            got += n;
        }
        return true;
    }

    bool readExact(QByteArray* out, qint64 size, int timeoutMs = kIoTimeoutMs)
    {
        out->resize(size);
        return size == 0 || readExact(out->data(), size, timeoutMs);
    }

    QByteArray readToEnd(int timeoutMs, bool* timedOut = nullptr)
    {
        QByteArray out;
        if (timedOut)
            *timedOut = false;
        for (;;)
        {
            out += socket.readAll();
            if (socket.state() != QAbstractSocket::ConnectedState)
                break;
            if (!socket.waitForReadyRead(timeoutMs))
            {
                out += socket.readAll();
                if (socket.state() == QAbstractSocket::ConnectedState && timedOut)
                    *timedOut = true;
                break;
            }
        }
        out += socket.readAll();
        return out;
    }

    bool readHexLength(quint32* length)
    {
        char hex[4];
        if (!readExact(hex, 4))
            return false;
        bool ok = false;
        *length = QByteArray(hex, 4).toUInt(&ok, 16);
        if (!ok)
        {
            error = QStringLiteral("Malformed length from adb");
            return false;
        }
        return true;
    }

    bool readHexString(QByteArray* out)
    {
        quint32 length = 0;
        return readHexLength(&length) && readExact(out, length);
    }

    // Sends a service request and waits for OKAY/FAIL.
    bool request(const QString& service)
    {
        const QByteArray payload = service.toUtf8();
        if (payload.size() > 0xFFFF)
        {
            error = QStringLiteral("adb request too long");
            return false;
        }
        const QByteArray header = QByteArray::number(payload.size(), 16).rightJustified(4, '0');
        if (!writeAll(header + payload))
            return false;
        char status[4];
        if (!readExact(status, 4))
            return false;
        if (memcmp(status, "OKAY", 4) == 0)
            return true;
        if (memcmp(status, "FAIL", 4) == 0)
        {
            QByteArray message;
            if (readHexString(&message))
                error = QString::fromUtf8(message);
            else
                error = QStringLiteral("adb request failed");
            return false;
        }
        error = QStringLiteral("Unexpected adb response: %1").arg(QString::fromLatin1(status, 4));
        return false;
    }

    bool openTransport(const QString& serial)
    {
        return connect() && request(QStringLiteral("host:transport:%1").arg(serial));
    }
};

void putU32(char* out, quint32 value)
{
    qToLittleEndian(value, out);
}
quint32 getU32(const char* in)
{
    return qFromLittleEndian<quint32>(in);
}
quint64 getU64(const char* in)
{
    return qFromLittleEndian<quint64>(in);
}
} // namespace

struct AdbSync::Connection : ServerConnection
{
};

// ============================================================================
// AdbClient
// ============================================================================

void AdbClient::setServerPort(quint16 port)
{
    g_serverPort = port;
}

quint16 AdbClient::serverPort()
{
    return g_serverPort.load();
}

bool AdbClient::hostQuery(const QString& request, QString* response, QString* error, int timeoutMs)
{
    ServerConnection c;
    if (!c.connect() || !c.request(request))
    {
        if (error)
            *error = c.error;
        return false;
    }
    quint32 length = 0;
    QByteArray data;
    if (!c.readHexLength(&length) || !c.readExact(&data, length, timeoutMs))
    {
        if (error)
            *error = c.error;
        return false;
    }
    if (response)
        *response = QString::fromUtf8(data);
    return true;
}

bool AdbClient::isServerRunning()
{
    return hostQuery(QStringLiteral("host:version"), nullptr, nullptr, 2000);
}

bool AdbClient::devices(QVector<AdbDevice>* devices, QString* error)
{
    QString text;
    if (!hostQuery(QStringLiteral("host:devices-l"), &text, error))
        return false;
    *devices = AdbParsers::parseDevicesLong(text);
    return true;
}

bool AdbClient::connectDevice(const QString& hostPort, QString* message)
{
    QString response, error;
    if (!hostQuery(QStringLiteral("host:connect:%1").arg(hostPort), &response, &error, 30000))
    {
        if (message)
            *message = error;
        return false;
    }
    if (message)
        *message = response.trimmed();
    return response.startsWith(QLatin1String("connected to")) || response.startsWith(QLatin1String("already connected"));
}

bool AdbClient::disconnectDevice(const QString& hostPort, QString* message)
{
    QString response, error;
    const bool ok = hostQuery(QStringLiteral("host:disconnect:%1").arg(hostPort), &response, &error);
    if (message)
        *message = ok ? response.trimmed() : error;
    clearFeatureCache(hostPort);
    return ok;
}

bool AdbClient::pair(const QString& hostPort, const QString& code, QString* message)
{
    QString response, error;
    if (!hostQuery(QStringLiteral("host:pair:%1:%2").arg(code.trimmed(), hostPort.trimmed()), &response, &error, 60000))
    {
        if (message)
            *message = error;
        return false;
    }
    if (message)
        *message = response.trimmed();
    return response.contains(QLatin1String("Successfully paired"));
}

bool AdbClient::mdnsServices(QVector<MdnsService>* services, QString* error)
{
    QString text;
    if (!hostQuery(QStringLiteral("host:mdns:services"), &text, error))
        return false;
    *services = AdbParsers::parseMdnsServices(text);
    return true;
}

QStringList AdbClient::features(const QString& serial)
{
    {
        QMutexLocker lock(&g_featureMutex);
        auto it = g_featureCache.constFind(serial);
        if (it != g_featureCache.constEnd())
            return it.value();
    }
    QString text;
    if (!hostQuery(QStringLiteral("host-serial:%1:features").arg(serial), &text, nullptr))
        return {};
    const QStringList list = text.trimmed().split(QLatin1Char(','), Qt::SkipEmptyParts);
    QMutexLocker lock(&g_featureMutex);
    g_featureCache.insert(serial, list);
    return list;
}

bool AdbClient::hasFeature(const QString& serial, const QString& feature)
{
    return features(serial).contains(feature);
}

void AdbClient::clearFeatureCache(const QString& serial)
{
    QMutexLocker lock(&g_featureMutex);
    g_featureCache.remove(serial);
}

ShellResult AdbClient::shell(const QString& serial, const QString& command, int timeoutMs)
{
    ShellResult result;
    const bool v2 = hasFeature(serial, QStringLiteral("shell_v2"));

    ServerConnection c;
    if (!c.openTransport(serial))
    {
        result.error = c.error;
        return result;
    }

    if (v2)
    {
        if (!c.request(QStringLiteral("shell,v2,raw:") + command))
        {
            result.error = c.error;
            return result;
        }
        for (;;)
        {
            char header[5];
            if (!c.readExact(header, 5, timeoutMs))
            {
                result.error = c.error;
                return result;
            }
            const quint8 id = static_cast<quint8>(header[0]);
            const quint32 length = getU32(header + 1);
            QByteArray payload;
            if (!c.readExact(&payload, length, timeoutMs))
            {
                result.error = c.error;
                return result;
            }
            if (id == 1)
                result.stdOut += payload;
            else if (id == 2)
                result.stdErr += payload;
            else if (id == 3)
            {
                result.exitCode = payload.isEmpty() ? 0 : static_cast<quint8>(payload[0]);
                result.ok = true;
                return result;
            }
        }
    }

    // Legacy shell: append a marker to recover the exit code.
    static const QByteArray marker("__ERM_EXIT__");
    if (!c.request(QStringLiteral("shell:%1 ; echo %2$?").arg(command, QString::fromLatin1(marker))))
    {
        result.error = c.error;
        return result;
    }
    bool timedOut = false;
    QByteArray out = c.readToEnd(timeoutMs, &timedOut);
    out.replace("\r\n", "\n");
    const int pos = out.lastIndexOf(marker);
    if (pos >= 0)
    {
        result.exitCode = out.mid(pos + marker.size()).trimmed().toInt();
        out.truncate(pos);
        result.ok = true;
    }
    else
    {
        result.error = timedOut ? QStringLiteral("Timed out") : QStringLiteral("Shell ended unexpectedly");
    }
    result.stdOut = out;
    return result;
}

QString AdbClient::getprop(const QString& serial, const QString& property)
{
    const ShellResult r = shell(serial, QStringLiteral("getprop %1").arg(property), 10000);
    return r.ok ? r.out().trimmed() : QString();
}

// ============================================================================
// AdbSync
// ============================================================================

AdbSync::AdbSync(QString serial)
    : m_serial(std::move(serial))
{
}

AdbSync::~AdbSync()
{
    close();
}

bool AdbSync::setError(QString* error, const QString& message)
{
    if (error)
        *error = message;
    return false;
}

bool AdbSync::open(QString* error)
{
    close();
    m_cancelled = false;
    const QStringList feats = AdbClient::features(m_serial);
    m_statV2 = feats.contains(QStringLiteral("stat_v2"));
    m_listV2 = feats.contains(QStringLiteral("ls_v2"));


    auto conn = std::make_unique<Connection>();
    if (!conn->openTransport(m_serial) || !conn->request(QStringLiteral("sync:")))
        return setError(error, conn->error);
    m_conn = std::move(conn);
    return true;
}

void AdbSync::close()
{
    if (!m_conn)
        return;
    if (m_conn->socket.state() == QAbstractSocket::ConnectedState)
    {
        char quit[8] = {'Q', 'U', 'I', 'T', 0, 0, 0, 0};
        m_conn->socket.write(quit, 8);
        m_conn->socket.waitForBytesWritten(1000);
        m_conn->socket.disconnectFromHost();
    }
    m_conn.reset();
}

bool AdbSync::isOpen() const
{
    return m_conn && m_conn->socket.state() == QAbstractSocket::ConnectedState;
}

bool AdbSync::sendRequest(const char id[4], const QByteArray& payload)
{
    QByteArray msg(8, Qt::Uninitialized);
    memcpy(msg.data(), id, 4);
    putU32(msg.data() + 4, static_cast<quint32>(payload.size()));
    msg += payload;
    return m_conn->writeAll(msg);
}

bool AdbSync::readId(char id[4], quint32* value)
{
    char buf[8];
    if (!m_conn->readExact(buf, 8))
        return false;
    memcpy(id, buf, 4);
    *value = getU32(buf + 4);
    return true;
}

bool AdbSync::readFailMessage(quint32 length, QString* error)
{
    // adbd ends the sync session after any FAIL, so close our side too; the
    // next operation must reopen.
    QByteArray message;
    const bool gotMessage = length > 0 && length < 64 * 1024 && m_conn->readExact(&message, length, 5000);
    close();
    return setError(error, gotMessage ? QString::fromUtf8(message) : QStringLiteral("adb sync failed"));
}

bool AdbSync::stat(const QString& remotePath, RemoteEntry* entry, QString* error, bool* notFound)
{
    if (notFound)
        *notFound = false;
    if (!isOpen() && !open(error))
        return false;
    const QByteArray path = remotePath.toUtf8();

    if (m_statV2)
    {
        if (!sendRequest("STA2", path))
            return setError(error, m_conn->error);
        char buf[72];
        if (!m_conn->readExact(buf, 72))
            return setError(error, m_conn->error);
        if (memcmp(buf, "STA2", 4) != 0)
            return setError(error, QStringLiteral("Unexpected stat response"));
        const quint32 err = getU32(buf + 4);
        if (err != 0)
        {
            if (notFound)
                *notFound = (err == 2); // ENOENT
            return setError(error, QStringLiteral("stat %1 failed (errno %2)").arg(remotePath).arg(err));
        }
        entry->name = remotePath.section(QLatin1Char('/'), -1);
        entry->mode = getU32(buf + 24);
        entry->size = getU64(buf + 40);
        entry->mtime = static_cast<qint64>(getU64(buf + 56));
        return true;
    }

    if (!sendRequest("STAT", path))
        return setError(error, m_conn->error);
    char buf[16];
    if (!m_conn->readExact(buf, 16))
        return setError(error, m_conn->error);
    if (memcmp(buf, "STAT", 4) != 0)
        return setError(error, QStringLiteral("Unexpected stat response"));
    entry->name = remotePath.section(QLatin1Char('/'), -1);
    entry->mode = getU32(buf + 4);
    entry->size = getU32(buf + 8);
    entry->mtime = getU32(buf + 12);
    if (entry->mode == 0)
    {
        if (notFound)
            *notFound = true;
        return setError(error, QStringLiteral("%1 does not exist").arg(remotePath));
    }
    return true;
}

bool AdbSync::list(const QString& remotePath, QVector<RemoteEntry>* entries, QString* error)
{
    entries->clear();
    if (!isOpen() && !open(error))
        return false;
    const QByteArray path = remotePath.toUtf8();
    if (!sendRequest(m_listV2 ? "LIS2" : "LIST", path))
        return setError(error, m_conn->error);

    const int fixed = m_listV2 ? 76 : 20;
    QByteArray buf(fixed, Qt::Uninitialized);
    for (;;)
    {
        if (!m_conn->readExact(buf.data(), fixed))
            return setError(error, m_conn->error);
        const char* d = buf.constData();
        if (memcmp(d, "DONE", 4) == 0)
        {
            // DONE carries a (zero) name length; consume it in case it's not.
            const quint32 nameLength = getU32(d + fixed - 4);
            QByteArray skip;
            if (nameLength > 0 && !m_conn->readExact(&skip, nameLength))
                return setError(error, m_conn->error);
            return true;
        }
        if (memcmp(d, "FAIL", 4) == 0)
            return readFailMessage(getU32(d + 4), error);
        const bool v2 = memcmp(d, "DNT2", 4) == 0;
        const bool v1 = memcmp(d, "DENT", 4) == 0;
        if (!v1 && !v2)
            return setError(error, QStringLiteral("Unexpected list response"));
        const quint32 nameLength = getU32(d + fixed - 4);
        QByteArray name;
        if (!m_conn->readExact(&name, nameLength))
            return setError(error, m_conn->error);
        if (name == "." || name == "..")
            continue;
        RemoteEntry e;
        e.name = QString::fromUtf8(name);
        if (v2)
        {
            if (getU32(d + 4) != 0) // lstat failed for this entry
                continue;
            e.mode = getU32(d + 24);
            e.size = getU64(d + 40);
            e.mtime = static_cast<qint64>(getU64(d + 56));
        }
        else
        {
            e.mode = getU32(d + 4);
            e.size = getU32(d + 8);
            e.mtime = getU32(d + 12);
        }
        entries->append(e);
    }
}

bool AdbSync::pushStream(QIODevice* source, qint64 mtime, const QString& remotePath, const Progress& progress, QString* error)
{
    m_cancelled = false;
    if (!isOpen() && !open(error))
        return false;
    const QByteArray spec = remotePath.toUtf8() + ",33188"; // 0100644
    if (spec.size() > 1024)
        return setError(error, QStringLiteral("Remote path too long: %1").arg(remotePath));
    if (!sendRequest("SEND", spec))
        return setError(error, m_conn->error);

    QByteArray chunk(8 + kSyncDataMax, Qt::Uninitialized);
    memcpy(chunk.data(), "DATA", 4);
    QTcpSocket& sock = m_conn->socket;
    bool writeFailed = false;
    for (;;)
    {
        const qint64 n = source->read(chunk.data() + 8, kSyncDataMax);
        if (n < 0)
        {
            close();
            return setError(error, QStringLiteral("Cannot read local file: %1").arg(source->errorString()));
        }
        if (n == 0)
            break;
        putU32(chunk.data() + 4, static_cast<quint32>(n));
        if (sock.write(chunk.constData(), 8 + n) != 8 + n)
        {
            writeFailed = true;
            break;
        }
        while (sock.bytesToWrite() > kWriteHighWater)
        {
            if (!sock.waitForBytesWritten(kIoTimeoutMs))
            {
                writeFailed = true;
                break;
            }
        }
        if (writeFailed)
            break;
        // The device answers FAIL early on errors (e.g. no space / permission).
        if (sock.bytesAvailable() >= 8)
        {
            writeFailed = true;
            break;
        }
        if (progress && !progress(n))
        {
            m_cancelled = true;
            close();
            return setError(error, QStringLiteral("Cancelled"));
        }
    }

    if (!writeFailed)
    {
        char done[8];
        memcpy(done, "DONE", 4);
        putU32(done + 4, static_cast<quint32>(mtime));
        if (!m_conn->writeAll(QByteArray(done, 8)))
            writeFailed = true;
    }

    char id[4];
    quint32 value = 0;
    if (!readId(id, &value))
    {
        const QString msg = writeFailed ? QStringLiteral("Transfer of %1 failed: %2").arg(remotePath, sock.errorString())
                                        : m_conn->error;
        close();
        return setError(error, msg);
    }
    if (memcmp(id, "OKAY", 4) == 0)
        return true;
    if (memcmp(id, "FAIL", 4) == 0)
    {
        readFailMessage(value, error);
        close(); // the device closes the session after a failure
        return false;
    }
    close();
    return setError(error, QStringLiteral("Unexpected response to SEND"));
}

bool AdbSync::push(const QString& localPath, const QString& remotePath, const Progress& progress, QString* error)
{
    QFile file(localPath);
    if (!file.open(QIODevice::ReadOnly))
        return setError(error, QStringLiteral("Cannot open %1: %2").arg(localPath, file.errorString()));
    const qint64 mtime = QFileInfo(localPath).lastModified().toSecsSinceEpoch();
    return pushStream(&file, mtime, remotePath, progress, error);
}

bool AdbSync::pushData(const QByteArray& data, const QString& remotePath, QString* error)
{
    QBuffer buffer;
    buffer.setData(data);
    buffer.open(QIODevice::ReadOnly);
    return pushStream(&buffer, QDateTime::currentSecsSinceEpoch(), remotePath, {}, error);
}

bool AdbSync::pull(const QString& remotePath, const QString& localPath, const Progress& progress, QString* error)
{
    m_cancelled = false;
    if (!isOpen() && !open(error))
        return false;
    QFile out(localPath);
    if (!out.open(QIODevice::WriteOnly))
        return setError(error, QStringLiteral("Cannot write %1: %2").arg(localPath, out.errorString()));
    if (!sendRequest("RECV", remotePath.toUtf8()))
        return setError(error, m_conn->error);
    QByteArray buf;
    for (;;)
    {
        char id[4];
        quint32 value = 0;
        if (!readId(id, &value))
        {
            out.close();
            out.remove();
            return setError(error, m_conn->error);
        }
        if (memcmp(id, "DATA", 4) == 0)
        {
            if (value > kSyncDataMax * 4 || !m_conn->readExact(&buf, value))
            {
                out.close();
                out.remove();
                close();
                return setError(error, m_conn->error.isEmpty() ? QStringLiteral("Bad data packet") : m_conn->error);
            }
            if (out.write(buf) != buf.size())
            {
                out.close();
                out.remove();
                close();
                return setError(error, QStringLiteral("Cannot write %1").arg(localPath));
            }
            if (progress && !progress(value))
            {
                m_cancelled = true;
                out.close();
                out.remove();
                close();
                return setError(error, QStringLiteral("Cancelled"));
            }
        }
        else if (memcmp(id, "DONE", 4) == 0)
        {
            return true;
        }
        else if (memcmp(id, "FAIL", 4) == 0)
        {
            out.close();
            out.remove();
            return readFailMessage(value, error);
        }
        else
        {
            out.close();
            out.remove();
            close();
            return setError(error, QStringLiteral("Unexpected response to RECV"));
        }
    }
}

bool AdbSync::pullData(const QString& remotePath, QByteArray* data, QString* error, bool* notFound)
{
    data->clear();
    if (notFound)
        *notFound = false;
    if (!isOpen() && !open(error))
        return false;
    if (!sendRequest("RECV", remotePath.toUtf8()))
        return setError(error, m_conn->error);
    QByteArray buf;
    for (;;)
    {
        char id[4];
        quint32 value = 0;
        if (!readId(id, &value))
            return setError(error, m_conn->error);
        if (memcmp(id, "DATA", 4) == 0)
        {
            if (value > kSyncDataMax * 4 || !m_conn->readExact(&buf, value))
            {
                close();
                return setError(error, QStringLiteral("Bad data packet"));
            }
            data->append(buf);
        }
        else if (memcmp(id, "DONE", 4) == 0)
        {
            return true;
        }
        else if (memcmp(id, "FAIL", 4) == 0)
        {
            QString message;
            readFailMessage(value, &message);
            if (notFound)
                *notFound = message.contains(QLatin1String("No such file"));
            return setError(error, message);
        }
        else
        {
            close();
            return setError(error, QStringLiteral("Unexpected response to RECV"));
        }
    }
}

// ============================================================================
// AdbDeviceTracker
// ============================================================================

AdbDeviceTracker::AdbDeviceTracker(QObject* parent)
    : QObject(parent)
{
    m_reconnectTimer.setSingleShot(true);
    m_reconnectTimer.setInterval(2000);
    connect(&m_reconnectTimer, &QTimer::timeout, this, &AdbDeviceTracker::connectToServer);
}

AdbDeviceTracker::~AdbDeviceTracker()
{
    stop();
}

void AdbDeviceTracker::start()
{
    m_running = true;
    connectToServer();
}

void AdbDeviceTracker::stop()
{
    m_running = false;
    m_reconnectTimer.stop();
    if (m_socket)
    {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
    setConnected(false);
}

void AdbDeviceTracker::connectToServer()
{
    if (!m_running)
        return;
    if (m_socket)
    {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
    }
    m_buffer.clear();
    m_handshakeDone = false;
    m_socket = new QTcpSocket(this);
    connect(m_socket, &QTcpSocket::connected, this, [this]() {
        const QByteArray req("host:track-devices-l");
        m_socket->write(QByteArray::number(req.size(), 16).rightJustified(4, '0') + req);
    });
    connect(m_socket, &QTcpSocket::readyRead, this, &AdbDeviceTracker::onReadyRead);
    connect(m_socket, &QTcpSocket::disconnected, this, &AdbDeviceTracker::onDisconnected);
    connect(m_socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError) { onDisconnected(); });
    m_socket->connectToHost(QHostAddress::LocalHost, AdbClient::serverPort());
}

void AdbDeviceTracker::onReadyRead()
{
    m_buffer += m_socket->readAll();
    if (!m_handshakeDone)
    {
        if (m_buffer.size() < 4)
            return;
        if (!m_buffer.startsWith("OKAY"))
        {
            onDisconnected();
            return;
        }
        m_buffer.remove(0, 4);
        m_handshakeDone = true;
        setConnected(true);
    }
    while (m_buffer.size() >= 4)
    {
        bool ok = false;
        const int length = m_buffer.left(4).toInt(&ok, 16);
        if (!ok)
        {
            onDisconnected();
            return;
        }
        if (m_buffer.size() < 4 + length)
            return;
        const QString text = QString::fromUtf8(m_buffer.mid(4, length));
        m_buffer.remove(0, 4 + length);
        const QVector<AdbDevice> devices = AdbParsers::parseDevicesLong(text);
        if (devices != m_devices)
        {
            m_devices = devices;
            Q_EMIT devicesChanged(m_devices);
        }
    }
}

void AdbDeviceTracker::onDisconnected()
{
    setConnected(false);
    if (!m_devices.isEmpty())
    {
        m_devices.clear();
        Q_EMIT devicesChanged(m_devices);
    }
    if (m_running && !m_reconnectTimer.isActive())
        m_reconnectTimer.start();
}

void AdbDeviceTracker::setConnected(bool connected)
{
    if (m_connected == connected)
        return;
    m_connected = connected;
    Q_EMIT serverConnectionChanged(connected);
}
