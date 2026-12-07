#pragma once

#include "adb/AdbTypes.hpp"

#include <QHash>

// Pure text parsers for adb/toybox output (unit tested).
namespace AdbParsers
{
// Output of host:devices-l
QVector<AdbDevice> parseDevicesLong(const QString& text);

// Output of host:mdns:services ("name\ttype\tip:port" per line)
QVector<MdnsService> parseMdnsServices(const QString& text);

// Output of `find . -type f -exec stat -c '%s %n' {} +` run inside a folder.
// Returns relative path ("sub/file.zip", without "./") -> size.
QHash<QString, qint64> parseSizeListing(const QByteArray& text);

// Output of `du -sk <path>...`: the sum of the sizes, in bytes. Lines that don't start with a number are skipped.
qint64 parseDuTotal(const QString& text);

// Output of `df -k <path>`: available / total bytes. Returns false on parse error.
bool parseDf(const QString& text, qint64* availableBytes, qint64* totalBytes);

// Value of a getprop line, trimmed.
QString trimmedLine(const QByteArray& text);

// Output of `cmd package resolve-activity --brief ...`: the resolved component
// ("package/.Activity", the last line), or empty when nothing resolved.
QString parseResolvedActivity(const QString& text);
} // namespace AdbParsers
