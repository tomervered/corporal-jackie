#include "StremioProtocol.h"

#include "LinkRules.h"
#include "Logging.h"

#include "StreamRanking.h"

#include <QJsonArray>
#include <QDateTime>
#include <QRegularExpression>
#include <QSet>
#include <QTimeZone>
#include <QUrlQuery>

#include <algorithm>

namespace cj::stremio {
namespace {

// encodeURIComponent, as Stremio clients use for ids and extra values.
QString encodeComponent(const QString& s)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(s, "-_.!~*'()"));
}

MetaPreview previewOf(const QJsonObject& o)
{
    MetaPreview m;
    m.id = o.value("id").toString();
    m.type = o.value("type").toString();
    m.name = o.value("name").toString();
    m.poster = links::imageLinkOrEmpty(o.value("poster").toString());  // web images only: see LinkRules.h
    m.releaseInfo = o.value("releaseInfo").toVariant().toString();
    if (m.releaseInfo.isEmpty())
        m.releaseInfo = o.value("year").toVariant().toString();
    m.description = o.value("description").toString();
    m.background = links::imageLinkOrEmpty(o.value("background").toString());
    return m;
}

} // namespace

bool Manifest::serves(const QString& resource, const QString& type, const QString& id) const
{
    for (const Resource& r : resources) {
        if (r.name != resource)
            continue;
        const QStringList& ts = r.types.isEmpty() ? types : r.types;
        if (!ts.isEmpty() && !ts.contains(type))
            continue;
        const QStringList& prefixes = r.idPrefixes.isEmpty() ? idPrefixes : r.idPrefixes;
        if (prefixes.isEmpty())
            return true;
        for (const QString& p : prefixes)
            if (id.startsWith(p))
                return true;
    }
    return false;
}

QStringList stringList(const QJsonValue& v)
{
    QStringList out;
    for (const QJsonValue& item : v.toArray())
        if (item.isString())
            out << item.toString();
    return out;
}

Manifest readNames(const QJsonObject& json)
{
    Manifest m;
    m.id = json.value("id").toString();
    m.name = json.value("name").toString();
    m.version = json.value("version").toString();
    m.description = json.value("description").toString();
    m.logo = links::imageLinkOrEmpty(json.value("logo").toString());
    m.types = stringList(json.value("types"));
    m.idPrefixes = stringList(json.value("idPrefixes"));
    return m;
}

Catalog readCatalogNames(const QJsonObject& json)
{
    Catalog c;
    c.type = json.value("type").toString();
    c.id = json.value("id").toString();
    c.name = json.value("name").toString();
    if (c.name.isEmpty())
        c.name = c.id;
    return c;
}

std::optional<Manifest> parseManifest(const QJsonObject& json, QString* error)
{
    Manifest m = readNames(json);
    if (m.id.isEmpty() || m.name.isEmpty()) {
        if (error)
            *error = QStringLiteral("not a Stremio add-on manifest (no id or name)");
        return std::nullopt;
    }
    for (const QJsonValue& r : json.value("resources").toArray()) {
        Resource res;
        if (r.isString()) {
            res.name = r.toString();
        } else {
            const QJsonObject o = r.toObject();
            res.name = o.value("name").toString();
            res.types = stringList(o.value("types"));
            res.idPrefixes = stringList(o.value("idPrefixes"));
        }
        if (!res.name.isEmpty())
            m.resources << res;
    }
    for (const QJsonValue& c : json.value("catalogs").toArray()) {
        const QJsonObject o = c.toObject();
        Catalog cat = readCatalogNames(o);
        // Current form: "extra": [{"name": "search", "isRequired": true}].
        for (const QJsonValue& e : o.value("extra").toArray()) {
            const QJsonObject eo = e.toObject();
            if (eo.value("name").toString() == QLatin1String("search")) {
                cat.searchable = true;
                cat.searchRequired = eo.value("isRequired").toBool();
            } else if (eo.value("name").toString() == QLatin1String("genre")) {
                cat.genres = stringList(eo.value("options"));
                cat.genreRequired = eo.value("isRequired").toBool() && !cat.genres.isEmpty();
            } else if (eo.value("name").toString() == QLatin1String("year")) {
                cat.years = stringList(eo.value("options"));
            } else if (eo.value("name").toString() == QLatin1String("date")) {
                cat.guide = true;
            }
        }
        // Older form: "extraSupported" / "extraRequired" lists of names.
        if (stringList(o.value("extraSupported")).contains(QStringLiteral("search")))
            cat.searchable = true;
        if (stringList(o.value("extraRequired")).contains(QStringLiteral("search")))
            cat.searchRequired = true;
        if (cat.genres.isEmpty())
            cat.genres = stringList(o.value("genres"));
        if (!cat.type.isEmpty() && !cat.id.isEmpty())
            m.catalogs << cat;
    }
    // Catalogs imply the catalog resource, even if an add-on forgot to list it.
    if (!m.catalogs.isEmpty() && std::none_of(m.resources.begin(), m.resources.end(),
                                              [](const Resource& r) { return r.name == "catalog"; }))
        m.resources << Resource{QStringLiteral("catalog"), {}, {}};
    const QJsonObject hints = json.value("behaviorHints").toObject();
    m.configurationRequired = hints.value("configurationRequired").toBool();
    m.p2p = hints.value("p2p").toBool();
    m.adult = hints.value("adult").toBool();
    m.configurable = m.configurationRequired || hints.value("configurable").toBool();
    m.epgProvider = hints.value("epgProvider").toBool();
    return m;
}

