#pragma once

#include <QString>
#include <QStringList>

namespace Shell
{
// Quotes a string for a POSIX shell (Android's mksh): 'it'\''s'
QString quote(const QString& value);

// Joins a command prefix with many quoted arguments, splitting into several
// commands so that each stays below maxLength bytes (adb service requests are
// limited to 64 KiB).
QStringList batchCommands(const QString& prefix, const QStringList& args, int maxLength = 30000);
} // namespace Shell
