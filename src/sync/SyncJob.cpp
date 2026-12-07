#include "sync/SyncJob.hpp"

#include "adb/AdbClient.hpp"
#include "adb/AdbParsers.hpp"
#include "esde/Collections.hpp"
#include "sync/MetadataBuilder.hpp"
#include "util/Format.hpp"
#include "util/ShellQuote.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>
#include <QMap>

namespace
{
const QString kEsdePackage = QStringLiteral("org.es_de.frontend");
}

SyncJob::SyncJob(QString serial, std::shared_ptr<const Library> library, DeviceProfile profile, SyncPlan plan,
                 SyncOptions options, QMap<QString, QStringList> collections, QObject* parent)
    : DeviceJob(std::move(serial), parent)
    , m_library(std::move(library))
    , m_profile(std::move(profile))
    , m_plan(std::move(plan))
    , m_options(std::move(options))
    , m_collections(std::move(collections))
{
}

bool SyncJob::run(QString* summary)
{
    const bool ok = runSteps(summary);
    // Also after a cancel: whatever was already changed should show up in ES-DE.
    if (m_options.restartEsde && m_deviceChanged)
        restartEsde();
    return ok;
}

bool SyncJob::runSteps(QString* summary)
{
    setTotals(m_plan.pushBytes(), m_plan.pushes.size());

    // 1. Deletions first, to free space.
    bool ok = true;
    if (!m_plan.deleteDirs.isEmpty() || !m_plan.deleteFiles.isEmpty())
    {
        setCurrent(QStringLiteral("Deleting files..."));
        info(QStringLiteral("Deleting %1 (%2)").arg(Format::count(m_plan.deleteGames.size(), QStringLiteral("game"))).arg(Format::size(m_plan.freedBytes)));
        m_deviceChanged = true;
        ok &= runShellBatches(QStringLiteral("rm -rf --"), m_plan.deleteDirs, QStringLiteral("folders"));
        ok &= runShellBatches(QStringLiteral("rm -f --"), m_plan.deleteFiles, QStringLiteral("files"));
        if (m_options.cleanEmptyFolders)
            cleanEmptyFolders();
    }
    if (isCancelled())
    {
        *summary = QStringLiteral("Cancelled");
        return false;
    }

    // 2. Copy ROMs and media.
    int failures = 0;
    if (!m_plan.pushes.isEmpty())
    {
        info(QStringLiteral("Copying %1 (%2)").arg(Format::count(m_plan.pushes.size(), QStringLiteral("file"))).arg(Format::size(m_plan.pushBytes())));
        pushFiles(&failures);
    }
    if (isCancelled())
    {
        *summary = QStringLiteral("Cancelled");
        return false;
    }

    // 3. Metadata.
    if (m_options.syncGamelists)
    {
        setCurrent(QStringLiteral("Writing gamelists..."));
        syncGamelists();
    }
    if (m_options.syncCollections && !m_collections.isEmpty())
    {
        setCurrent(QStringLiteral("Writing collections..."));
        ok &= syncCollections();
    }
    setCurrent(QString());

    QStringList parts;
    if (!m_plan.copyGames.isEmpty())
        parts << QStringLiteral("%1 copied").arg(m_plan.copyGames.size());
    if (!m_plan.updateGames.isEmpty())
        parts << QStringLiteral("%1 updated").arg(m_plan.updateGames.size());
    if (!m_plan.deleteGames.isEmpty())
        parts << QStringLiteral("%1 deleted").arg(m_plan.deleteGames.size());
    if (parts.isEmpty())
        parts << QStringLiteral("metadata refreshed");
    if (failures > 0)
        parts << QStringLiteral("%1 failed").arg(Format::count(failures, QStringLiteral("file")));
    *summary = QStringLiteral("Sync finished: ") + parts.join(QStringLiteral(", "));
    return ok && failures == 0;
}