QList<StoreEntry> parseAddonDirectory(const QJsonObject& json)
{
    QList<StoreEntry> out;
    QSet<QString> seen;
    for (const QJsonValue& v : json.value("addons").toArray()) {
        const QJsonObject o = v.toObject();
        const QUrl link = normalizeManifestUrl(o.value("transportUrl").toString());
        const auto manifest = parseManifest(o.value("manifest").toObject(), nullptr);
        if (link.scheme().toLower() != QLatin1String("https") || !manifest || manifest->adult || seen.contains(manifest->id))
            continue;
        seen.insert(manifest->id);
        out << StoreEntry{link, *manifest};
    }
    return out;
}

QUrl normalizeManifestUrl(const QString& text)
{
    QString t = text.trimmed();
    if (t.startsWith(QLatin1String("stremio://"), Qt::CaseInsensitive))
        t = QStringLiteral("https://") + t.mid(10);
    QUrl url(t);
    const QString scheme = url.scheme().toLower();
    if (!url.isValid() || (scheme != QLatin1String("https") && scheme != QLatin1String("http")))
        return {};
    if (!url.path().endsWith(QLatin1String("/manifest.json")))
        return {};
    return url;
}

QUrl configureUrl(const QUrl& manifestUrl)
{
    return QUrl(baseOf(manifestUrl) + QStringLiteral("/configure"), QUrl::StrictMode);
}

QString baseOf(const QUrl& manifestUrl)
{
    QString s = manifestUrl.toString(QUrl::FullyEncoded | QUrl::RemoveQuery | QUrl::RemoveFragment);
    s.chop(int(qstrlen("/manifest.json")));
    return s;
}

QUrl resourceUrl(const QString& base, const QString& resource, const QString& type, const QString& id,
                 const QList<QPair<QString, QString>>& extras)
{
    QString path = base + QLatin1Char('/') + resource + QLatin1Char('/') + encodeComponent(type) + QLatin1Char('/')
                 + encodeComponent(id);
    if (!extras.isEmpty()) {
        QStringList parts;
        for (const auto& [name, value] : extras)
            parts << encodeComponent(name) + QLatin1Char('=') + encodeComponent(value);
        path += QLatin1Char('/') + parts.join(QLatin1Char('&'));
    }
    return QUrl::fromEncoded(QString(path + QStringLiteral(".json")).toUtf8());
}

QList<MetaPreview> parseMetas(const QJsonObject& json)
{
    QList<MetaPreview> out;
    for (const QJsonValue& v : json.value("metas").toArray()) {
        MetaPreview m = previewOf(v.toObject());
        if (!m.id.isEmpty() && !m.name.isEmpty())
            out << m;
    }
    return out;
}

