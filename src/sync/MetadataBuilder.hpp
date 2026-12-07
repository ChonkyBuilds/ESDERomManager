#pragma once

#include "esde/Gamelist.hpp"

#include <QSet>
#include <QStringList>

#include <functional>

namespace MetadataBuilder
{
// Builds the gamelist.xml for one system on the device.
//  desktop          desktop gamelist (may be null)
//  device           gamelist currently on the device (may be null)
//  desiredPaths     relPaths of desktop games that will be on the device
//  desktopAllPaths  relPaths of every desktop game of this system
//  existsOnDevice   true for relPaths (files or folders) present after sync
// Entries for desired games come from the desktop. Device-only games keep their
// device entry. Play statistics and the per-game alternative emulator (which
// is platform specific) are taken from the device.
Gamelist buildGamelist(const Gamelist* desktop, const Gamelist* device, const QSet<QString>& desiredPaths,
                       const QSet<QString>& desktopAllPaths, const std::function<bool(const QString&)>& existsOnDevice,
                       bool preservePlayStats);

// Builds a custom collection for the device: desktop entries whose game will
// be on the device, followed by device entries that point at device-only games.
QStringList buildCollection(const QStringList& desktopKeys, const QStringList& deviceKeys,
                            const std::function<bool(const QString&)>& keyOnDevice,
                            const std::function<bool(const QString&)>& isDesktopGame);

// The computer's copy of a merged collection. Entries of excluded systems (isExcludedKey) point at software
// installed on one side only, so they are kept only where the computer's own copy (desktopKeys) already had them.
QStringList desktopCollection(const QStringList& mergedKeys, const QStringList& desktopKeys,
                              const std::function<bool(const QString&)>& isExcludedKey);

// Adds collection names to CollectionSystemsCustom in es_settings.xml.
QByteArray enableCustomCollections(const QByteArray& esSettings, const QStringList& names, bool* changed = nullptr);
} // namespace MetadataBuilder