bool SyncJob::runShellBatches(const QString& prefix, const QStringList& paths, const QString& what)
{
    if (paths.isEmpty())
        return true;
    bool ok = true;
    const QStringList commands = Shell::batchCommands(prefix, paths);
    for (const QString& cmd : commands)
    {
        const ShellResult r = AdbClient::shell(m_serial, cmd, 300000);
        if (!r.ok)
        {
            error(QStringLiteral("Deleting %1 failed: %2").arg(what, r.error));
            ok = false;
        }
        else if (r.exitCode != 0)
        {
            warn(QStringLiteral("Some %1 could not be deleted: %2").arg(what, r.err().trimmed()));
        }
    }
    return ok;
}

void SyncJob::cleanEmptyFolders()
{
    QStringList cmds;
    for (const QString& sys : m_plan.systemsWithDeletions)
    {
        cmds << QStringLiteral("find %1 -mindepth 1 -depth -type d -empty -delete 2>/dev/null")
                    .arg(Shell::quote(m_profile.romDir + QLatin1Char('/') + sys));
        cmds << QStringLiteral("find %1 -mindepth 2 -depth -type d -empty -delete 2>/dev/null")
                    .arg(Shell::quote(m_profile.effectiveMediaDir() + QLatin1Char('/') + sys));
    }
    if (!cmds.isEmpty())
        AdbClient::shell(m_serial, cmds.join(QStringLiteral("; ")), 120000);
}

bool SyncJob::pushFiles(int* failures)
{
    AdbSync sync(m_serial);
    QString err;
    if (!sync.open(&err))
    {
        error(QStringLiteral("Cannot open a file transfer session: %1").arg(err));
        *failures = m_plan.pushes.size();
        return false;
    }

    for (const PushOp& op : m_plan.pushes)
    {
        if (isCancelled())
            return false;
        const QString shortName = op.remotePath.mid(op.kind == PushOp::Rom ? m_profile.romDir.size() + 1
                                                                            : m_profile.effectiveMediaDir().size() + 1);
        setCurrent(shortName);
        if (!sync.isOpen() && !sync.open(&err))
        {
            error(QStringLiteral("Lost connection to the device: %1").arg(err));
            ++*failures;
            continue;
        }
        if (!QFileInfo::exists(op.localPath))
        {
            error(QStringLiteral("Missing local file: %1").arg(op.localPath));
            ++*failures;
            addBytes(op.size);
            itemDone();
            continue;
        }
        qint64 sent = 0;
        const bool ok = sync.push(op.localPath, op.remotePath, [this, &sent](qint64 delta) {
            sent += delta;
            addBytes(delta);
            return !isCancelled();
        }, &err);
        if (!ok)
        {
            if (sync.wasCancelled() || isCancelled())
            {
                // Remove the partial file.
                AdbClient::shell(m_serial, QStringLiteral("rm -f -- %1").arg(Shell::quote(op.remotePath)), 15000);
                return false;
            }
            error(QStringLiteral("Failed to copy %1: %2").arg(shortName, err));
            ++*failures;
            addBytes(op.size - sent);
        }
        else
        {
            m_deviceChanged = true;
        }
        itemDone();
    }
    return true;
}