namespace {

// Stremio's newer meta format names people and the rating in `links`
// ({name, category, url}); the older one in `cast`, `director`, `imdbRating`.
QStringList namesFromLinks(const QJsonArray& links, QLatin1String category)
{
    QStringList out;
    for (const QJsonValue& v : links) {
        const QJsonObject l = v.toObject();
        if (l.value("category").toString().compare(category, Qt::CaseInsensitive) == 0 && l.value("name").isString())
            out << l.value("name").toString();
    }
    return out;
}

// Only IMDb's own title pages: the link opens in the person's browser.
QUrl imdbPageOf(const QString& id, const QJsonArray& links)
{
    static const QRegularExpression titleId(QStringLiteral("^tt\\d{1,10}$"));
    const QString tt = id.section(QLatin1Char(':'), 0, 0);
    if (titleId.match(tt).hasMatch())
        return QUrl(QStringLiteral("https://www.imdb.com/title/%1/").arg(tt));
    for (const QJsonValue& v : links) {
        const QUrl url(v.toObject().value("url").toString());
        const QString host = url.host().toLower();
        if (url.scheme() == QLatin1String("https") && (host == QLatin1String("imdb.com") || host == QLatin1String("www.imdb.com"))
            && titleId.match(url.path().section(QLatin1Char('/'), 2, 2)).hasMatch()
            && url.path().startsWith(QLatin1String("/title/")))
            return QUrl(QStringLiteral("https://www.imdb.com/title/%1/").arg(url.path().section(QLatin1Char('/'), 2, 2)));
    }
    return {};
}

// The day an episode is out here. "2026-12-29T02:00:00.000Z" is still the
// evening of the 28th in New York; midnight UTC is how add-ons write a day
// with no time, so it stays that day everywhere.
QString localDay(const QString& released)
{
    const QString day = released.left(10);
    if (released.size() <= 10)
        return day;
    const QDateTime at = QDateTime::fromString(released, Qt::ISODateWithMs);
    if (!at.isValid() || at.toUTC().time() == QTime(0, 0))
        return day;
    return at.toLocalTime().date().toString(Qt::ISODate);
}

// Trailers come in two shapes: the older {source: YouTube id, type}, and
// stream objects ({url} or {ytId}, with a name). Ones that play in the app
// come first; clips after trailers.
QList<Trailer> trailersOf(const QJsonObject& meta)
{
    static const QRegularExpression youtubeId(QStringLiteral("^[A-Za-z0-9_-]{11}$"));
    QList<Trailer> out;
    for (const char* key : {"trailers", "trailerStreams"}) {
        for (const QJsonValue& v : meta.value(QLatin1String(key)).toArray()) {
            const QJsonObject o = v.toObject();
            Trailer t;
            t.title = o.value("title").toString(o.value("name").toString()).simplified().left(120);
            t.clip = o.value("type").toString().compare(QLatin1String("Clip"), Qt::CaseInsensitive) == 0;
            const QUrl url(o.value("url").toString(), QUrl::StrictMode);
            const QString id = o.value("ytId").toString(o.value("source").toString());
            if (url.isValid() && url.scheme() == QLatin1String("https") && !url.host().isEmpty())
                t.url = url;
            else if (youtubeId.match(id).hasMatch())
                t.youtubeId = id;
            else
                continue;
            if (!out.contains(t) && out.size() < 10)
                out << t;
        }
    }
    const auto rank = [](const Trailer& t) { return (t.clip ? 2 : 0) + (t.url.isEmpty() ? 1 : 0); };
    std::stable_sort(out.begin(), out.end(), [&](const Trailer& a, const Trailer& b) { return rank(a) < rank(b); });
    return out;
}

// A list of names, trimmed, without repeats, at most `most`.
QStringList tidyNames(const QStringList& names, int most)
{
    QStringList out;
    for (const QString& n : names) {
        const QString name = n.simplified().left(80);
        if (!name.isEmpty() && !out.contains(name))
            out << name;
        if (out.size() >= most)
            break;
    }
    return out;
}

} // namespace

