#pragma once
// Live TV guides from Stremio add-ons (stremio-addon-sdk docs/epg.md).
// An add-on whose manifest says behaviorHints.epgProvider has "tv"
// catalogs that take a "date" extra: catalog/tv/{id}/date=YYYY-MM-DD.json
// answers with the channels (metasDetailed), each with that UTC day's
// programmes as its videos (startTime, endTime). Pages of channels follow
// with skip=N until one comes back empty. A channel's streams are asked
// for by its own id, as a "tv" item.

#include "SourceTypes.h"

#include <QDateTime>
#include <QJsonObject>
#include <QList>

namespace cj::stremio {

struct Programme
{
    QString id;
    QString title;
    QString overview;
    QString thumbnail;  // web images only
    QDateTime start;    // UTC
    QDateTime end;
};

struct Channel
{
    MetaDetail meta;    // the channel itself, with no videos (its programmes are below)
    QString logo;       // web images only; may be empty
    QList<Programme> programmes;  // by start, none overlapping the one before
};

// metasDetailed (or a plain metas list, without programmes). Programmes
// without both times, or that end before they start, are left out.
QList<Channel> parseGuide(const QJsonObject& json);

// Adds `more`'s channels and programmes to `into`: a channel seen before
// keeps its place; a programme seen before (same id, or same start) is not
// added twice.
void mergeGuide(QList<Channel>& into, const QList<Channel>& more);

// The UTC dates a guide must be asked for to cover [from, to).
QList<QDate> guideDays(const QDateTime& from, const QDateTime& to);

} // namespace cj::stremio
