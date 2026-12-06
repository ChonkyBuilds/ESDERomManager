#pragma once

#include "sync/DeviceJob.hpp"

#include <QStringList>

// Installs .apk files and split-APK bundles (.apks, .xapk, .apkm) with
// `adb install` / `adb install-multiple`. XAPK OBB files are pushed to
// /sdcard/Android/obb.
class ApkInstallJob : public DeviceJob
{
    Q_OBJECT
public:
    ApkInstallJob(QString serial, QString adbPath, QStringList files, QObject* parent = nullptr);

    static bool isInstallable(const QString& path);
    static QStringList fileDialogFilters();

    // Picks the split APKs of a bundle to install for a device ABI list
    // (unit tested). Entry paths are archive-relative.
    static QStringList selectSplits(const QStringList& apkEntries, const QStringList& deviceAbis);

protected:
    bool run(QString* summary) override;

private:
    bool installApks(const QStringList& apks, const QString& label);
    bool installBundle(const QString& bundle);
    bool runAdb(const QStringList& args, QString* output);

    QString m_adbPath;
    QStringList m_files;
    QStringList m_abis;
};
