#pragma once

#include "library/Library.hpp"

#include <QStringList>

#include <atomic>
#include <functional>
#include <memory>

struct LibraryScanOptions
{
    QString romDir;
    QString esdeDir;
    QString mediaDir;
    QStringList ignoredExtensions; // lower-case, without dot
    QStringList excludedSystems;   // system folder names, see defaultExcludedSystems()
};

namespace LibraryScanner
{
using Progress = std::function<void(const QString& status, int done, int total)>;

// Scans the desktop ROM folder (one sub folder per ES-DE system), the ES-DE
// gamelists, downloaded media and custom collections. Blocking.
std::shared_ptr<Library> scan(const LibraryScanOptions& options, const Progress& progress = {},
                              const std::atomic<bool>* cancel = nullptr);

// Default ES-DE media folder for an ES-DE data folder, honouring the
// MediaDirectory setting from settings/es_settings.xml.
QString defaultMediaDir(const QString& esdeDir);
// ROM folder configured in es_settings.xml (ROMDirectory), or empty.
QString configuredRomDir(const QString& esdeDir);

QStringList defaultIgnoredExtensions();
// Systems whose entries launch software installed on one machine (PC shortcuts, Android apps imported by ES-DE),
// so they mean nothing on the other side.
QStringList defaultExcludedSystems();

// Points one media file of a game at a replacement (another file name or size) and keeps the game's media total
// right. Returns false when the game or media index does not exist.
bool replaceMedia(Library* library, const QString& gameKey, int mediaIndex, const QString& relPath, qint64 size);
// Replaces the custom collections and each game's list of the collections it is in.
void setCollections(Library* library, const QMap<QString, QStringList>& collections);
} // namespace LibraryScanner
