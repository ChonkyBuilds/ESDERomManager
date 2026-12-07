#pragma once

#include "sync/DeviceState.hpp"

#include <QSet>
#include <QStringList>

struct SyncOptions
{
    QSet<QString> mediaTypes;      // media folders to copy
    bool syncGamelists = true;     // write gamelist.xml for synced systems
    bool syncCollections = true;   // write custom collections filtered to synced games
    bool enableCollections = true; // add synced collections to CollectionSystemsCustom
    bool preservePlayStats = true; // keep playcount/lastplayed recorded on the device
    bool restartEsde = true;       // restart a running ES-DE after the sync, so it loads the changes
    bool cleanEmptyFolders = true; // remove folders left empty by deletions
    bool deleteOrphanMedia = false; // media on the device whose game is not on the device
};

struct PushOp
{
    enum Kind
    {
        Rom,
        Media
    };
    Kind kind = Rom;
    QString gameKey;
    QString localPath;
    QString remotePath;
    qint64 size = 0;
};

struct SyncPlan
{
    QVector<PushOp> pushes;
    QStringList deleteFiles; // absolute remote paths
    QStringList deleteDirs;  // absolute remote folders (rm -rf)

    QStringList copyGames;   // keys of games newly copied
    QStringList updateGames; // keys of games already (partly) present that get files/media
    QStringList deleteGames; // keys of games removed (desktop or device-only)

    QSet<QString> systemsWithDeletions;
    bool scoped = false;              // planned with a scope: only scopedSystems' gamelists are rewritten
    QSet<QString> scopedSystems;
    QSet<QString> desiredDesktopKeys; // desktop games that will be on the device
    QSet<QString> finalRomPaths;      // "system/rel" of every file AND folder on the device after sync

    qint64 romBytes = 0;
    qint64 mediaBytes = 0;
    int mediaFiles = 0;
    qint64 freedBytes = 0;

    qint64 pushBytes() const
    {
        return romBytes + mediaBytes;
    }
    bool hasFileChanges() const
    {
        return !pushes.isEmpty() || !deleteFiles.isEmpty() || !deleteDirs.isEmpty();
    }
};

namespace SyncPlanner
{
// `scope`, when given, limits the sync to those game keys (desktop or device-only):
// every other game is left exactly as it is on the device, whatever its tick.
SyncPlan plan(const Library& library, const DeviceState& state, const DeviceProfile& profile,
              const QSet<QString>& checkedDesktopKeys, const QVector<DeviceOnlyItem>& deviceOnly,
              const QSet<QString>& checkedDeviceOnlyKeys, const SyncOptions& options,
              const QSet<QString>* scope = nullptr);
} // namespace SyncPlanner
