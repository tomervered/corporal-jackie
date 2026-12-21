#pragma once

#include "SourceTypes.h"
#include <QHash>
#include <QList>
#include <QPair>
#include <QString>

namespace cj {

// The last Home rows, saved in the cache folder so the next start can show
// them at once while the add-ons are asked again. Only what the add-ons'
// servers sent: titles, posters and their links, nothing about the person.
// A missing or broken file reads as empty.
namespace HomeSnapshot {

// Catalog key (adapter, add-on, type and list id) -> the row's items.
QHash<QString, QList<MetaPreview>> read(const QString& path);
void write(const QString& path, const QList<QPair<QString, QList<MetaPreview>>>& rows);

} // namespace HomeSnapshot
} // namespace cj
