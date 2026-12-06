#include "sync/ApkInstaller.hpp"

#include "adb/AdbClient.hpp"
#include "util/ZipArchive.hpp"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>

#include <algorithm>

namespace
{
const QStringList kAllAbis = {QStringLiteral("arm64_v8a"), QStringLiteral("armeabi_v7a"), QStringLiteral("armeabi"),
                              QStringLiteral("x86_64"), QStringLiteral("x86"), QStringLiteral("mips"),
                              QStringLiteral("mips64")};

QString normalizeAbi(QString abi)
{
    return abi.trimmed().replace(QLatin1Char('-'), QLatin1Char('_')).toLower();
}
} // namespace

ApkInstallJob::ApkInstallJob(QString serial, QString adbPath, QStringList files, QObject* parent)
    : DeviceJob(std::move(serial), parent)
    , m_adbPath(std::move(adbPath))
    , m_files(std::move(files))
{
}

bool ApkInstallJob::isInstallable(const QString& path)
{
    const QString ext = QFileInfo(path).suffix().toLower();
    return ext == QLatin1String("apk") || ext == QLatin1String("apks") || ext == QLatin1String("xapk") ||
           ext == QLatin1String("apkm");
}

QStringList ApkInstallJob::fileDialogFilters()
{
    return {QStringLiteral("Android apps (*.apk *.apks *.xapk *.apkm)"), QStringLiteral("All files (*)")};
}

QStringList ApkInstallJob::selectSplits(const QStringList& apkEntries, const QStringList& deviceAbis)
{
    // bundletool .apks archives contain "standalones/" alternatives next to "splits/".
    bool hasSplitsDir = false;
    for (const QString& e : apkEntries)
        hasSplitsDir |= e.startsWith(QLatin1String("splits/"));

    QStringList normalizedDevice;
    for (const QString& a : deviceAbis)
        normalizedDevice << normalizeAbi(a);

    // Only keep ABI splits for the device's best supported ABI that is present.
    QString chosenAbi;
    for (const QString& abi : normalizedDevice)
    {
        for (const QString& e : apkEntries)
        {
            if (QFileInfo(e).completeBaseName().toLower().contains(abi))
            {
                chosenAbi = abi;
                break;
            }
        }
        if (!chosenAbi.isEmpty())
            break;
    }

    QStringList out;
    for (const QString& e : apkEntries)
    {
        if (hasSplitsDir && !e.startsWith(QLatin1String("splits/")))
            continue;
        const QString base = QFileInfo(e).completeBaseName().toLower();
        bool isAbiSplit = false;
        QString abiOfSplit;
        for (const QString& abi : kAllAbis)
        {
            // config.arm64_v8a / split_config.arm64_v8a / base-arm64_v8a
            static const QRegularExpression sep(QStringLiteral("[._-]"));
            const QStringList tokens = base.split(sep);
            const QString joined = tokens.join(QLatin1Char('_'));
            if (joined.endsWith(abi) || joined.contains(QStringLiteral("_") + abi + QStringLiteral("_")))
            {
                isAbiSplit = true;
                abiOfSplit = abi;
                break;
            }
        }
        if (isAbiSplit && !chosenAbi.isEmpty() && abiOfSplit != chosenAbi)
            continue;
        out << e;
    }
    // base.apk first (install-multiple does not require it, but it reads better in logs)
    std::stable_sort(out.begin(), out.end(), [](const QString& a, const QString& b) {
        const bool ab = QFileInfo(a).fileName().startsWith(QLatin1String("base"));
        const bool bb = QFileInfo(b).fileName().startsWith(QLatin1String("base"));
        return ab && !bb;
    });
    return out;
}

bool ApkInstallJob::run(QString* summary)
{
    if (m_adbPath.isEmpty())
    {
        error(QStringLiteral("adb executable not found; set it in Settings."));
        *summary = QStringLiteral("adb not found");
        return false;
    }
    m_abis = AdbClient::getprop(m_serial, QStringLiteral("ro.product.cpu.abilist")).split(QLatin1Char(','), Qt::SkipEmptyParts);
    setTotals(0, m_files.size());
    int ok = 0;
    for (const QString& file : m_files)
    {
        if (isCancelled())
            break;
        setCurrent(QFileInfo(file).fileName());
        const bool success = QFileInfo(file).suffix().toLower() == QLatin1String("apk")
                                 ? installApks({file}, QFileInfo(file).fileName())
                                 : installBundle(file);
        ok += success ? 1 : 0;
        itemDone();
    }
    *summary = QStringLiteral("Installed %1 of %2").arg(ok).arg(m_files.size());
    return ok == m_files.size();
}