void SyncJob::syncGamelists()
{
    // Systems that exist on the device after the sync, plus those that lost games.
    QSet<QString> systems = m_plan.systemsWithDeletions;
    for (const QString& path : m_plan.finalRomPaths)
    {
        if (!path.contains(QLatin1Char('/')))
            systems.insert(path);
    }
    if (m_plan.scoped)
        systems.intersect(m_plan.scopedSystems);
    // Excluded systems (Android apps imported by ES-DE, say) keep the gamelist the device made for them.
    systems.removeIf([this](const QString& sys) { return m_library->isExcluded(sys); });

    QHash<QString, QSet<QString>> desired;
    for (const QString& key : m_plan.desiredDesktopKeys)
    {
        const int slash = key.indexOf(QLatin1Char('/'));
        desired[key.left(slash)].insert(key.mid(slash + 1));
    }
    QHash<QString, QSet<QString>> desktopAll;
    for (const Game& g : m_library->games)
        desktopAll[g.system].insert(g.relPath);

    AdbSync sync(m_serial);
    QString err;
    if (!sync.open(&err))
    {
        error(QStringLiteral("Cannot write gamelists: %1").arg(err));
        return;
    }

    int written = 0;
    QStringList sorted(systems.begin(), systems.end());
    sorted.sort();
    for (const QString& sys : sorted)
    {
        if (isCancelled())
            return;
        const QString remote = m_profile.esdeDir + QStringLiteral("/gamelists/") + sys + QStringLiteral("/gamelist.xml");
        QByteArray current;
        bool notFound = false;
        if (!sync.isOpen())
            sync.open(&err);
        const bool hadFile = sync.pullData(remote, &current, &err, &notFound);
        if (!hadFile && !notFound)
        {
            // Not "no such file": e.g. the folder does not exist; treat as absent.
            current.clear();
        }
        Gamelist deviceList;
        bool deviceParsed = false;
        if (hadFile)
        {
            QString parseError;
            deviceParsed = Gamelist::parse(current, &deviceList, &parseError);
            if (!deviceParsed)
                warn(QStringLiteral("Gamelist on the device for %1 is invalid (%2); rewriting it.").arg(sys, parseError));
        }

        const SystemInfo* info = m_library->system(sys);
        const Gamelist* desktopList = (info && info->hasGamelist) ? &info->gamelist : nullptr;
        const Gamelist built = MetadataBuilder::buildGamelist(
            desktopList, deviceParsed ? &deviceList : nullptr, desired.value(sys), desktopAll.value(sys),
            [this, &sys](const QString& rel) { return m_plan.finalRomPaths.contains(sys + QLatin1Char('/') + rel); },
            m_options.preservePlayStats);

        if (!hadFile && built.isEmpty())
            continue;
        const QByteArray data = built.serialize();
        if (hadFile && data == current)
            continue;
        if (!sync.pushData(data, remote, &err))
        {
            error(QStringLiteral("Failed to write gamelist for %1: %2").arg(sys, err));
            continue;
        }
        m_deviceChanged = true;
        ++written;
    }
    info(QStringLiteral("Gamelists updated: %1").arg(written));
}

bool SyncJob::syncCollections()
{
    AdbSync sync(m_serial);
    QString err;
    if (!sync.open(&err))
    {
        error(QStringLiteral("Cannot write collections: %1").arg(err));
        return false;
    }
    const QString dir = m_profile.esdeDir + QStringLiteral("/collections");
    auto onDevice = [this](const QString& key) { return m_plan.finalRomPaths.contains(key); };
    auto isDesktop = [](const QString&) { return false; }; // every entry is in the merged list already

    bool ok = true;
    QStringList nonEmpty;
    int written = 0;
    int writtenDesktop = 0;
    for (auto it = m_collections.constBegin(); it != m_collections.constEnd(); ++it)
    {
        if (isCancelled())
            return false;
        bool desktopWritten = false;
        const QStringList desktopKeys = MetadataBuilder::desktopCollection(
            it.value(), m_library->collections.value(it.key()),
            [this](const QString& key) { return m_library->isExcluded(key.section(QLatin1Char('/'), 0, 0)); });
        ok &= writeDesktopCollection(it.key(), desktopKeys, &desktopWritten);
        if (desktopWritten)
            ++writtenDesktop;

        const QString remote = dir + QLatin1Char('/') + Collections::fileNameFromName(it.key());
        QByteArray current;
        bool notFound = false;
        if (!sync.isOpen())
            sync.open(&err);
        const bool hadFile = sync.pullData(remote, &current, &err, &notFound);
        // The device copy lists only the games that are on it.
        const QStringList keys = MetadataBuilder::buildCollection(it.value(), {}, onDevice, isDesktop);
        if (!keys.isEmpty())
            nonEmpty << it.key();
        if (!hadFile && keys.isEmpty())
            continue;
        const QByteArray data = Collections::serialize(keys);
        if (hadFile && data == current)
            continue;
        if (!sync.pushData(data, remote, &err))
        {
            error(QStringLiteral("Failed to write collection %1: %2").arg(it.key(), err));
            ok = false;
            continue;
        }
        m_deviceChanged = true;
        ++written;
    }
    info(QStringLiteral("Collections updated: %1 on the device, %2 on the computer").arg(written).arg(writtenDesktop));

    if (m_options.enableCollections && !nonEmpty.isEmpty())
    {
        const QString settingsPath = m_profile.esdeDir + QStringLiteral("/settings/es_settings.xml");
        QByteArray settings;
        if (!sync.isOpen())
            sync.open(&err);
        if (sync.pullData(settingsPath, &settings, &err))
        {
            bool changed = false;
            const QByteArray updated = MetadataBuilder::enableCustomCollections(settings, nonEmpty, &changed);
            if (changed)
            {
                if (sync.pushData(updated, settingsPath, &err))
                {
                    m_deviceChanged = true;
                    info(QStringLiteral("Enabled the synced collections in ES-DE's settings."));
                }
                else
                    warn(QStringLiteral("Could not update es_settings.xml: %1").arg(err));
            }
        }
    }
    return ok;
}

