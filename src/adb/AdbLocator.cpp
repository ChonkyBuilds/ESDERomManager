#include "adb/AdbLocator.hpp"

#include "adb/AdbClient.hpp"
#include "util/ZipArchive.hpp"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>

namespace
{
QString adbName()
{
#ifdef Q_OS_WIN
    return QStringLiteral("adb.exe");
#else
    return QStringLiteral("adb");
#endif
}

bool isExecutableFile(const QString& path)
{
    const QFileInfo fi(path);
    return fi.exists() && fi.isFile() && fi.isExecutable();
}
} // namespace

namespace AdbLocator
{
QString downloadedPlatformToolsDir()
{
    return QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/platform-tools");
}

QStringList candidatePaths()
{
    QStringList paths;
    const QString onPath = QStandardPaths::findExecutable(QStringLiteral("adb"));
    if (!onPath.isEmpty())
        paths << onPath;

    const QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const char* var : {"ANDROID_HOME", "ANDROID_SDK_ROOT"})
    {
        const QString root = env.value(QString::fromLatin1(var));
        if (!root.isEmpty())
            paths << QDir(root).filePath(QStringLiteral("platform-tools/") + adbName());
    }
    const QString home = QDir::homePath();
#ifdef Q_OS_WIN
    const QString localAppData = env.value(QStringLiteral("LOCALAPPDATA"));
    if (!localAppData.isEmpty())
        paths << QDir(localAppData).filePath(QStringLiteral("Android/Sdk/platform-tools/adb.exe"));
    paths << QStringLiteral("C:/platform-tools/adb.exe");
#elif defined(Q_OS_MACOS)
    paths << home + QStringLiteral("/Library/Android/sdk/platform-tools/adb");
    paths << QStringLiteral("/opt/homebrew/bin/adb") << QStringLiteral("/usr/local/bin/adb");
#else
    paths << home + QStringLiteral("/Android/Sdk/platform-tools/adb");
    paths << QStringLiteral("/usr/bin/adb") << QStringLiteral("/usr/local/bin/adb");
#endif
    paths << downloadedPlatformToolsDir() + QLatin1Char('/') + adbName();
    paths.removeDuplicates();
    return paths;
}

QString findAdb(const QString& configured)
{
    if (!configured.isEmpty() && isExecutableFile(configured))
        return QDir::toNativeSeparators(configured);
    for (const QString& p : candidatePaths())
    {
        if (isExecutableFile(p))
            return QDir::toNativeSeparators(p);
    }
    return {};
}

QUrl platformToolsUrl()
{
#ifdef Q_OS_WIN
    return QUrl(QStringLiteral("https://dl.google.com/android/repository/platform-tools-latest-windows.zip"));
#elif defined(Q_OS_MACOS)
    return QUrl(QStringLiteral("https://dl.google.com/android/repository/platform-tools-latest-darwin.zip"));
#else
    return QUrl(QStringLiteral("https://dl.google.com/android/repository/platform-tools-latest-linux.zip"));
#endif
}

bool installPlatformToolsZip(const QString& zipPath, QString* error)
{
    const QString target = downloadedPlatformToolsDir();
    const QString parent = QFileInfo(target).absolutePath();
    QDir(target).removeRecursively();
    // The archive contains a top-level "platform-tools/" folder.
    if (!ZipArchive::extract(zipPath, parent, {}, nullptr, error))
        return false;
    const QString adb = target + QLatin1Char('/') + adbName();
    if (!QFileInfo::exists(adb))
    {
        if (error)
            *error = QStringLiteral("adb was not found in the downloaded archive");
        return false;
    }
#ifndef Q_OS_WIN
    QFile::setPermissions(adb, QFile::permissions(adb) | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther);
#endif
    return true;
}

bool ensureServer(const QString& adbPath, QString* error)
{
    if (AdbClient::isServerRunning())
        return true;
    if (adbPath.isEmpty())
    {
        if (error)
            *error = QStringLiteral("adb was not found. Install Android platform-tools or set the adb path in Settings.");
        return false;
    }
    QProcess proc;
    proc.setProgram(adbPath);
    proc.setArguments({QStringLiteral("start-server")});
    // The forked server would inherit our pipes and keep them open forever.
    proc.setStandardOutputFile(QProcess::nullDevice());
    proc.setStandardErrorFile(QProcess::nullDevice());
    proc.start();
    if (!proc.waitForStarted(5000))
    {
        if (error)
            *error = QStringLiteral("Cannot run %1: %2").arg(adbPath, proc.errorString());
        return false;
    }
    proc.waitForFinished(20000);
    if (AdbClient::isServerRunning())
        return true;
    if (error)
        *error = QStringLiteral("The adb server did not start (%1 start-server).").arg(adbPath);
    return false;
}
} // namespace AdbLocator