std::optional<MetaDetail> parseMeta(const QJsonObject& json)
{
    const QJsonObject o = json.value("meta").toObject();
    MetaDetail d;
    d.preview = previewOf(o);
    if (d.preview.id.isEmpty())
        return std::nullopt;
    d.background = links::imageLinkOrEmpty(o.value("background").toString());
    d.runtime = o.value("runtime").toString();
    d.genres = stringList(o.value("genres"));
    const QJsonArray links = o.value("links").toArray();
    d.directors = tidyNames(o.value("director").isArray() ? stringList(o.value("director"))
                                                          : namesFromLinks(links, QLatin1String("Directors")), 3);
    d.cast = tidyNames(o.value("cast").isArray() ? stringList(o.value("cast")) : namesFromLinks(links, QLatin1String("Cast")), 6);
    {
        // "7.4", or "7.4/10" in some add-ons; anything else is not shown.
        QString rating = o.value("imdbRating").toVariant().toString();
        if (rating.isEmpty()) {
            const QStringList fromLinks = namesFromLinks(links, QLatin1String("imdb"));
            rating = fromLinks.value(0);
        }
        static const QRegularExpression number(QStringLiteral("^(\\d{1,2}(?:\\.\\d)?)(?:/10)?$"));
        const QRegularExpressionMatch m = number.match(rating.trimmed());
        if (m.hasMatch() && m.captured(1).toDouble() <= 10)
            d.rating = m.captured(1);
    }
    d.imdbPage = imdbPageOf(d.preview.id, links);
    d.trailers = trailersOf(o);
    for (const QJsonValue& v : o.value("videos").toArray()) {
        const QJsonObject vo = v.toObject();
        VideoEntry e;
        e.id = vo.value("id").toString();
        e.title = vo.value("title").toString();
        if (e.title.isEmpty())
            e.title = vo.value("name").toString();
        e.season = vo.value("season").toInt();
        e.episode = vo.value("episode").toInt(vo.value("number").toInt());
        e.released = localDay(vo.value("released").toString());
        e.thumbnail = links::imageLinkOrEmpty(vo.value("thumbnail").toString());
        if (!e.id.isEmpty())
            d.videos << e;
    }
    // Episodes in order; specials (season 0) last.
    std::stable_sort(d.videos.begin(), d.videos.end(), [](const VideoEntry& a, const VideoEntry& b) {
        const int sa = a.season == 0 ? 1 << 20 : a.season, sb = b.season == 0 ? 1 << 20 : b.season;
        return sa != sb ? sa < sb : a.episode < b.episode;
    });
    return d;
}

std::optional<PackPlan> packPlanOf(const QJsonObject& o)
{
    static const std::pair<const char*, const char*> lists[] = {
        {"rarUrls", "rar"}, {"zipUrls", "zip"}, {"tarUrls", "tar"}, {"7zipUrls", "7z"}, {"tgzUrls", "tgz"}};
    PackPlan plan;
    if (o.contains("fileIdx") && o.value("fileIdx").isDouble())
        plan.fileIdx = o.value("fileIdx").toInt(-1);
    plan.mustInclude = o.value("fileMustInclude").toString();
    if (plan.mustInclude.isEmpty() && o.value("fileMustInclude").isArray())
        plan.mustInclude = stringList(o.value("fileMustInclude")).join(QLatin1Char('|'));
    const QString nzb = o.value("nzbUrl").toString();
    if (!nzb.isEmpty()) {
        const QUrl url(nzb, QUrl::StrictMode);
        if (!links::isWebLink(url))
            return std::nullopt;
        plan.kind = PackPlan::Kind::Usenet;
        plan.nzb = url;
        for (const QString& server : stringList(o.value("servers")))
            if (server.startsWith(QLatin1String("nntp://")) || server.startsWith(QLatin1String("nntps://")))
                plan.servers << server;
        return plan;
    }
    for (const auto& [key, format] : lists) {
        const QJsonArray list = o.value(QLatin1String(key)).toArray();
        if (list.isEmpty())
            continue;
        plan.format = QLatin1String(format);
        for (const QJsonValue& v : list) {
            // {url, bytes}, or [url, bytes] as Stremio's own code writes it.
            const QJsonArray pair = v.toArray();
            const QJsonObject obj = v.toObject();
            const QUrl url(v.isString() ? v.toString() : !pair.isEmpty() ? pair.at(0).toString() : obj.value("url").toString(),
                           QUrl::StrictMode);
            const double bytes = !pair.isEmpty() ? pair.at(1).toDouble(-1) : obj.value("bytes").toDouble(-1);
            if (!links::isWebLink(url))
                return std::nullopt;
            plan.volumes.append({url, bytes >= 0 && bytes <= 1125899906842624.0 ? qint64(bytes) : -1});
        }
        return plan.volumes.isEmpty() ? std::nullopt : std::optional<PackPlan>(plan);
    }
    return std::nullopt;
}

