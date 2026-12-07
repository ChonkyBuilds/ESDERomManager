#pragma once

#include "sync/DeviceState.hpp"
#include "sync/SyncPlanner.hpp"

#include <QByteArray>
#include <QStringList>

// Typed access to persistent settings (QSettings, INI format).
namespace AppSettings
{
QString romDir();
void setRomDir(const QString& dir);
QString esdeDir();
void setEsdeDir(const QString& dir);
QString mediaDirOverride(); // empty: use ES-DE's setting / default
void setMediaDirOverride(const QString& dir);
QStringList ignoredExtensions();
void setIgnoredExtensions(const QStringList& exts);
QStringList excludedSystems();
void setExcludedSystems(const QStringList& systems);

QString adbPath(); // user override, may be empty
void setAdbPath(const QString& path);

SyncOptions syncOptions();
void setSyncOptions(const SyncOptions& options);

DeviceProfile deviceProfile(const QString& deviceId);
void setDeviceProfile(const DeviceProfile& profile);
QStringList recentConnections(); // ip:port used with "Connect"
void addRecentConnection(const QString& hostPort);

QByteArray windowState(const QString& key);
void setWindowState(const QString& key, const QByteArray& state);
QString lastLocalDir();
void setLastLocalDir(const QString& dir);
} // namespace AppSettings
