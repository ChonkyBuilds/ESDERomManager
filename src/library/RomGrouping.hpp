#pragma once

#include <QByteArray>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

// Groups the files of one system folder into games: a .cue owns its .bin
// tracks, a .m3u owns its discs, a .gdi its tracks, a .ccd its .img/.sub...
// (unit tested, no file system access).
namespace RomGrouping
{
struct File
{
    QString relPath; // relative to the system folder, '/' separated
    qint64 size = 0;
    bool hidden = false; // inside a dot-folder or a dot-file
};

struct Group
{
    QString relPath;     // the game file
    QStringList members; // relPaths of every file, game file first
};

// Lower-case extension without dot ("Game.Disc1.CUE" -> "cue").
QString extension(const QString& path);
// Path without the last extension ("a/b.c.zip" -> "a/b.c").
QString stem(const QString& path);

bool isContainerExtension(const QString& ext);

// File references of a container, resolved against the container's folder
// and normalized ("../" collapsed). Paths are relative to the system folder.
QStringList parseReferences(const QString& containerRelPath, const QByteArray& content);

// ES-DE treats folders named like files ("Game.ps3", "Game.wiiu") as games.
bool looksLikeDirectoryGame(const QString& dirName);

// readFile returns the content of a container file (relPath -> bytes).
// gameExtensions: the extensions ES-DE accepts for the system (EsdeSystems::extensions); a file with another
// extension is no game, and a container with another extension claims no members. Empty: any extension.
QVector<Group> group(const QVector<File>& files, const QSet<QString>& ignoredExtensions,
                     const std::function<QByteArray(const QString&)>& readFile,
                     const QSet<QString>& gameExtensions = {});
} // namespace RomGrouping
