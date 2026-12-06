#pragma once

#include "library/Library.hpp"

#include <QDateTime>
#include <QHash>
#include <QSet>
#include <QString>
#include <QVector>

#include <functional>

// Where ES-DE lives on one Android device.
struct DeviceProfile
{
    QString id;   // stable device id (ro.serialno)
    QString name; // model, for display
    QString romDir;
    QString esdeDir;
    QString mediaDir; // empty: <esdeDir>/downloaded_media

    bool isConfigured() const
    {
        return !romDir.isEmpty() && !esdeDir.isEmpty();
    }
    QString effectiveMediaDir() const
    {
        return mediaDir.isEmpty() ? esdeDir + QStringLiteral("/downloaded_media") : mediaDir;
    }
};

// Snapshot of the device's ROM and media folders.
struct DeviceState
{
    bool valid = false;
    QHash<QString, qint64> romFiles;   // "system/rel/path" -> size
    QHash<QString, qint64> mediaFiles; // "system/type/rel/path" -> size
    qint64 freeBytes = -1;
    qint64 totalBytes = -1;
    QDateTime scannedAt;
};

enum class Presence
{
    Absent,
    Partial, // some files missing or with a different size
    Present
};

struct GameDeviceStatus
{
    Presence presence = Presence::Absent;
    int filesPresent = 0;
    int mediaMissing = 0; // media of the synced types not (identically) on the device
};

// Files on the device that belong to no game of the desktop library.
struct DeviceOnlyItem
{
    QString key; // system/relPath
    QString system;
    QString relPath;
    bool isDirectory = false;
    QStringList files; // relative to the system folder
    qint64 size = 0;
};

namespace DeviceScanner
{
using Progress = std::function<void(const QString& status)>;

// Lists the ROM and media folders of the device (blocking).
bool scan(const QString& serial, const DeviceProfile& profile, DeviceState* state, QString* error,
          const Progress& progress = {});
} // namespace DeviceScanner

namespace DeviceStatus
{
QString mediaKey(const Game& game, const MediaFile& media);
// The device's copy of one media file: its mediaKey, or else a file of the same type and stem with another
// extension (cover.jpg for cover.png). Empty when the device has neither.
QString deviceMediaKey(const Game& game, const MediaFile& media, const DeviceState& state);
GameDeviceStatus compute(const Game& game, const DeviceState& state, const QSet<QString>& mediaTypes);
QVector<DeviceOnlyItem> findDeviceOnly(const Library& library, const DeviceState& state,
                                       const QSet<QString>& ignoredExtensions);
// Media on the device grouped by "system/stem", for deleting all media of a game.
QHash<QString, QStringList> mediaByStem(const DeviceState& state);
} // namespace DeviceStatus
