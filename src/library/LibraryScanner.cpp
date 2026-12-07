#include "library/LibraryScanner.hpp"

#include "esde/Collections.hpp"
#include "esde/EsdeSettings.hpp"
#include "esde/EsdeSystems.hpp"
#include "library/RomGrouping.hpp"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>

#include <algorithm>

namespace
{
struct MediaIndex
{
    // stem (relative path without extension) -> media file, per type
    QHash<QString, QHash<QString, MediaFile>> exact;
    QHash<QString, QHash<QString, MediaFile>> folded;
};

MediaIndex indexMedia(const QString& systemMediaDir)
{
    MediaIndex index;
    QDir dir(systemMediaDir);
    if (!dir.exists())
        return index;
    const QStringList types = dir.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString& type : types)
    {
        const QString typeDir = dir.filePath(type);
        QHash<QString, MediaFile>& exact = index.exact[type];
        QHash<QString, MediaFile>& folded = index.folded[type];
        QDirIterator it(typeDir, QDir::Files | QDir::Hidden, QDirIterator::Subdirectories);
        while (it.hasNext())
        {
            it.next();
            const QFileInfo fi = it.fileInfo();
            const QString rel = fi.absoluteFilePath().mid(typeDir.size() + 1);
            MediaFile m{type, rel, fi.size()};
            const QString s = RomGrouping::stem(rel);
            if (!exact.contains(s))
                exact.insert(s, m);
            folded.insert(s.toLower(), m);
        }
    }
    return index;
}

void collectAllFiles(const QString& absDir, const QString& relDir, QVector<GameFile>* out)
{
    QDirIterator it(absDir, QDir::Files | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (it.hasNext())
    {
        it.next();
        const QFileInfo fi = it.fileInfo();
        out->append({relDir + QLatin1Char('/') + fi.absoluteFilePath().mid(absDir.size() + 1), fi.size()});
    }
    std::sort(out->begin(), out->end(), [](const GameFile& a, const GameFile& b) { return a.relPath < b.relPath; });
}

struct SystemScan
{
    QString name;
    QString absDir;
    const Gamelist* gamelist = nullptr;
    QVector<RomGrouping::File> looseFiles;
    struct DirGame
    {
        QString relPath;
        QVector<GameFile> files;
    };
    QVector<DirGame> dirGames;
};

void walk(SystemScan& scan, const QString& absDir, const QString& relDir, bool insideHidden,
          const std::atomic<bool>* cancel)
{
    if (cancel && cancel->load())
        return;
    QDir dir(absDir);
    const QFileInfoList entries =
        dir.entryInfoList(QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDir::Name);
    for (const QFileInfo& fi : entries)
    {
        const QString name = fi.fileName();
        const QString rel = relDir.isEmpty() ? name : relDir + QLatin1Char('/') + name;
        const bool hidden = insideHidden || name.startsWith(QLatin1Char('.'));
        if (fi.isDir())
        {
            bool isGame = false;
            if (!hidden)
            {
                const GamelistEntry* e = scan.gamelist ? scan.gamelist->find(rel) : nullptr;
                isGame = (e && !e->isFolder) || RomGrouping::looksLikeDirectoryGame(name);
            }
            if (isGame)
            {
                SystemScan::DirGame g;
                g.relPath = rel;
                collectAllFiles(fi.absoluteFilePath(), rel, &g.files);
                if (!g.files.isEmpty())
                    scan.dirGames.append(g);
            }
            else
            {
                walk(scan, fi.absoluteFilePath(), rel, hidden, cancel);
            }
        }
        else
        {
            scan.looseFiles.append({rel, fi.size(), hidden});
        }
    }
}

void applyMetadata(Game& g, const GamelistEntry* e)
{
    const QString fileName = g.relPath.section(QLatin1Char('/'), -1);
    g.name = RomGrouping::stem(fileName);
    if (!e)
        return;
    g.hasMetadata = true;
    const QString name = e->value(QStringLiteral("name")).trimmed();
    if (!name.isEmpty())
        g.name = name;
    g.sortName = e->value(QStringLiteral("sortname"));
    g.hidden = e->value(QStringLiteral("hidden")) == QLatin1String("true");
    g.favorite = e->value(QStringLiteral("favorite")) == QLatin1String("true");
    g.genre = e->value(QStringLiteral("genre"));
    g.developer = e->value(QStringLiteral("developer"));
    g.publisher = e->value(QStringLiteral("publisher"));
    g.releaseDate = e->value(QStringLiteral("releasedate"));
    g.players = e->value(QStringLiteral("players"));
    g.description = e->value(QStringLiteral("desc"));
    bool ok = false;
    const double rating = e->value(QStringLiteral("rating")).toDouble(&ok);
    g.rating = ok ? rating : -1.0;
}

void attachMedia(Game& g, const MediaIndex& index)
{
    const QString s = RomGrouping::stem(g.relPath);
    const QString sLower = s.toLower();
    for (auto it = index.exact.constBegin(); it != index.exact.constEnd(); ++it)
    {
        auto m = it.value().constFind(s);
        if (m == it.value().constEnd())
        {
            const auto& folded = index.folded[it.key()];
            m = folded.constFind(sLower);
            if (m == folded.constEnd())
                continue;
        }
        g.media.append(m.value());
        g.mediaSize += m.value().size;
    }
    std::sort(g.media.begin(), g.media.end(), [](const MediaFile& a, const MediaFile& b) { return a.type < b.type; });
}
} // namespace

