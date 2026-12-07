#include "sync/TransferJob.hpp"

#include "adb/AdbClient.hpp"
#include "adb/AdbParsers.hpp"
#include "util/Format.hpp"
#include "util/ShellQuote.hpp"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QRandomGenerator>
#include <QThread>
#include <QtConcurrent>

namespace
{
struct Item
{
    QString from;
    QString to;
    qint64 size = 0;
};

QString joinRemote(const QString& dir, const QString& name)
{
    return dir.endsWith(QLatin1Char('/')) ? dir + name : dir + QLatin1Char('/') + name;
}

bool isUnderRemote(const QString& path, const QString& dir)
{
    return path == dir || path.startsWith(dir.endsWith(QLatin1Char('/')) ? dir : dir + QLatin1Char('/'));
}

qint64 duBytes(const QString& serial, const QStringList& paths)
{
    qint64 total = 0;
    for (const QString& cmd : Shell::batchCommands(QStringLiteral("du -sk --"), paths))
        total += AdbParsers::parseDuTotal(AdbClient::shell(serial, cmd + QStringLiteral(" 2>/dev/null"), 120000).out());
    return total;
}
} // namespace

QString TransferJob::checkOnDevice(const QStringList& sources, const QString& destDir)
{
    for (const QString& src : sources)
    {
        for (const char* system : {"/proc", "/sys", "/dev"})
        {
            if (isUnderRemote(src, QLatin1String(system)))
                return QStringLiteral("%1 is a system folder and can't be copied or moved.").arg(src);
        }
        if (src == QLatin1String("/"))
            return QStringLiteral("The root folder can't be copied or moved.");
        if (isUnderRemote(destDir, src))
            return QStringLiteral("%1 can't be put inside itself.").arg(src.section(QLatin1Char('/'), -1));
    }
    return {};
}

TransferJob::TransferJob(QString serial, Direction direction, QStringList sources, QString destination, QObject* parent)
    : DeviceJob(std::move(serial), parent)
    , m_direction(direction)
    , m_sources(std::move(sources))
    , m_destination(std::move(destination))
{
}

bool TransferJob::run(QString* summary)
{
    switch (m_direction)
    {
    case Upload:
        return upload(summary);
    case Download:
        return download(summary);
    case CopyOnDevice:
    case MoveOnDevice:
        break;
    }
    return onDevice(summary, m_direction == MoveOnDevice);
}

bool TransferJob::upload(QString* summary)
{
    QVector<Item> items;
    QStringList emptyDirs;
    qint64 total = 0;
    for (const QString& src : m_sources)
    {
        const QFileInfo fi(src);
        if (fi.isDir())
        {
            const QString base = joinRemote(m_destination, fi.fileName());
            const QString root = fi.absoluteFilePath();
            emptyDirs << base;
            QDirIterator it(root, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden, QDirIterator::Subdirectories);
            while (it.hasNext())
            {
                it.next();
                const QFileInfo f = it.fileInfo();
                const QString rel = f.absoluteFilePath().mid(root.size() + 1);
                if (f.isDir())
                    emptyDirs << joinRemote(base, rel);
                else
                {
                    items.append({f.absoluteFilePath(), joinRemote(base, rel), f.size()});
                    total += f.size();
                }
            }
        }
        else if (fi.isFile())
        {
            items.append({fi.absoluteFilePath(), joinRemote(m_destination, fi.fileName()), fi.size()});
            total += fi.size();
        }
    }
    setTotals(total, items.size());
    info(QStringLiteral("Uploading %1 (%2) to %3").arg(Format::count(items.size(), QStringLiteral("file"))).arg(Format::size(total)).arg(m_destination));

    // Folders (including empty ones) first; pushes create parents anyway.
    if (!emptyDirs.isEmpty())
    {
        for (const QString& cmd : Shell::batchCommands(QStringLiteral("mkdir -p --"), emptyDirs))
            AdbClient::shell(m_serial, cmd, 60000);
    }

    AdbSync sync(m_serial);
    QString err;
    int failures = 0;
    for (const Item& item : items)
    {
        if (isCancelled())
        {
            *summary = QStringLiteral("Cancelled");
            return false;
        }
        setCurrent(QFileInfo(item.from).fileName());
        qint64 sent = 0;
        if (!sync.push(item.from, item.to, [this, &sent](qint64 d) { sent += d; addBytes(d); return !isCancelled(); }, &err))
        {
            if (isCancelled())
            {
                AdbClient::shell(m_serial, QStringLiteral("rm -f -- %1").arg(Shell::quote(item.to)), 15000);
                *summary = QStringLiteral("Cancelled");
                return false;
            }
            error(QStringLiteral("%1: %2").arg(item.from, err));
            addBytes(item.size - sent);
            ++failures;
        }
        itemDone();
    }
    *summary = failures ? QStringLiteral("Uploaded %1 of %2 files").arg(items.size() - failures).arg(items.size())
                        : QStringLiteral("Uploaded %1 (%2)").arg(Format::count(items.size(), QStringLiteral("file"))).arg(Format::size(total));
    return failures == 0;
}

