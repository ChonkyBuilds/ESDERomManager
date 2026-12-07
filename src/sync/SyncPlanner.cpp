#include "sync/SyncPlanner.hpp"

#include "library/RomGrouping.hpp"

namespace
{
void addWithParents(QSet<QString>& set, const QString& key)
{
    set.insert(key);
    int slash = key.lastIndexOf(QLatin1Char('/'));
    while (slash > 0)
    {
        const QString parent = key.left(slash);
        if (set.contains(parent))
            break;
        set.insert(parent);
        slash = parent.lastIndexOf(QLatin1Char('/'));
    }
}
bool isBelow(const QString& key, const QSet<QString>& dirs)
{
    if (dirs.isEmpty())
        return false;
    int slash = key.lastIndexOf(QLatin1Char('/'));
    while (slash > 0)
    {
        if (dirs.contains(key.left(slash)))
            return true;
        slash = key.lastIndexOf(QLatin1Char('/'), slash - 1);
    }
    return false;
}
} // namespace

namespace SyncPlanner
{
SyncPlan plan(const Library& library, const DeviceState& state, const DeviceProfile& profile,
              const QSet<QString>& checkedDesktopKeys, const QVector<DeviceOnlyItem>& deviceOnly,
              const QSet<QString>& checkedDeviceOnlyKeys, const SyncOptions& options,
              const QSet<QString>* scope)
{
    SyncPlan plan;
    plan.scoped = scope != nullptr;
    const QString romRoot = profile.romDir;
    const QString mediaRoot = profile.effectiveMediaDir();
    const QHash<QString, QStringList> deviceMedia = DeviceStatus::mediaByStem(state);

    QSet<QString> deletedRomKeys;     // files
    QSet<QString> deletedDirKeys;     // folders
    QSet<QString> deletedMediaKeys;
    QSet<QString> mediaStemsOnDevice; // "system/stem" of games that stay / arrive

    auto deleteMediaForStem = [&](const QString& stemKey) {
        const auto it = deviceMedia.constFind(stemKey);
        if (it == deviceMedia.constEnd())
            return;
        for (const QString& mk : it.value())
        {
            if (deletedMediaKeys.contains(mk))
                continue;
            deletedMediaKeys.insert(mk);
            plan.deleteFiles << mediaRoot + QLatin1Char('/') + mk;
            plan.freedBytes += state.mediaFiles.value(mk);
        }
    };

    auto inScope = [scope](const QString& key) { return !scope || scope->contains(key); };

    for (const Game& g : library.games)
    {
        const bool desired = checkedDesktopKeys.contains(g.key);
        const QString sysPrefix = g.system + QLatin1Char('/');
        const QString stemKey = sysPrefix + RomGrouping::stem(g.relPath);

        if (!inScope(g.key))
        {
            // Untouched: it stays on the device if any of its files are there.
            for (const GameFile& f : g.files)
            {
                if (state.romFiles.contains(sysPrefix + f.relPath))
                {
                    plan.desiredDesktopKeys.insert(g.key);
                    mediaStemsOnDevice.insert(stemKey);
                    break;
                }
            }
            continue;
        }
        if (scope)
            plan.scopedSystems.insert(g.system);

        if (desired)
        {
            plan.desiredDesktopKeys.insert(g.key);
            mediaStemsOnDevice.insert(stemKey);
            bool anyPresent = false;
            int pushes = 0;
            for (const GameFile& f : g.files)
            {
                const QString key = sysPrefix + f.relPath;
                const auto it = state.romFiles.constFind(key);
                if (it != state.romFiles.constEnd())
                    anyPresent = true;
                if (it == state.romFiles.constEnd() || it.value() != f.size)
                {
                    plan.pushes.append({PushOp::Rom, g.key, library.localRomPath(g, f), romRoot + QLatin1Char('/') + key, f.size});
                    plan.romBytes += f.size;
                    ++pushes;
                }
            }
            int mediaPushes = 0;
            for (const MediaFile& m : g.media)
            {
                if (!options.mediaTypes.contains(m.type))
                    continue;
                const QString mk = DeviceStatus::mediaKey(g, m);
                const auto it = state.mediaFiles.constFind(mk);
                if (it == state.mediaFiles.constEnd() || it.value() != m.size)
                {
                    plan.pushes.append({PushOp::Media, g.key, library.localMediaPath(g, m), mediaRoot + QLatin1Char('/') + mk, m.size});
                    plan.mediaBytes += m.size;
                    ++plan.mediaFiles;
                    ++mediaPushes;
                }
                // The same image in another format (Mario.png for a desktop Mario.jpg): the desktop version replaces it.
                for (const QString& variant : DeviceStatus::imageVariants(g, m, state))
                {
                    if (deletedMediaKeys.contains(variant))
                        continue;
                    deletedMediaKeys.insert(variant);
                    plan.deleteFiles << mediaRoot + QLatin1Char('/') + variant;
                    plan.freedBytes += state.mediaFiles.value(variant);
                    ++mediaPushes; // counts as an update of the game
                }
            }
            if (pushes > 0 && !anyPresent)
                plan.copyGames << g.key;
            else if (pushes > 0 || mediaPushes > 0)
                plan.updateGames << g.key;
        }
        else
        {
            bool anyPresent = false;
            if (g.isDirectory)
            {
                for (const GameFile& f : g.files)
                {
                    const auto it = state.romFiles.constFind(sysPrefix + f.relPath);
                    if (it == state.romFiles.constEnd())
                        continue;
                    anyPresent = true;
                    plan.freedBytes += it.value();
                }
                if (anyPresent)
                {
                    plan.deleteDirs << romRoot + QLatin1Char('/') + sysPrefix + g.relPath;
                    deletedDirKeys.insert(sysPrefix + g.relPath);
                }
            }
            else
            {
                for (const GameFile& f : g.files)
                {
                    const QString key = sysPrefix + f.relPath;
                    const auto it = state.romFiles.constFind(key);
                    if (it == state.romFiles.constEnd())
                        continue;
                    anyPresent = true;
                    deletedRomKeys.insert(key);
                    plan.deleteFiles << romRoot + QLatin1Char('/') + key;
                    plan.freedBytes += it.value();
                }
            }
            if (anyPresent)
            {
                plan.deleteGames << g.key;
                plan.systemsWithDeletions.insert(g.system);
                deleteMediaForStem(stemKey);
            }
        }
    }

    for (const DeviceOnlyItem& item : deviceOnly)
    {
        const QString sysPrefix = item.system + QLatin1Char('/');
        const QString stemKey = sysPrefix + RomGrouping::stem(item.relPath);
        if (!inScope(item.key) || checkedDeviceOnlyKeys.contains(item.key))
        {
            mediaStemsOnDevice.insert(stemKey);
            continue;
        }
        if (scope)
            plan.scopedSystems.insert(item.system);
        plan.deleteGames << item.key;
        plan.systemsWithDeletions.insert(item.system);
        plan.freedBytes += item.size;
        if (item.isDirectory)
        {
            plan.deleteDirs << romRoot + QLatin1Char('/') + item.key;
            deletedDirKeys.insert(item.key);
        }
        for (const QString& rel : item.files)
        {
            deletedRomKeys.insert(sysPrefix + rel);
            if (!item.isDirectory)
                plan.deleteFiles << romRoot + QLatin1Char('/') + sysPrefix + rel;
        }
        deleteMediaForStem(stemKey);
    }

    if (options.deleteOrphanMedia && !scope)
    {
        for (auto it = deviceMedia.constBegin(); it != deviceMedia.constEnd(); ++it)
        {
            // Excluded systems have no games in the plan, so all their media would look orphaned.
            if (!mediaStemsOnDevice.contains(it.key()) && !library.isExcluded(it.key().section(QLatin1Char('/'), 0, 0)))
                deleteMediaForStem(it.key());
        }
    }

    // Everything that will exist below the ROM folder afterwards.
    for (auto it = state.romFiles.constBegin(); it != state.romFiles.constEnd(); ++it)
    {
        if (!deletedRomKeys.contains(it.key()) && !isBelow(it.key(), deletedDirKeys))
            addWithParents(plan.finalRomPaths, it.key());
    }
    for (const PushOp& op : plan.pushes)
    {
        if (op.kind == PushOp::Rom)
            addWithParents(plan.finalRomPaths, op.remotePath.mid(romRoot.size() + 1));
    }
    for (const QString& key : plan.desiredDesktopKeys)
    {
        if (inScope(key)) // untouched games are covered by their existing files above
            addWithParents(plan.finalRomPaths, key);
    }
    return plan;
}
} // namespace SyncPlanner