QList<StreamOption> parseStreams(const QJsonObject& json, const QString& addonId, const QString& addonName)
{
    QList<StreamOption> out;
    for (const QJsonValue& v : json.value("streams").toArray()) {
        const QJsonObject o = v.toObject();
        const QJsonObject hints = o.value("behaviorHints").toObject();
        StreamOption s;
        s.providerName = addonName;
        s.name = o.value("name").toString();
        s.description = o.value("description").toString();
        if (s.description.isEmpty())
            s.description = o.value("title").toString();  // the older field
        s.bingeGroup = hints.value("bingeGroup").toString();
        const QString filename = hints.value("filename").toString();
        // Converting a double past qint64 is undefined: a size beyond 1 PiB
        // (or not a number) is ignored.
        if (const double size = hints.value("videoSize").toDouble(-1); size >= 0 && size <= 1125899906842624.0)
            s.sizeBytes = qint64(size);
        // Typed values some sources send (Jackie sources always do): they win
        // over the guess from the label, which only fills what is missing.
        if (const int q = hints.value("cjQuality").toInt(0); q > 0 && q <= 8640)
            s.quality = q;
        if (const int n = hints.value("cjSeeders").toInt(-1); n >= 0 && n <= 10000000)
            s.seeders = n;
        s.source.adapter = QStringLiteral("stremio:") + addonId;

        const QString infoHash = o.value("infoHash").toString();
        const QString url = o.value("url").toString();
        if (!infoHash.isEmpty()) {
            QUrlQuery q;
            q.addQueryItem(QStringLiteral("xt"), QStringLiteral("urn:btih:") + infoHash.toLower());
            const QString dn = filename.isEmpty() ? s.description.section(QLatin1Char('\n'), 0, 0) : filename;
            if (!dn.isEmpty())
                q.addQueryItem(QStringLiteral("dn"), QString::fromLatin1(QUrl::toPercentEncoding(dn)));
            for (const QString& src : stringList(o.value("sources")))
                if (src.startsWith(QLatin1String("tracker:")))
                    q.addQueryItem(QStringLiteral("tr"), QString::fromLatin1(QUrl::toPercentEncoding(src.mid(8))));
            if (o.contains("fileIdx") && !o.value("fileIdx").isNull())
                q.addQueryItem(QStringLiteral("so"), QString::number(o.value("fileIdx").toInt()));
            s.source.url = QUrl(QStringLiteral("magnet:?") + q.toString(QUrl::FullyEncoded));
            s.source.kind = PlayableSource::Kind::Torrent;
        } else if (url.startsWith(QLatin1String("http://")) || url.startsWith(QLatin1String("https://"))) {
            s.source.url = QUrl(url);
            s.source.kind = PlayableSource::Kind::Http;
            const QJsonObject request = hints.value("proxyHeaders").toObject().value("request").toObject();
            for (auto it = request.begin(); it != request.end(); ++it) {
                // A line break in a header would write a header of the
                // add-on's choosing, or a second request.
                if (isSafeHeader(it.key(), it.value().toString()))
                    s.source.headers.insert(it.key(), it.value().toString());
                else
                    qCWarning(lcSources) << "Dropping a stream header with control characters from" << addonId;
            }
        } else if (auto plan = packPlanOf(o)) {
            // A file in archives, or a Usenet post: played in place
            // (src/packed). The player turns the plan into a cjpack:// link.
            s.source.kind = plan->kind == PackPlan::Kind::Usenet ? PlayableSource::Kind::Usenet
                                                                 : PlayableSource::Kind::Archive;
            s.source.origin = plan->toOrigin();
            s.source.url = plan->url();
            if (s.sizeBytes < 0 && plan->kind == PackPlan::Kind::Archive) {
                qint64 total = 0;
                for (const auto& v : plan->volumes)
                    total = v.second >= 0 && total >= 0 ? total + v.second : -1;
                if (total > 0)
                    s.sizeBytes = total;
            }
        } else {
            continue;  // ytId, externalUrl, or nothing playable
        }
        for (const SubtitleSource& sub : parseSubtitles(o))
            s.source.subtitles << sub;
        ranking::fillFromLabels(s);
        out << s;
    }
    return out;
}

bool isSafeHeader(const QString& name, const QString& value)
{
    return name.size() <= 256 && value.size() <= 8192 && links::isSafeHeader(name, value);
}

QList<SubtitleSource> parseSubtitles(const QJsonObject& json)
{
    QList<SubtitleSource> out;
    for (const QJsonValue& v : json.value("subtitles").toArray()) {
        const QJsonObject o = v.toObject();
        const QUrl url(o.value("url").toString(), QUrl::StrictMode);
        // A web link and nothing else: an add-on must not point the player
        // at a file on this computer, or at a protocol it would then try.
        const QString scheme = url.scheme().toLower();
        if (!url.isValid() || url.host().isEmpty()
            || (scheme != QLatin1String("https") && scheme != QLatin1String("http")))
            continue;
        SubtitleSource s;
        s.url = url;
        s.language = o.value("lang").toString();
        s.label = o.value("label").toString();
        out << s;
    }
    return out;
}

} // namespace cj::stremio
