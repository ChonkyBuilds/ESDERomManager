#pragma once

#include <QHash>
#include <QSet>
#include <QString>

namespace EsdeSystems
{
// Human readable name for an ES-DE system folder ("snes" -> "Nintendo SNES").
// Falls back to the folder name.
QString fullName(const QString& system);

// File extensions (lower case, without dot) ES-DE accepts for a system on any platform: from the built-in table of
// ES-DE's es_systems.xml, or from custom_systems. Empty for an unknown system.
QSet<QString> extensions(const QString& system);
// Whether ES-DE would show the file as a game: its extension is one of `systemExtensions`. Always true for an unknown
// system (empty set). Members of multi-file games (a .cue's .bin tracks) are grouped separately.
bool isGameFile(const QSet<QString>& systemExtensions, const QString& path);

// Loads systems from an es_systems.xml (e.g. ES-DE/custom_systems): their full names and extensions override or
// extend the built-in table.
void loadOverrides(const QString& esSystemsXmlPath);

// Common ES-DE media folders, in display order.
const QStringList& mediaTypes();
// Media types that hold images usable as box art preview, best first.
const QStringList& previewMediaTypes();
} // namespace EsdeSystems