namespace LibraryScanner
{
QStringList defaultIgnoredExtensions()
{
    return {QStringLiteral("txt"), QStringLiteral("nfo"), QStringLiteral("xml"), QStringLiteral("jpg"),
            QStringLiteral("jpeg"), QStringLiteral("png"), QStringLiteral("gif"), QStringLiteral("bmp"),
            QStringLiteral("db"), QStringLiteral("ini"), QStringLiteral("cfg"), QStringLiteral("sav"),
            QStringLiteral("srm"), QStringLiteral("state"), QStringLiteral("bak"), QStringLiteral("log"),
            QStringLiteral("md"), QStringLiteral("pdf"), QStringLiteral("url"), QStringLiteral("lnk"),
            QStringLiteral("ds_store"), QStringLiteral("sfv"), QStringLiteral("md5"), QStringLiteral("sha1")};
}

QStringList defaultExcludedSystems()
{
    return {QStringLiteral("ags"),      QStringLiteral("android"),   QStringLiteral("androidapps"), QStringLiteral("androidgames"),
            QStringLiteral("desktop"),  QStringLiteral("emulators"), QStringLiteral("epic"),        QStringLiteral("kodi"),
            QStringLiteral("lutris"),   QStringLiteral("pcarcade"),  QStringLiteral("steam"),       QStringLiteral("type-x"),
            QStringLiteral("windows")};
}

QString defaultMediaDir(const QString& esdeDir)
{
    const auto settings = EsdeSettings::readFile(esdeDir + QStringLiteral("/settings/es_settings.xml"));
    const QString configured = EsdeSettings::resolvePath(settings.value(QStringLiteral("MediaDirectory")), esdeDir);
    if (!configured.isEmpty())
        return configured;
    return QDir::cleanPath(esdeDir + QStringLiteral("/downloaded_media"));
}

QString configuredRomDir(const QString& esdeDir)
{
    const auto settings = EsdeSettings::readFile(esdeDir + QStringLiteral("/settings/es_settings.xml"));
    return EsdeSettings::resolvePath(settings.value(QStringLiteral("ROMDirectory")), esdeDir);
}

std::shared_ptr<Library> scan(const LibraryScanOptions& options, const Progress& progress, const std::atomic<bool>* cancel)
{
    auto lib = std::make_shared<Library>();
    lib->romDir = QDir::cleanPath(QDir::fromNativeSeparators(options.romDir));
    lib->esdeDir = QDir::cleanPath(QDir::fromNativeSeparators(options.esdeDir));
    lib->mediaDir = options.mediaDir.isEmpty() ? defaultMediaDir(lib->esdeDir)
                                               : QDir::cleanPath(QDir::fromNativeSeparators(options.mediaDir));

    EsdeSystems::loadOverrides(lib->esdeDir + QStringLiteral("/custom_systems/es_systems.xml"));

    QSet<QString> ignored;
    for (const QString& e : options.ignoredExtensions)
        ignored.insert(e.trimmed().toLower().remove(QLatin1Char('.')));
    for (const QString& s : options.excludedSystems)
    {
        if (!s.trimmed().isEmpty())
            lib->excludedSystems.insert(s.trimmed().toLower());
    }

    QDir romRoot(lib->romDir);
    QStringList systemDirs = romRoot.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name | QDir::IgnoreCase);
    systemDirs.erase(std::remove_if(systemDirs.begin(), systemDirs.end(),
                                    [&lib](const QString& s) { return s.startsWith(QLatin1Char('.')) || lib->isExcluded(s); }),
                     systemDirs.end());

