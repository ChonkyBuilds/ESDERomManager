#include "sync/MetadataBuilder.hpp"

#include "esde/EsdeSettings.hpp"

namespace MetadataBuilder
{
Gamelist buildGamelist(const Gamelist* desktop, const Gamelist* device, const QSet<QString>& desiredPaths,
                       const QSet<QString>& desktopAllPaths, const std::function<bool(const QString&)>& existsOnDevice,
                       bool preservePlayStats)
{
    static const QStringList kStatTags = {QStringLiteral("playcount"), QStringLiteral("lastplayed")};
    static const QString kAltEmulator = QStringLiteral("altemulator");

    Gamelist out;
    if (device)
        out.extraRoots() = device->extraRoots();

    QSet<QString> added;
    QList<GamelistEntry> games;
    if (desktop)
    {
        for (const GamelistEntry& e : desktop->entries())
        {
            if (e.isFolder || !desiredPaths.contains(e.path) || added.contains(e.path))
                continue;
            GamelistEntry entry = e;
            const GamelistEntry* dev = device ? device->find(e.path) : nullptr;
            if (dev && preservePlayStats)
            {
                for (const QString& tag : kStatTags)
                {
                    const QString v = dev->value(tag);
                    if (!v.isEmpty())
                        entry.node.setChildText(tag, v);
                }
            }
            // Emulator names differ between platforms: never copy the desktop's choice.
            entry.node.removeChild(kAltEmulator);
            if (dev && !dev->value(kAltEmulator).isEmpty())
                entry.node.setChildText(kAltEmulator, dev->value(kAltEmulator));
            added.insert(e.path);
            games.append(entry);
        }
    }
    if (device)
    {
        for (const GamelistEntry& e : device->entries())
        {
            if (e.isFolder || added.contains(e.path))
                continue;
            // Desktop games that are not desired are being removed.
            if (desktopAllPaths.contains(e.path) && !desiredPaths.contains(e.path))
                continue;
            if (!desktopAllPaths.contains(e.path) && !(existsOnDevice && existsOnDevice(e.path)))
                continue;
            added.insert(e.path);
            games.append(e);
        }
    }

    // Folder entries for folders that still contain games.
    auto folderUsed = [&](const QString& folder) {
        const QString prefix = folder + QLatin1Char('/');
        for (const GamelistEntry& g : games)
        {
            if (g.path.startsWith(prefix))
                return true;
        }
        return false;
    };
    QList<GamelistEntry> folders;
    QSet<QString> folderAdded;
    for (const Gamelist* src : {desktop, device})
    {
        if (!src)
            continue;
        for (const GamelistEntry& e : src->entries())
        {
            if (!e.isFolder || folderAdded.contains(e.path) || !folderUsed(e.path))
                continue;
            folderAdded.insert(e.path);
            folders.append(e);
        }
    }

    for (const GamelistEntry& e : games)
        out.append(e);
    for (const GamelistEntry& e : folders)
        out.append(e);
    return out;
}

QStringList buildCollection(const QStringList& desktopKeys, const QStringList& deviceKeys,
                            const std::function<bool(const QString&)>& keyOnDevice,
                            const std::function<bool(const QString&)>& isDesktopGame)
{
    QStringList out;
    QSet<QString> seen;
    for (const QString& k : desktopKeys)
    {
        if (!seen.contains(k) && keyOnDevice(k))
        {
            seen.insert(k);
            out << k;
        }
    }
    for (const QString& k : deviceKeys)
    {
        if (!seen.contains(k) && !isDesktopGame(k) && keyOnDevice(k))
        {
            seen.insert(k);
            out << k;
        }
    }
    return out;
}

QStringList desktopCollection(const QStringList& mergedKeys, const QStringList& desktopKeys,
                              const std::function<bool(const QString&)>& isExcludedKey)
{
    const QSet<QString> own(desktopKeys.begin(), desktopKeys.end());
    QStringList out;
    for (const QString& k : mergedKeys)
    {
        if (own.contains(k) || !isExcludedKey(k))
            out << k;
    }
    return out;
}

QByteArray enableCustomCollections(const QByteArray& esSettings, const QStringList& names, bool* changed)
{
    const auto values = EsdeSettings::parse(esSettings);
    QStringList enabled = values.value(QStringLiteral("CollectionSystemsCustom")).split(QLatin1Char(','), Qt::SkipEmptyParts);
    bool modified = false;
    for (const QString& n : names)
    {
        if (!enabled.contains(n))
        {
            enabled << n;
            modified = true;
        }
    }
    if (changed)
        *changed = modified;
    if (!modified)
        return esSettings;
    return EsdeSettings::setValue(esSettings, QStringLiteral("string"), QStringLiteral("CollectionSystemsCustom"),
                                  enabled.join(QLatin1Char(',')));
}
} // namespace MetadataBuilder
