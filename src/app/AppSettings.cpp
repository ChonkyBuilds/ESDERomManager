#include "app/AppSettings.hpp"

#include "esde/EsdeSystems.hpp"
#include "library/LibraryScanner.hpp"

#include <QDir>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>

namespace
{
QSettings& settings()
{
    static QSettings s(QSettings::IniFormat, QSettings::UserScope, QStringLiteral("ESDERomManager"), QStringLiteral("ESDERomManager"));
    return s;
}

QString deviceGroup(const QString& id)
{
    QString safe = id;
    safe.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9_.-]")), QStringLiteral("_"));
    return QStringLiteral("devices/") + safe;
}
} // namespace

namespace AppSettings
{
QString romDir()
{
    return settings().value(QStringLiteral("library/romDir")).toString();
}
void setRomDir(const QString& dir)
{
    settings().setValue(QStringLiteral("library/romDir"), dir);
}
QString esdeDir()
{
    return settings().value(QStringLiteral("library/esdeDir")).toString();
}
void setEsdeDir(const QString& dir)
{
    settings().setValue(QStringLiteral("library/esdeDir"), dir);
}
QString mediaDirOverride()
{
    return settings().value(QStringLiteral("library/mediaDir")).toString();
}
void setMediaDirOverride(const QString& dir)
{
    settings().setValue(QStringLiteral("library/mediaDir"), dir);
}
QStringList ignoredExtensions()
{
    const QVariant v = settings().value(QStringLiteral("library/ignoredExtensions"));
    return v.isValid() ? v.toStringList() : LibraryScanner::defaultIgnoredExtensions();
}
void setIgnoredExtensions(const QStringList& exts)
{
    settings().setValue(QStringLiteral("library/ignoredExtensions"), exts);
}
QStringList excludedSystems()
{
    const QVariant v = settings().value(QStringLiteral("library/excludedSystems"));
    return v.isValid() ? v.toStringList() : LibraryScanner::defaultExcludedSystems();
}
void setExcludedSystems(const QStringList& systems)
{
    settings().setValue(QStringLiteral("library/excludedSystems"), systems);
}

QString adbPath()
{
    return settings().value(QStringLiteral("adb/path")).toString();
}
void setAdbPath(const QString& path)
{
    settings().setValue(QStringLiteral("adb/path"), path);
}

SyncOptions syncOptions()
{
    QSettings& s = settings();
    SyncOptions o;
    QStringList defaultTypes = EsdeSystems::mediaTypes();
    defaultTypes.removeAll(QStringLiteral("videos"));
    defaultTypes.removeAll(QStringLiteral("manuals"));
    const QStringList types = s.value(QStringLiteral("sync/mediaTypes"), defaultTypes).toStringList();
    o.mediaTypes = QSet<QString>(types.begin(), types.end());
    o.syncGamelists = s.value(QStringLiteral("sync/gamelists"), true).toBool();
    o.syncCollections = s.value(QStringLiteral("sync/collections"), true).toBool();
    o.enableCollections = s.value(QStringLiteral("sync/enableCollections"), true).toBool();
    o.preservePlayStats = s.value(QStringLiteral("sync/preservePlayStats"), true).toBool();
    o.restartEsde = s.value(QStringLiteral("sync/restartEsde"), true).toBool();
    o.cleanEmptyFolders = s.value(QStringLiteral("sync/cleanEmptyFolders"), true).toBool();
    o.deleteOrphanMedia = s.value(QStringLiteral("sync/deleteOrphanMedia"), false).toBool();
    return o;
}

void setSyncOptions(const SyncOptions& o)
{
    QSettings& s = settings();
    QStringList types(o.mediaTypes.begin(), o.mediaTypes.end());
    types.sort();
    s.setValue(QStringLiteral("sync/mediaTypes"), types);
    s.setValue(QStringLiteral("sync/gamelists"), o.syncGamelists);
    s.setValue(QStringLiteral("sync/collections"), o.syncCollections);
    s.setValue(QStringLiteral("sync/enableCollections"), o.enableCollections);
    s.setValue(QStringLiteral("sync/preservePlayStats"), o.preservePlayStats);
    s.setValue(QStringLiteral("sync/restartEsde"), o.restartEsde);
    s.remove(QStringLiteral("sync/forceStopEsde")); // replaced by restartEsde
    s.setValue(QStringLiteral("sync/cleanEmptyFolders"), o.cleanEmptyFolders);
    s.setValue(QStringLiteral("sync/deleteOrphanMedia"), o.deleteOrphanMedia);
}

DeviceProfile deviceProfile(const QString& deviceId)
{
    QSettings& s = settings();
    s.beginGroup(deviceGroup(deviceId));
    DeviceProfile p;
    p.id = deviceId;
    p.name = s.value(QStringLiteral("name")).toString();
    p.romDir = s.value(QStringLiteral("romDir")).toString();
    p.esdeDir = s.value(QStringLiteral("esdeDir")).toString();
    p.mediaDir = s.value(QStringLiteral("mediaDir")).toString();
    s.endGroup();
    return p;
}

void setDeviceProfile(const DeviceProfile& p)
{
    QSettings& s = settings();
    s.beginGroup(deviceGroup(p.id));
    s.setValue(QStringLiteral("name"), p.name);
    s.setValue(QStringLiteral("romDir"), p.romDir);
    s.setValue(QStringLiteral("esdeDir"), p.esdeDir);
    s.setValue(QStringLiteral("mediaDir"), p.mediaDir);
    s.endGroup();
}

QStringList recentConnections()
{
    return settings().value(QStringLiteral("adb/recentConnections")).toStringList();
}

void addRecentConnection(const QString& hostPort)
{
    QStringList list = recentConnections();
    list.removeAll(hostPort);
    list.prepend(hostPort);
    while (list.size() > 10)
        list.removeLast();
    settings().setValue(QStringLiteral("adb/recentConnections"), list);
}

QByteArray windowState(const QString& key)
{
    return settings().value(QStringLiteral("ui/") + key).toByteArray();
}

void setWindowState(const QString& key, const QByteArray& state)
{
    settings().setValue(QStringLiteral("ui/") + key, state);
}

QString lastLocalDir()
{
    return settings().value(QStringLiteral("ui/lastLocalDir"), QDir::homePath()).toString();
}

void setLastLocalDir(const QString& dir)
{
    settings().setValue(QStringLiteral("ui/lastLocalDir"), dir);
}
} // namespace AppSettings