void SyncJob::restartEsde()
{
    // ES-DE reads gamelists, collections and settings only at startup. A running copy would show the old library,
    // and a later metadata save or collection edit in it could overwrite parts of the sync. It isn't stopped before
    // the sync, because a force-stopped home app is relaunched by Android at once, mid-sync.
    if (!AdbClient::shell(m_serial, QStringLiteral("pidof %1").arg(kEsdePackage), 15000).success())
    {
        info(QStringLiteral("ES-DE isn't running on the device; it will load the changes when it starts."));
        return;
    }
    setCurrent(QStringLiteral("Restarting ES-DE..."));
    const QString home = AdbParsers::parseResolvedActivity(
        AdbClient::shell(m_serial, QStringLiteral("cmd package resolve-activity --brief -a android.intent.action.MAIN -c android.intent.category.HOME"), 15000)
            .out());
    const bool isHome = home.startsWith(kEsdePackage + QLatin1Char('/'));
    QString launch;
    if (isHome)
    {
        launch = QStringLiteral("am start -a android.intent.action.MAIN -c android.intent.category.HOME");
    }
    else
    {
        const QString activity = AdbParsers::parseResolvedActivity(
            AdbClient::shell(m_serial, QStringLiteral("cmd package resolve-activity --brief -a android.intent.action.MAIN -c android.intent.category.LAUNCHER %1").arg(kEsdePackage), 15000)
                .out());
        if (!activity.isEmpty())
            launch = QStringLiteral("am start -n %1").arg(Shell::quote(activity));
        else
            launch = QStringLiteral("monkey -p %1 -c android.intent.category.LAUNCHER 1").arg(kEsdePackage);
    }
    AdbClient::shell(m_serial, QStringLiteral("am force-stop %1").arg(kEsdePackage), 15000);
    const ShellResult started = AdbClient::shell(m_serial, launch, 15000);
    setCurrent(QString());
    if (started.success())
        info(QStringLiteral("Restarted ES-DE on the device, so it shows the changes."));
    else
        warn(QStringLiteral("ES-DE was closed on the device but could not be started again; start it yourself to see the changes."));
}

bool SyncJob::writeDesktopCollection(const QString& name, const QStringList& keys, bool* written)
{
    *written = false;
    if (m_library->esdeDir.isEmpty())
        return true;
    const QString dir = m_library->esdeDir + QStringLiteral("/collections");
    const QString path = dir + QLatin1Char('/') + Collections::fileNameFromName(name);
    QFile existing(path);
    const bool hadFile = existing.open(QIODevice::ReadOnly);
    // Compared as keys, so that a file with absolute paths is not rewritten just for its spelling.
    if (hadFile ? Collections::parse(existing.readAll(), m_library->romDir) == keys : keys.isEmpty())
        return true;
    existing.close();
    QSaveFile file(path);
    if (!QDir().mkpath(dir) || !file.open(QIODevice::WriteOnly) || file.write(Collections::serialize(keys)) < 0 || !file.commit())
    {
        error(QStringLiteral("Failed to write collection %1 on the computer: %2").arg(name, file.errorString()));
        return false;
    }
    *written = true;
    return true;
}
