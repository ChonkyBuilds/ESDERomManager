#include "sync/DeviceState.hpp"

#include "adb/AdbClient.hpp"
#include "adb/AdbParsers.hpp"
#include "library/RomGrouping.hpp"
#include "util/ShellQuote.hpp"

#include <QMap>

namespace
{
bool listSizes(const QString& serial, const QString& dir, QHash<QString, qint64>* out, QString* error)
{
    // `cd` first so that paths come back relative ("./snes/Game.zip").
    const QString cmd = QStringLiteral("cd %1 2>/dev/null || exit 3; find . -type f -exec stat -c '%s %n' {} + 2>/dev/null")
                            .arg(Shell::quote(dir));
    const ShellResult r = AdbClient::shell(serial, cmd, 300000);
    if (!r.ok)
    {
        if (error)
            *error = r.error;
        return false;
    }
    if (r.exitCode == 3)
    {
        out->clear(); // folder does not exist yet
        return true;
    }
    *out = AdbParsers::parseSizeListing(r.stdOut);
    return true;
}
} // namespace

namespace DeviceScanner
{
bool scan(const QString& serial, const DeviceProfile& profile, DeviceState* state, QString* error, const Progress& progress)
{
    DeviceState s;
    if (progress)
        progress(QStringLiteral("Listing ROMs on device..."));
    if (!listSizes(serial, profile.romDir, &s.romFiles, error))
        return false;
    if (progress)
        progress(QStringLiteral("Listing media on device..."));
    if (!listSizes(serial, profile.effectiveMediaDir(), &s.mediaFiles, error))
        return false;

    // Free space of the ROM folder (or its closest existing parent).
    const ShellResult df = AdbClient::shell(
        serial, QStringLiteral("d=%1; while [ ! -d \"$d\" ] && [ \"$d\" != / ]; do d=${d%/*}; [ -z \"$d\" ] && d=/; done; df -k \"$d\"")
                    .arg(Shell::quote(profile.romDir)),
        20000);
    if (df.ok)
        AdbParsers::parseDf(df.out(), &s.freeBytes, &s.totalBytes);

    s.valid = true;
    s.scannedAt = QDateTime::currentDateTime();
    *state = std::move(s);
    return true;
}
} // namespace DeviceScanner

