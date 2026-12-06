#include "util/ZipArchive.hpp"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QtCore/private/qzipreader_p.h>

namespace
{
bool isSafeRelativePath(const QString& path)
{
    if (path.isEmpty() || path.startsWith(QLatin1Char('/')) || path.startsWith(QLatin1Char('\\')) || path.contains(QLatin1Char(':')))
        return false;
    const QStringList parts = QString(path).replace(QLatin1Char('\\'), QLatin1Char('/')).split(QLatin1Char('/'));
    for (const QString& part : parts)
    {
        if (part == QLatin1String(".."))
            return false;
    }
    return true;
}
} // namespace

namespace ZipArchive
{
bool list(const QString& zipPath, QVector<ZipEntry>* entries, QString* error)
{
    QZipReader reader(zipPath);
    if (!reader.isReadable())
    {
        if (error)
            *error = QStringLiteral("Cannot open archive %1").arg(zipPath);
        return false;
    }
    entries->clear();
    const auto infos = reader.fileInfoList();
    for (const auto& info : infos)
        entries->append({info.filePath, info.size, info.isDir != 0});
    return true;
}

bool extract(const QString& zipPath, const QString& destDir,
             const std::function<bool(const ZipEntry&)>& filter, QStringList* extractedFiles, QString* error)
{
    QZipReader reader(zipPath);
    if (!reader.isReadable())
    {
        if (error)
            *error = QStringLiteral("Cannot open archive %1").arg(zipPath);
        return false;
    }
    QDir dest(destDir);
    if (!dest.mkpath(QStringLiteral(".")))
    {
        if (error)
            *error = QStringLiteral("Cannot create %1").arg(destDir);
        return false;
    }

    const auto infos = reader.fileInfoList();
    for (const auto& info : infos)
    {
        const ZipEntry entry{info.filePath, info.size, info.isDir != 0};
        if (filter && !filter(entry))
            continue;
        if (!isSafeRelativePath(entry.path))
        {
            if (error)
                *error = QStringLiteral("Unsafe path in archive: %1").arg(entry.path);
            return false;
        }
        const QString target = dest.filePath(entry.path);
        if (info.isDir)
        {
            dest.mkpath(entry.path);
            continue;
        }
        if (!info.isFile)
            continue; // skip symlinks
        QDir().mkpath(QFileInfo(target).absolutePath());
        const QByteArray data = reader.fileData(info.filePath);
        if (data.size() != info.size)
        {
            if (error)
                *error = QStringLiteral("Failed to decompress %1").arg(entry.path);
            return false;
        }
        QFile out(target);
        if (!out.open(QIODevice::WriteOnly) || out.write(data) != data.size())
        {
            if (error)
                *error = QStringLiteral("Cannot write %1").arg(target);
            return false;
        }
        out.close();
        if (info.permissions & QFile::ExeOwner)
            out.setPermissions(out.permissions() | QFile::ExeOwner | QFile::ExeGroup | QFile::ExeOther);
        if (extractedFiles)
            extractedFiles->append(target);
    }
    return true;
}

QByteArray readEntry(const QString& zipPath, const QString& entryPath, bool* ok)
{
    QZipReader reader(zipPath);
    if (ok)
        *ok = false;
    if (!reader.isReadable())
        return {};
    const auto infos = reader.fileInfoList();
    for (const auto& info : infos)
    {
        if (info.filePath == entryPath)
        {
            if (ok)
                *ok = true;
            return reader.fileData(entryPath);
        }
    }
    return {};
}
} // namespace ZipArchive
