#include "adb/AdbParsers.hpp"

#include <QRegularExpression>
#include <QStringList>

namespace AdbParsers
{
QVector<AdbDevice> parseDevicesLong(const QString& text)
{
    QVector<AdbDevice> devices;
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (QString line : lines)
    {
        line = line.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1String("List of devices")) || line.startsWith(QLatin1Char('*')))
            continue;
        const QStringList parts = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (parts.size() < 2)
            continue;
        AdbDevice dev;
        dev.serial = parts[0];
        int i = 1;
        // "no permissions (...)" may contain spaces; state is everything until key:value pairs
        QStringList stateParts;
        for (; i < parts.size() && !parts[i].contains(QLatin1Char(':')); ++i)
            stateParts << parts[i];
        dev.state = stateParts.join(QLatin1Char(' '));
        for (; i < parts.size(); ++i)
        {
            const int colon = parts[i].indexOf(QLatin1Char(':'));
            if (colon <= 0)
                continue;
            const QString key = parts[i].left(colon);
            const QString value = parts[i].mid(colon + 1);
            if (key == QLatin1String("product"))
                dev.product = value;
            else if (key == QLatin1String("model"))
                dev.model = value;
            else if (key == QLatin1String("device"))
                dev.device = value;
            else if (key == QLatin1String("transport_id"))
                dev.transportId = value;
        }
        devices.append(dev);
    }
    return devices;
}

QVector<MdnsService> parseMdnsServices(const QString& text)
{
    QVector<MdnsService> services;
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& rawLine : lines)
    {
        const QString line = rawLine.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1String("List of discovered")))
            continue;
        QStringList parts = line.split(QLatin1Char('\t'), Qt::SkipEmptyParts);
        if (parts.size() < 3)
            parts = line.split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
        if (parts.size() < 3)
            continue;
        MdnsService s;
        s.name = parts[0].trimmed();
        s.type = parts[1].trimmed();
        if (s.type.endsWith(QLatin1Char('.')))
            s.type.chop(1);
        s.address = parts[2].trimmed();
        services.append(s);
    }
    return services;
}

QHash<QString, qint64> parseSizeListing(const QByteArray& text)
{
    QHash<QString, qint64> result;
    const QList<QByteArray> lines = text.split('\n');
    result.reserve(lines.size());
    for (QByteArray line : lines)
    {
        if (line.endsWith('\r'))
            line.chop(1);
        const int space = line.indexOf(' ');
        if (space <= 0)
            continue;
        bool ok = false;
        const qint64 size = line.left(space).toLongLong(&ok);
        if (!ok)
            continue;
        QString path = QString::fromUtf8(line.mid(space + 1));
        if (path.startsWith(QLatin1String("./")))
            path.remove(0, 2);
        if (path.isEmpty())
            continue;
        result.insert(path, size);
    }
    return result;
}

qint64 parseDuTotal(const QString& text)
{
    // 1234<TAB>/storage/emulated/0/ROMs/snes
    qint64 kb = 0;
    for (const QString& line : text.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
    {
        bool ok = false;
        const qint64 v = line.section(QLatin1Char('\t'), 0, 0).trimmed().toLongLong(&ok);
        if (ok)
            kb += v;
    }
    return kb * 1024;
}

bool parseDf(const QString& text, qint64* availableBytes, qint64* totalBytes)
{
    // Filesystem 1K-blocks Used Available Use% Mounted on
    // /dev/fuse  1234      12   1222      1%   /storage/emulated
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QStringList fields;
    for (int i = 1; i < lines.size(); ++i)
    {
        fields += lines[i].split(QRegularExpression(QStringLiteral("\\s+")), Qt::SkipEmptyParts);
    }
    // A long filesystem name may wrap to its own line; join all lines after the header.
    if (fields.size() < 6)
        return false;
    // Take the numbers from the end: total used avail use% mount
    const int n = fields.size();
    // mount point might contain spaces in theory; assume not.
    bool ok1 = false, ok2 = false;
    const qint64 total = fields[n - 5].toLongLong(&ok1);
    const qint64 avail = fields[n - 3].toLongLong(&ok2);
    if (!ok1 || !ok2)
        return false;
    if (availableBytes)
        *availableBytes = avail * 1024;
    if (totalBytes)
        *totalBytes = total * 1024;
    return true;
}

QString trimmedLine(const QByteArray& text)
{
    return QString::fromUtf8(text).trimmed();
}

QString parseResolvedActivity(const QString& text)
{
    // A "priority=... isDefault=true" line may come first; "No activity found" means none.
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (auto it = lines.crbegin(); it != lines.crend(); ++it)
    {
        const QString line = it->trimmed();
        if (line.isEmpty())
            continue;
        const int slash = line.indexOf(QLatin1Char('/'));
        if (slash <= 0 || slash == line.size() - 1 || line.contains(QLatin1Char(' ')) || line.contains(QLatin1Char('=')))
            return {};
        return line;
    }
    return {};
}
} // namespace AdbParsers
