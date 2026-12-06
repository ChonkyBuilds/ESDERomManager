#pragma once

#include <QByteArray>
#include <QMap>
#include <QString>
#include <QStringList>

// ES-DE custom collections: <ES-DE>/collections/custom-<name>.cfg, one ROM
// path per line, normally written as %ROMPATH%/<system>/<relative path>.
namespace Collections
{
// Parses a collection file into game keys ("system/relative/path").
// Absolute paths below romDir are accepted as well.
QStringList parse(const QByteArray& content, const QString& romDir = {});
QByteArray serialize(const QStringList& gameKeys);

// "custom-Favorites RPGs.cfg" -> "Favorites RPGs"; empty if not a custom collection file.
QString nameFromFileName(const QString& fileName);
QString fileNameFromName(const QString& name);

// Reads every custom-*.cfg in a collections folder: name -> keys.
QMap<QString, QStringList> loadFolder(const QString& collectionsDir, const QString& romDir);
} // namespace Collections
