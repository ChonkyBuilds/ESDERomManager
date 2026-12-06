#pragma once

#include <QHash>
#include <QString>

namespace EsdeSystems
{
// Human readable name for an ES-DE system folder ("snes" -> "Nintendo SNES").
// Falls back to the folder name.
QString fullName(const QString& system);

// Loads <name>/<fullname> pairs from an es_systems.xml (e.g. ES-DE/custom_systems)
// to override/extend the built-in table.
void loadOverrides(const QString& esSystemsXmlPath);

// Common ES-DE media folders, in display order.
const QStringList& mediaTypes();
// Media types that hold images usable as box art preview, best first.
const QStringList& previewMediaTypes();
} // namespace EsdeSystems
