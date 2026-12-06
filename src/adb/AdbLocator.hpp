#pragma once

#include <QString>
#include <QStringList>
#include <QUrl>

// Finds/starts the adb executable. The app talks to the adb *server* over
// TCP, but the binary is needed to start that server and to install APKs.
namespace AdbLocator
{
// Returns the adb executable to use: `configured` if valid, else the first hit
// from PATH, ANDROID_HOME, the default SDK locations and the platform-tools
// folder downloaded by this app. Empty when none is found.
QString findAdb(const QString& configured = {});
QStringList candidatePaths();

// Folder where the app keeps its own downloaded platform-tools.
QString downloadedPlatformToolsDir();
// Official Google download for the current OS.
QUrl platformToolsUrl();
// Extracts a platform-tools zip into downloadedPlatformToolsDir().
bool installPlatformToolsZip(const QString& zipPath, QString* error);

// Runs `adb start-server` (blocking, up to ~20 s) unless a server is running.
bool ensureServer(const QString& adbPath, QString* error);
} // namespace AdbLocator