namespace DeviceStatus
{
QString mediaKey(const Game& game, const MediaFile& media)
{
    return game.system + QLatin1Char('/') + media.type + QLatin1Char('/') + media.relPath;
}

const QStringList& imageExtensions()
{
    static const QStringList exts = {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
                                     QStringLiteral("webp"), QStringLiteral("gif"), QStringLiteral("bmp")};
    return exts;
}

bool isImageFile(const QString& path)
{
    const int dot = path.lastIndexOf(QLatin1Char('.'));
    return dot > path.lastIndexOf(QLatin1Char('/')) && imageExtensions().contains(path.mid(dot + 1).toLower());
}

QStringList imageVariants(const Game& game, const MediaFile& media, const DeviceState& state)
{
    QStringList keys;
    if (!isImageFile(media.relPath))
        return keys;
    // A few direct lookups rather than a scan of every device media file: this runs for each media file of each game.
    const QString exact = mediaKey(game, media);
    const QString base = game.system + QLatin1Char('/') + media.type + QLatin1Char('/') + RomGrouping::stem(media.relPath) + QLatin1Char('.');
    for (const QString& ext : imageExtensions())
    {
        for (const QString& e : {ext, ext.toUpper()})
        {
            const QString key = base + e;
            if (key != exact && state.mediaFiles.contains(key))
                keys << key;
        }
    }
    return keys;
}

QString deviceMediaKey(const Game& game, const MediaFile& media, const DeviceState& state)
{
    const QString exact = mediaKey(game, media);
    if (state.mediaFiles.contains(exact))
        return exact;
    const QStringList variants = imageVariants(game, media, state);
    return variants.isEmpty() ? QString() : variants.first();
}

GameDeviceStatus compute(const Game& game, const DeviceState& state, const QSet<QString>& mediaTypes)
{
    GameDeviceStatus st;
    if (!state.valid)
        return st;
    const QString prefix = game.system + QLatin1Char('/');
    int present = 0;
    bool anyFile = false;
    for (const GameFile& f : game.files)
    {
        const auto it = state.romFiles.constFind(prefix + f.relPath);
        if (it == state.romFiles.constEnd())
            continue;
        anyFile = true;
        if (it.value() == f.size)
            ++present;
    }
    st.filesPresent = present;
    if (present == game.files.size() && !game.files.isEmpty())
        st.presence = Presence::Present;
    else if (anyFile)
        st.presence = Presence::Partial;
    else
        st.presence = Presence::Absent;

    for (const MediaFile& m : game.media)
    {
        if (!mediaTypes.contains(m.type))
            continue;
        const auto it = state.mediaFiles.constFind(mediaKey(game, m));
        if (it == state.mediaFiles.constEnd() || it.value() != m.size)
            ++st.mediaMissing;
    }
    return st;
}

QVector<DeviceOnlyItem> findDeviceOnly(const Library& library, const DeviceState& state, const QSet<QString>& ignoredExtensions)
{
    QSet<QString> known;
    QSet<QString> knownDirs; // folder games: anything inside belongs to the game
    known.reserve(library.games.size() * 2);
    for (const Game& g : library.games)
    {
        for (const GameFile& f : g.files)
            known.insert(g.system + QLatin1Char('/') + f.relPath);
        if (g.isDirectory)
            knownDirs.insert(g.key);
    }
    auto insideKnownDir = [&knownDirs](const QString& key) {
        int slash = key.lastIndexOf(QLatin1Char('/'));
        while (slash > 0 && !knownDirs.isEmpty())
        {
            if (knownDirs.contains(key.left(slash)))
                return true;
            slash = key.lastIndexOf(QLatin1Char('/'), slash - 1);
        }
        return false;
    };

    QMap<QString, DeviceOnlyItem> items; // sorted by key
    for (auto it = state.romFiles.constBegin(); it != state.romFiles.constEnd(); ++it)
    {
        const QString& key = it.key();
        if (known.contains(key) || insideKnownDir(key))
            continue;
        const int slash = key.indexOf(QLatin1Char('/'));
        if (slash <= 0)
            continue; // file at the ROM root (systems.txt, ...)
        const QString system = key.left(slash);
        const QString rel = key.mid(slash + 1);
        if (system.startsWith(QLatin1Char('.')))
            continue;
        if (ignoredExtensions.contains(RomGrouping::extension(rel)))
            continue;

        QString itemRel = rel;
        bool isDir = false;
        const int sub = rel.indexOf(QLatin1Char('/'));
        if (sub > 0)
        {
            const QString first = rel.left(sub);
            if (RomGrouping::looksLikeDirectoryGame(first) || first.startsWith(QLatin1Char('.')))
            {
                itemRel = first;
                isDir = true;
            }
        }
        const QString itemKey = system + QLatin1Char('/') + itemRel;
        DeviceOnlyItem& item = items[itemKey];
        if (item.key.isEmpty())
        {
            item.key = itemKey;
            item.system = system;
            item.relPath = itemRel;
            item.isDirectory = isDir;
        }
        item.files << rel;
        item.size += it.value();
    }
    return QVector<DeviceOnlyItem>(items.begin(), items.end());
}

QHash<QString, QStringList> mediaByStem(const DeviceState& state)
{
    QHash<QString, QStringList> result;
    for (auto it = state.mediaFiles.constBegin(); it != state.mediaFiles.constEnd(); ++it)
    {
        const QString& key = it.key(); // system/type/rel
        const int a = key.indexOf(QLatin1Char('/'));
        const int b = a < 0 ? -1 : key.indexOf(QLatin1Char('/'), a + 1);
        if (a <= 0 || b <= a)
            continue;
        const QString system = key.left(a);
        const QString rel = key.mid(b + 1);
        result[system + QLatin1Char('/') + RomGrouping::stem(rel)].append(key);
    }
    return result;
}
} // namespace DeviceStatus