bool TransferJob::download(QString* summary)
{
    AdbSync sync(m_serial);
    QString err;
    QVector<Item> items;
    QStringList dirs;
    qint64 total = 0;
    QDir dest(m_destination);

    for (QString src : m_sources)
    {
        while (src.size() > 1 && src.endsWith(QLatin1Char('/')))
            src.chop(1);
        RemoteEntry st;
        if (!sync.stat(src, &st, &err))
        {
            error(QStringLiteral("%1: %2").arg(src, err));
            continue;
        }
        const QString name = src.section(QLatin1Char('/'), -1);
        if (st.isDir())
        {
            // Breadth-first listing.
            QStringList queue{src};
            const QString localBase = dest.filePath(name);
            dirs << localBase;
            while (!queue.isEmpty())
            {
                if (isCancelled())
                {
                    *summary = QStringLiteral("Cancelled");
                    return false;
                }
                const QString dir = queue.takeFirst();
                setCurrent(QStringLiteral("Listing %1").arg(dir));
                QVector<RemoteEntry> entries;
                if (!sync.list(dir, &entries, &err))
                {
                    error(QStringLiteral("%1: %2").arg(dir, err));
                    continue;
                }
                const QString relDir = dir.mid(src.size());
                for (const RemoteEntry& e : entries)
                {
                    const QString remote = joinRemote(dir, e.name);
                    const QString local = localBase + relDir + QLatin1Char('/') + e.name;
                    if (e.isDir())
                    {
                        queue << remote;
                        dirs << local;
                    }
                    else if (e.isFile())
                    {
                        items.append({remote, local, static_cast<qint64>(e.size)});
                        total += static_cast<qint64>(e.size);
                    }
                }
            }
        }
        else
        {
            items.append({src, dest.filePath(name), static_cast<qint64>(st.size)});
            total += static_cast<qint64>(st.size);
        }
    }

    for (const QString& d : dirs)
        QDir().mkpath(d);
    setTotals(total, items.size());
    info(QStringLiteral("Downloading %1 (%2) to %3").arg(Format::count(items.size(), QStringLiteral("file"))).arg(Format::size(total)).arg(QDir::toNativeSeparators(m_destination)));

    int failures = 0;
    for (const Item& item : items)
    {
        if (isCancelled())
        {
            *summary = QStringLiteral("Cancelled");
            return false;
        }
        setCurrent(item.from.section(QLatin1Char('/'), -1));
        QDir().mkpath(QFileInfo(item.to).absolutePath());
        qint64 got = 0;
        if (!sync.pull(item.from, item.to, [this, &got](qint64 d) { got += d; addBytes(d); return !isCancelled(); }, &err))
        {
            if (isCancelled())
            {
                *summary = QStringLiteral("Cancelled");
                return false;
            }
            error(QStringLiteral("%1: %2").arg(item.from, err));
            addBytes(item.size - got);
            ++failures;
        }
        itemDone();
    }
    *summary = failures ? QStringLiteral("Downloaded %1 of %2 files").arg(items.size() - failures).arg(items.size())
                        : QStringLiteral("Downloaded %1 (%2)").arg(Format::count(items.size(), QStringLiteral("file"))).arg(Format::size(total));
    return failures == 0;
}