bool ApkInstallJob::runAdb(const QStringList& args, QString* output)
{
    QProcess proc;
    proc.setProcessChannelMode(QProcess::MergedChannels);
    proc.start(m_adbPath, QStringList{QStringLiteral("-s"), m_serial} + args);
    if (!proc.waitForStarted(10000))
    {
        *output = proc.errorString();
        return false;
    }
    QString all;
    while (proc.state() != QProcess::NotRunning)
    {
        if (isCancelled())
        {
            proc.kill();
            proc.waitForFinished(3000);
            *output = QStringLiteral("Cancelled");
            return false;
        }
        proc.waitForReadyRead(250);
        const QString chunk = QString::fromUtf8(proc.readAll());
        if (!chunk.isEmpty())
        {
            all += chunk;
            for (const QString& line : chunk.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                info(line.trimmed());
        }
    }
    const QString rest = QString::fromUtf8(proc.readAll());
    if (!rest.isEmpty())
    {
        all += rest;
        info(rest.trimmed());
    }
    *output = all;
    return proc.exitStatus() == QProcess::NormalExit && proc.exitCode() == 0 && !all.contains(QLatin1String("Failure"));
}

bool ApkInstallJob::installApks(const QStringList& apks, const QString& label)
{
    info(QStringLiteral("Installing %1...").arg(label));
    QStringList args;
    args << (apks.size() == 1 ? QStringLiteral("install") : QStringLiteral("install-multiple"));
    args << QStringLiteral("-r") << QStringLiteral("-d");
    for (const QString& a : apks)
        args << QDir::toNativeSeparators(a);
    QString output;
    const bool ok = runAdb(args, &output);
    if (ok)
        info(QStringLiteral("%1 installed.").arg(label));
    else
        error(QStringLiteral("Installing %1 failed.").arg(label));
    return ok;
}

bool ApkInstallJob::installBundle(const QString& bundle)
{
    const QString label = QFileInfo(bundle).fileName();
    QVector<ZipEntry> entries;
    QString err;
    if (!ZipArchive::list(bundle, &entries, &err))
    {
        error(QStringLiteral("%1: %2 (encrypted .apkm files are not supported)").arg(label, err));
        return false;
    }
    QStringList apkEntries;
    QStringList obbEntries;
    for (const ZipEntry& e : entries)
    {
        if (e.isDir)
            continue;
        if (e.path.endsWith(QLatin1String(".apk"), Qt::CaseInsensitive))
            apkEntries << e.path;
        else if (e.path.startsWith(QLatin1String("Android/obb/"), Qt::CaseInsensitive))
            obbEntries << e.path;
    }
    const QStringList selected = selectSplits(apkEntries, m_abis);
    if (selected.isEmpty())
    {
        error(QStringLiteral("%1 contains no APK files.").arg(label));
        return false;
    }

    QTemporaryDir tmp;
    if (!tmp.isValid())
    {
        error(QStringLiteral("Cannot create a temporary folder."));
        return false;
    }
    info(QStringLiteral("Extracting %1 (%2 APKs)...").arg(label).arg(selected.size()));
    const QSet<QString> wanted(selected.begin(), selected.end());
    const QSet<QString> obbs(obbEntries.begin(), obbEntries.end());
    QStringList extracted;
    if (!ZipArchive::extract(bundle, tmp.path(), [&](const ZipEntry& e) { return wanted.contains(e.path) || obbs.contains(e.path); },
                             &extracted, &err))
    {
        error(QStringLiteral("%1: %2").arg(label, err));
        return false;
    }
    QStringList apks;
    for (const QString& s : selected)
        apks << tmp.filePath(s);
    if (!installApks(apks, label))
        return false;

    if (!obbEntries.isEmpty())
    {
        AdbSync sync(m_serial);
        for (const QString& obb : obbEntries)
        {
            const QString remote = QStringLiteral("/sdcard/") + obb;
            info(QStringLiteral("Copying %1").arg(obb));
            if (!sync.push(tmp.filePath(obb), remote, {}, &err))
                warn(QStringLiteral("Failed to copy %1: %2").arg(obb, err));
        }
    }
    return true;
}
