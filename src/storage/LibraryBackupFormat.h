#pragma once
#include "LibraryDatabase.h"

namespace cj::backup {

QJsonObject writeWatchHistoryEntry(const HistoryEntry& entry);
HistoryEntry readWatchHistoryEntry(const QJsonObject& json);
QJsonObject writeLibraryItem(const LibraryItem& item);
LibraryItem readLibraryItem(const QJsonObject& json);

// Every field with its name in an export, in the order of the database's
// columns: the one list that both files are written and read by.
template <typename Entry, typename Visit>
    requires std::same_as<std::remove_const_t<Entry>, HistoryEntry>
void eachField(Entry& e, Visit&& visit)
{
    visit("key", e.key); visit("adapter", e.adapter); visit("provider", e.provider); visit("itemId", e.itemId);
    visit("itemType", e.itemType); visit("itemName", e.itemName); visit("poster", e.poster);
    visit("videoId", e.videoId); visit("videoTitle", e.videoTitle); visit("season", e.season); visit("episode", e.episode);
    visit("source", e.source); visit("position", e.position); visit("duration", e.duration);
    visit("updatedAt", e.updatedAt); visit("finished", e.finished);
}

template <typename Item, typename Visit>
    requires std::same_as<std::remove_const_t<Item>, LibraryItem>
void eachField(Item& i, Visit&& visit)
{
    visit("adapter", i.adapter); visit("provider", i.provider); visit("itemId", i.itemId); visit("type", i.type);
    visit("name", i.name); visit("poster", i.poster); visit("releaseInfo", i.releaseInfo); visit("addedAt", i.addedAt);
}

} // namespace cj::backup