bool TransferJob::onDevice(QString* summary, bool move)
{
    const QString verb = move ? QStringLiteral("Move") : QStringLiteral("Copy");
    const QString check = checkOnDevice(m_sources, m_destination);
    if (!check.isEmpty())
    {
        error(check);
        *summary = QStringLiteral("%1 failed").arg(verb);
        return false;
    }

    // Existing names are never overwritten or merged into.
    AdbSync sync(m_serial);
    QString err;
    QStringList sources, targets;
    for (const QString& src : m_sources)
    {
        const QString target = joinRemote(m_destination, src.section(QLatin1Char('/'), -1));
        RemoteEntry entry;
        bool notFound = false;
        if (sync.stat(target, &entry, &err, &notFound))
        {
            warn(QStringLiteral("%1 already exists in %2; skipped.").arg(target.section(QLatin1Char('/'), -1), m_destination));
            continue;
        }
        if (!notFound)
        {
            error(QStringLiteral("%1: %2").arg(target, err));
            continue;
        }
        sources << src;
        targets << target;
    }
    if (sources.isEmpty())
    {
        *summary = QStringLiteral("Nothing to %1").arg(verb.toLower());
        return false;
    }

    setCurrent(QStringLiteral("Measuring..."));
    const qint64 total = duBytes(m_serial, sources);
    setTotals(total, 0);
    info(QStringLiteral("%1 %2 (%3) to %4").arg(move ? QStringLiteral("Moving") : QStringLiteral("Copying"),
                                               Format::count(sources.size(), QStringLiteral("item")), Format::size(total), m_destination));

    // The copy runs in the background on the device and its pid goes to a file, so Cancel can stop it. Progress is
    // the size of the targets so far, which also shows that the copy is still going.
    const QString pidFile = QStringLiteral("/data/local/tmp/esderommanager-%1.pid").arg(QRandomGenerator::global()->generate(), 8, 16, QLatin1Char('0'));
    const QString tool = move ? QStringLiteral("mv") : QStringLiteral("cp -R");
    qint64 reported = 0;
    bool ok = true;
    bool cancelled = false;
    for (const QString& batch : Shell::batchCommands(QString(), sources))
    {
        // With a single source and a missing destination, cp and mv would create the destination as a renamed copy.
        const QString cmd = QStringLiteral("[ -d %3 ] || { echo 'The destination folder no longer exists.' >&2; exit 1; }; "
                                           "%1 --%2 %3 & echo $! > %4; wait $!; r=$?; rm -f %4; exit $r")
                                .arg(tool, batch, Shell::quote(m_destination), Shell::quote(pidFile));
        const QString serial = m_serial;
        // The idle timeout must outlast the copy: cp prints nothing until it is done.
        QFuture<ShellResult> future = QtConcurrent::run([serial, cmd]() { return AdbClient::shell(serial, cmd, 24 * 3600 * 1000); });
        int ticks = 0;
        while (!future.isFinished())
        {
            QThread::msleep(100);
            if (isCancelled() && !cancelled)
            {
                cancelled = true;
                setCurrent(QStringLiteral("Cancelling..."));
                AdbClient::shell(m_serial, QStringLiteral("kill $(cat %1) 2>/dev/null").arg(Shell::quote(pidFile)), 15000);
            }
            if (!cancelled && ++ticks % 10 == 0)
            {
                const qint64 done = qMin(duBytes(m_serial, targets), total);
                addBytes(done - reported);
                reported = done;
                setCurrent(m_destination);
            }
        }
        const ShellResult r = future.result();
        if (cancelled)
            break;
        if (!r.success())
        {
            error(r.ok ? r.err().trimmed() : QStringLiteral("Lost the connection to the device: %1. The %2 may be incomplete.").arg(r.error, verb.toLower()));
            ok = false;
        }
    }

    if (cancelled)
    {
        if (move)
        {
            // A move between storages copies each file before deleting its source, so nothing is lost; the items
            // can't be put back automatically, though.
            warn(QStringLiteral("Some items may have been moved already; the rest are still in their folder."));
        }
        else
        {
            for (const QString& cmd : Shell::batchCommands(QStringLiteral("rm -rf --"), targets))
                AdbClient::shell(m_serial, cmd, 300000);
            info(QStringLiteral("Removed the partly copied items."));
        }
        *summary = QStringLiteral("Cancelled");
        return false;
    }
    addBytes(total - reported);
    *summary = QStringLiteral("%1 %2 (%3)").arg(move ? QStringLiteral("Moved") : QStringLiteral("Copied"),
                                                Format::count(sources.size(), QStringLiteral("item")), Format::size(total));
    return ok;
}
