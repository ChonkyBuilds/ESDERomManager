#pragma once

#include "esde/Gamelist.hpp"

#include <QHash>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

struct GameFile
{
    QString relPath; // relative to the system ROM folder
    qint64 size = 0;
};

struct MediaFile
{
    QString type;    // covers, screenshots, videos, ...
    QString relPath; // relative to <media>/<system>/<type>/
    qint64 size = 0;
};

struct Game
{
    QString system;
    QString relPath; // the path ES-DE uses for the game (file, .m3u or folder)
    QString key;     // system + '/' + relPath; unique id used everywhere
    QString name;
    QString sortName;
    bool isDirectory = false;
    bool hidden = false;
    bool favorite = false;
    bool hasMetadata = false;
    QString genre;
    QString developer;
    QString publisher;
    QString releaseDate; // ES-DE format 19940101T000000
    QString players;
    QString description;
    double rating = -1.0;

    QVector<GameFile> files; // every file that belongs to the game
    qint64 totalSize = 0;
    QVector<MediaFile> media;
    qint64 mediaSize = 0;
    QStringList collections;

    QString releaseYear() const
    {
        return releaseDate.left(4);
    }
};

struct SystemInfo
{
    QString name;
    QString fullName;
    Gamelist gamelist;
    bool hasGamelist = false;
    int gameCount = 0;
    qint64 totalSize = 0;
};

struct Library
{
    QString romDir;
    QString esdeDir;
    QString mediaDir;

    QVector<SystemInfo> systems;
    QHash<QString, int> systemIndex;
    QVector<Game> games;
    QHash<QString, int> gameIndex;
    QMap<QString, QStringList> collections; // name -> game keys
    // Lower-case system folders left alone on both sides: not scanned, not listed as device-only, and their
    // gamelists, media and collection entries are not touched by a sync.
    QSet<QString> excludedSystems;

    bool isExcluded(const QString& system) const
    {
        return !excludedSystems.isEmpty() && excludedSystems.contains(system.toLower());
    }

    const Game* game(const QString& key) const
    {
        const auto it = gameIndex.constFind(key);
        return it == gameIndex.constEnd() ? nullptr : &games[it.value()];
    }
    const SystemInfo* system(const QString& name) const
    {
        const auto it = systemIndex.constFind(name);
        return it == systemIndex.constEnd() ? nullptr : &systems[it.value()];
    }
    QString localRomPath(const Game& g, const GameFile& f) const
    {
        return romDir + QLatin1Char('/') + g.system + QLatin1Char('/') + f.relPath;
    }
    QString localMediaPath(const Game& g, const MediaFile& m) const
    {
        return mediaDir + QLatin1Char('/') + g.system + QLatin1Char('/') + m.type + QLatin1Char('/') + m.relPath;
    }
};
