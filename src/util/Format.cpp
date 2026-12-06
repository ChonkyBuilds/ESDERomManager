#include "util/Format.hpp"

#include <QLocale>

namespace Format
{
QString size(qint64 bytes)
{
    if (bytes < 0)
        return QStringLiteral("?");
    static const char* units[] = {"B", "KB", "MB", "GB", "TB"};
    double value = static_cast<double>(bytes);
    int unit = 0;
    while (value >= 1024.0 && unit < 4)
    {
        value /= 1024.0;
        ++unit;
    }
    if (unit == 0)
        return QStringLiteral("%1 B").arg(bytes);
    const int decimals = value < 10.0 ? 2 : (value < 100.0 ? 1 : 0);
    return QStringLiteral("%1 %2").arg(QString::number(value, 'f', decimals), QLatin1String(units[unit]));
}

QString speed(double bytesPerSecond)
{
    if (bytesPerSecond <= 0)
        return QStringLiteral("-");
    return size(static_cast<qint64>(bytesPerSecond)) + QStringLiteral("/s");
}

QString duration(qint64 seconds)
{
    if (seconds < 0)
        return QStringLiteral("-");
    const qint64 h = seconds / 3600;
    const qint64 m = (seconds % 3600) / 60;
    const qint64 s = seconds % 60;
    if (h > 0)
        return QStringLiteral("%1h %2m").arg(h).arg(m, 2, 10, QLatin1Char('0'));
    if (m > 0)
        return QStringLiteral("%1m %2s").arg(m).arg(s, 2, 10, QLatin1Char('0'));
    return QStringLiteral("%1s").arg(s);
}

QString count(qint64 n, const QString& singular, const QString& plural)
{
    const QString word = n == 1 ? singular : (plural.isEmpty() ? singular + QLatin1Char('s') : plural);
    return QString::number(n) + QLatin1Char(' ') + word;
}
} // namespace Format
