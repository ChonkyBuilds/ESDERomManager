#pragma once

#include <QString>

namespace Format
{
// "1.4 GB", "512 KB", "12 B"
QString size(qint64 bytes);
// "1.4 GB/s"
QString speed(double bytesPerSecond);
// "1 game", "3 games" (plural defaults to singular + "s")
QString count(qint64 n, const QString& singular, const QString& plural = QString());
// "1h 02m", "3m 05s", "12s"
QString duration(qint64 seconds);
} // namespace Format
