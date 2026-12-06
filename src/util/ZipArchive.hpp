#pragma once

#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

struct ZipEntry
{
    QString path;
    qint64 size = 0;
    bool isDir = false;
};

// Thin wrapper around Qt's private QZipReader. Entries are read into memory,
// so this is meant for APK bundles and the platform-tools archive.
namespace ZipArchive
{
bool list(const QString& zipPath, QVector<ZipEntry>* entries, QString* error = nullptr);

// Extracts the entries accepted by `filter` (all when empty) below destDir.
// Paths that would escape destDir ("../") are rejected.
bool extract(const QString& zipPath, const QString& destDir,
             const std::function<bool(const ZipEntry&)>& filter, QStringList* extractedFiles,
             QString* error = nullptr);

QByteArray readEntry(const QString& zipPath, const QString& entryPath, bool* ok = nullptr);
} // namespace ZipArchive
