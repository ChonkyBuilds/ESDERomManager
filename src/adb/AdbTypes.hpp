#pragma once

#include <QByteArray>
#include <QMetaType>
#include <QString>
#include <QVector>

struct AdbDevice
{
    QString serial;
    QString state; // device, offline, unauthorized, ...
    QString product;
    QString model;
    QString device;
    QString transportId;

    bool isOnline() const
    {
        return state == QLatin1String("device");
    }
    bool isNetwork() const
    {
        return serial.contains(QLatin1Char(':')) || serial.contains(QLatin1String("._adb-tls-connect."));
    }
    QString displayName() const
    {
        QString name = model.isEmpty() ? serial : QString(model).replace(QLatin1Char('_'), QLatin1Char(' '));
        if (!model.isEmpty())
            name += QStringLiteral(" (%1)").arg(serial);
        return name;
    }
    bool operator==(const AdbDevice& o) const
    {
        return serial == o.serial && state == o.state && model == o.model && transportId == o.transportId;
    }
};
Q_DECLARE_METATYPE(AdbDevice)

struct RemoteEntry
{
    QString name;
    quint32 mode = 0;
    quint64 size = 0;
    qint64 mtime = 0;

    bool isDir() const
    {
        return (mode & 0170000) == 0040000;
    }
    bool isFile() const
    {
        return (mode & 0170000) == 0100000;
    }
    bool isLink() const
    {
        return (mode & 0170000) == 0120000;
    }
};

struct ShellResult
{
    bool ok = false; // transport worked (independent of exitCode)
    int exitCode = -1;
    QByteArray stdOut;
    QByteArray stdErr;
    QString error;

    bool success() const
    {
        return ok && exitCode == 0;
    }
    QString out() const
    {
        return QString::fromUtf8(stdOut);
    }
    QString err() const
    {
        return QString::fromUtf8(stdErr);
    }
};

struct MdnsService
{
    QString name;
    QString type;
    QString address; // ip:port

    bool isPairing() const
    {
        return type.contains(QLatin1String("adb-tls-pairing"));
    }
    bool isConnect() const
    {
        return type.contains(QLatin1String("adb-tls-connect")) || type == QLatin1String("_adb._tcp");
    }
};
