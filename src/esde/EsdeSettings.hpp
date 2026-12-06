#pragma once

#include <QByteArray>
#include <QHash>
#include <QString>

// ES-DE's es_settings.xml is a flat list of <string name="" value="" /> style
// elements without a root element, so it is parsed with a regex instead of an
// XML reader.
namespace EsdeSettings
{
QHash<QString, QString> parse(const QByteArray& content);
QHash<QString, QString> readFile(const QString& path);

// Replaces (or appends) the value of one setting while leaving every other
// byte of the file untouched.
QByteArray setValue(const QByteArray& content, const QString& type, const QString& name, const QString& value);

// Resolves the ROM / media folder of a desktop ES-DE installation. Handles
// "~" and the %ESPATH% placeholder. Empty when not configured.
QString resolvePath(const QString& value, const QString& esdeDir);
} // namespace EsdeSettings
