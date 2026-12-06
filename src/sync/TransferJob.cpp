#include "sync/TransferJob.hpp"

#include "adb/AdbClient.hpp"
#include "util/Format.hpp"
#include "util/ShellQuote.hpp"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>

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
} // namespace

TransferJob::TransferJob(QString serial, Direction direction, QStringList sources, QString destination, QObject* parent)
    : DeviceJob(std::move(serial), parent)
    , m_direction(direction)
    , m_sources(std::move(sources))
    , m_destination(std::move(destination))
{
}

bool TransferJob::run(QString* summary)
{
    return m_direction == Upload ? upload(summary) : download(summary);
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