    for (int si = 0; si < systemDirs.size(); ++si)
    {
        if (cancel && cancel->load())
            return nullptr;
        const QString sysName = systemDirs[si];
        if (progress)
            progress(QStringLiteral("Scanning %1").arg(sysName), si, systemDirs.size());

        SystemInfo sys;
        sys.name = sysName;
        sys.fullName = EsdeSystems::fullName(sysName);
        const QString gamelistPath = lib->esdeDir + QStringLiteral("/gamelists/") + sysName + QStringLiteral("/gamelist.xml");
        sys.hasGamelist = QFileInfo::exists(gamelistPath) && Gamelist::load(gamelistPath, &sys.gamelist);

        SystemScan scanState;
        scanState.name = sysName;
        scanState.absDir = romRoot.filePath(sysName);
        scanState.gamelist = sys.hasGamelist ? &sys.gamelist : nullptr;
        walk(scanState, scanState.absDir, QString(), false, cancel);

        const QString absDir = scanState.absDir;
        // Only files ES-DE would show for this system are games (no save states and other emulator files).
        const QVector<RomGrouping::Group> groups = RomGrouping::group(
            scanState.looseFiles, ignored,
            [&absDir](const QString& rel) {
                QFile f(absDir + QLatin1Char('/') + rel);
                if (f.size() > 1024 * 1024 || !f.open(QIODevice::ReadOnly))
                    return QByteArray();
                return f.readAll();
            },
            EsdeSystems::extensions(sysName));

        QHash<QString, qint64> sizes;
        for (const auto& f : scanState.looseFiles)
            sizes.insert(f.relPath, f.size);

        const MediaIndex media = indexMedia(lib->mediaDir + QLatin1Char('/') + sysName);

        auto addGame = [&](Game&& g) {
            applyMetadata(g, scanState.gamelist ? scanState.gamelist->find(g.relPath) : nullptr);
            attachMedia(g, media);
            g.key = sysName + QLatin1Char('/') + g.relPath;
            for (const GameFile& f : g.files)
                g.totalSize += f.size;
            sys.gameCount++;
            sys.totalSize += g.totalSize;
            lib->gameIndex.insert(g.key, lib->games.size());
            lib->games.append(std::move(g));
        };

        for (const RomGrouping::Group& grp : groups)
        {
            Game g;
            g.system = sysName;
            g.relPath = grp.relPath;
            for (const QString& m : grp.members)
                g.files.append({m, sizes.value(m)});
            addGame(std::move(g));
        }
        for (SystemScan::DirGame& dg : scanState.dirGames)
        {
            Game g;
            g.system = sysName;
            g.relPath = dg.relPath;
            g.isDirectory = true;
            g.files = std::move(dg.files);
            addGame(std::move(g));
        }

        if (sys.gameCount > 0)
        {
            lib->systemIndex.insert(sysName, lib->systems.size());
            lib->systems.append(std::move(sys));
        }
    }

    // Custom collections
    if (progress)
        progress(QStringLiteral("Reading collections"), systemDirs.size(), systemDirs.size());
    setCollections(lib.get(), Collections::loadFolder(lib->esdeDir + QStringLiteral("/collections"), lib->romDir));
    return lib;
}

bool replaceMedia(Library* library, const QString& gameKey, int mediaIndex, const QString& relPath, qint64 size)
{
    const auto it = library->gameIndex.constFind(gameKey);
    if (it == library->gameIndex.constEnd())
        return false;
    Game& g = library->games[it.value()];
    if (mediaIndex < 0 || mediaIndex >= g.media.size())
        return false;
    MediaFile& m = g.media[mediaIndex];
    g.mediaSize += size - m.size;
    m.relPath = relPath;
    m.size = size;
    return true;
}

void setCollections(Library* library, const QMap<QString, QStringList>& collections)
{
    library->collections = collections;
    for (Game& g : library->games)
        g.collections.clear();
    for (auto it = collections.constBegin(); it != collections.constEnd(); ++it)
    {
        for (const QString& key : it.value())
        {
            const auto gi = library->gameIndex.constFind(key);
            if (gi != library->gameIndex.constEnd())
                library->games[gi.value()].collections << it.key();
        }
    }
}
} // namespace LibraryScanner
