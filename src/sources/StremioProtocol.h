#pragma once
// The Stremio add-on protocol, as plain functions: parse a manifest, build
// request URLs, and turn responses into source types. No network here, so
// every rule is unit-tested. Protocol: github.com/Stremio/stremio-addon-sdk
// (docs/protocol.md and docs/api/responses).

#include "PackPlan.h"
#include "SourceTypes.h"

#include <QJsonObject>
#include <QUrl>

#include <optional>

namespace cj::stremio {

struct Resource
{
    QString name;           // "catalog", "meta", "stream", "subtitles"
    QStringList types;      // empty = the manifest's types
    QStringList idPrefixes; // empty = the manifest's prefixes
};

struct Catalog
{
    QString type;
    QString id;
    QString name;
    bool searchable = false;
    bool searchRequired = false;
    QStringList genres;          // the "genre" filter's options; empty = no filter
    bool genreRequired = false;  // answers only with a genre picked
    QStringList years;           // the "year" filter's options (2026, 2010s, Older...); empty = no filter
    bool guide = false;          // takes a "date" extra: a Live TV guide (StremioEpg.h)
};

struct Manifest
{
    QString id;
    QString version;
    QString name;
    QString description;
    QString logo;
    QStringList types;
    QStringList idPrefixes;  // empty = any id
    QList<Resource> resources;
    QList<Catalog> catalogs;
    bool configurationRequired = false;
    bool configurable = false;  // has a /configure page (behaviorHints)
    bool epgProvider = false;   // its "date" catalogs are a channel guide (behaviorHints)
    bool p2p = false;           // lists torrents
    bool adult = false;         // for adults only

    // Does this add-on answer `resource` for this type and id?
    bool serves(const QString& resource, const QString& type, const QString& id) const;
};

// The parts of a manifest and of its lists that Stremio's and Jackie's
// protocols (JspProtocol.h) write the same way.
QStringList stringList(const QJsonValue& v);
Manifest readNames(const QJsonObject& json);
Catalog readCatalogNames(const QJsonObject& json);

std::optional<Manifest> parseManifest(const QJsonObject& json, QString* error);

// An add-on's setup page: "https://host/path/configure" for
// "https://host/path/manifest.json", the convention Stremio's add-ons follow.
QUrl configureUrl(const QUrl& manifestUrl);

// "stremio://host/path/manifest.json" -> "https://host/path/manifest.json".
// Returns an invalid URL for anything that is not a manifest link.
QUrl normalizeManifestUrl(const QString& text);

// The add-on's base: the manifest URL without "/manifest.json".
QString baseOf(const QUrl& manifestUrl);

// {base}/{resource}/{type}/{id}.json, or with extras
// {base}/{resource}/{type}/{id}/{name=value&...}.json
QUrl resourceUrl(const QString& base, const QString& resource, const QString& type, const QString& id,
                 const QList<QPair<QString, QString>>& extras = {});

QList<MetaPreview> parseMetas(const QJsonObject& json);
std::optional<MetaDetail> parseMeta(const QJsonObject& json);

// One add-on in a directory of add-ons (the protocol's "addon_catalog").
struct StoreEntry
{
    QUrl link;   // its manifest link, to install it by
    Manifest manifest;
};
// A directory's answer: {"addons": [{transportUrl, manifest}, ...]}. Left
// out: repeats, bad manifests, adults-only add-ons, and anything that is not
// reached by an https manifest link.
QList<StoreEntry> parseAddonDirectory(const QJsonObject& json);

// Streams become playable sources: infoHash (+ fileIdx, + "tracker:" sources)
// becomes a magnet link with "so" set to the file, url stays a web link with
// any request headers the add-on gives. Others (YouTube ids, external links)
// are skipped: nothing in v1 plays them.
// rarUrls, zipUrls, tarUrls, 7zipUrls, tgzUrls or nzbUrl (+ servers), with
// fileIdx and fileMustInclude: what to open, or nothing.
std::optional<PackPlan> packPlanOf(const QJsonObject& stream);

QList<StreamOption> parseStreams(const QJsonObject& json, const QString& addonId, const QString& addonName);

// Only http and https subtitle links are kept. A subtitle file the user picks
// on this computer comes in through PlaybackSession::addExternalSubtitle instead.
QList<SubtitleSource> parseSubtitles(const QJsonObject& json);

// A request header an add-on may set: a token name, and a value without
// control characters (no CR or LF that would start another header).
bool isSafeHeader(const QString& name, const QString& value);

} // namespace cj::stremio
