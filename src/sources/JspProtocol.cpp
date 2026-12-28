#include "JspProtocol.h"

namespace cj::jsp {

namespace {

using stremio::stringList;

QString enc(const QString& s)
{
    return QString::fromLatin1(QUrl::toPercentEncoding(s));
}

QString withQuery(QString path, const QList<QPair<QString, QString>>& items)
{
    QStringList parts;
    for (const auto& [k, v] : items)
        if (!v.isEmpty())
            parts << k + QLatin1Char('=') + enc(v);
    return parts.isEmpty() ? path : path + QLatin1Char('?') + parts.join(QLatin1Char('&'));
}

bool goodBase(const QString& s)
{
    return cj::jsp::allowedUrl(QUrl(s));
}

} // namespace

bool allowedUrl(const QUrl& u)
{
    if (!u.isValid() || u.host().isEmpty() || !u.userInfo().isEmpty())
        return false;
    const QString scheme = u.scheme().toLower();
    return scheme == "https"_L1 || (scheme == "http"_L1 && (u.host() == "127.0.0.1"_L1 || u.host() == "localhost"_L1));
}

bool isJsp(const QJsonObject& manifest)
{
    return manifest.value(u"protocol"_s).toInt() == 1;
}

std::optional<stremio::Manifest> parseManifest(const QJsonObject& json, QString* error)
{
    stremio::Manifest m = stremio::readNames(json);
    if (m.id.isEmpty() || m.name.isEmpty()) {
        if (error)
            *error = u"not a Jackie source manifest (no id or name)"_s;
        return std::nullopt;
    }
    for (const QString& name : stringList(json.value("resources"))) {
        stremio::Resource r;
        r.name = name == "streams"_L1 ? u"stream"_s : name;   // the app's own word
        m.resources << r;
    }
    for (const QJsonValue& c : json.value("catalogs").toArray()) {
        const QJsonObject o = c.toObject();
        stremio::Catalog cat = stremio::readCatalogNames(o);
        cat.searchable = o.value("search").toBool();
        cat.genres = stringList(o.value("genres"));
        cat.years = stringList(o.value("years"));
        if (!cat.type.isEmpty() && !cat.id.isEmpty())
            m.catalogs << cat;
    }
    if (!m.catalogs.isEmpty() && std::none_of(m.resources.begin(), m.resources.end(),
                                              [](const stremio::Resource& r) { return r.name == "catalog"_L1; }))
        m.resources << stremio::Resource{u"catalog"_s, {}, {}};
    return m;
}

std::optional<stremio::Manifest> parseAnyManifest(const QJsonObject& json, QString* error)
{
    return isJsp(json) ? parseManifest(json, error) : stremio::parseManifest(json, error);
}

QStringList mirrors(const QJsonObject& manifest)
{
    QStringList out;
    for (QString s : stringList(manifest.value("mirrors"))) {
        while (s.endsWith(QLatin1Char('/')))
            s.chop(1);
        if (goodBase(s) && !out.contains(s) && out.size() < 5)
            out << s;
    }
    return out;
}

Envelope parseEnvelope(const QJsonObject& json)
{
    Envelope e;
    if (!json.contains(u"ok"_s) || json.value("v").toInt() != 1) {
        e.code = u"unavailable"_s;
        e.message = u"not a Jackie answer"_s;
        return e;
    }
    e.ok = json.value("ok").toBool();
    if (e.ok) {
        e.data = json.value("data").toObject();
        e.ttl = qBound(0, json.value("ttl").toInt(60), 3600);
        return e;
    }
    const QJsonObject err = json.value("error").toObject();
    e.code = err.value("code").toString(u"unavailable"_s);
    e.message = err.value("message").toString();
    e.retryAfter = qBound(0, err.value("retryAfter").toInt(), 3600);
    return e;
}

bool validData(const QString& path, const QJsonObject& data)
{
    const auto has = [&](const char* key, QJsonValue::Type type) { return data.value(QLatin1String(key)).type() == type; };
    if (path.startsWith("/catalog/"_L1) || path.startsWith("/search"_L1))
        return has("items", QJsonValue::Array);
    if (path.startsWith("/streams/"_L1))
        return has("streams", QJsonValue::Array);
    if (path.startsWith("/subtitles/"_L1))
        return has("subtitles", QJsonValue::Array);
    if (path.startsWith("/meta/"_L1))
        return has("id", QJsonValue::String) && !data.value("id").toString().isEmpty();
    return true;
}

QString describe(const Envelope& e)
{
    return e.message.isEmpty() ? e.code : e.code + u": "_s + e.message;
}

bool isDefinitive(const Envelope& e)
{
    return e.code == "not_found"_L1 || e.code == "bad_request"_L1;
}

QString catalogPath(const QString& type, const QString& id, const QString& search, const QString& genre,
                    const QString& year, int skip)
{
    return withQuery(u"/catalog/"_s + enc(type) + QLatin1Char('/') + enc(id),
                     {{u"q"_s, search},
                      {u"genre"_s, genre},
                      {u"year"_s, year},
                      {u"skip"_s, skip > 0 ? QString::number(skip) : QString()}});
}

QString metaPath(const QString& type, const QString& id)
{
    return u"/meta/"_s + enc(type) + QLatin1Char('/') + enc(id);
}

QString streamsPath(const QString& type, const QString& videoId)
{
    return u"/streams/"_s + enc(type) + QLatin1Char('/') + enc(videoId);
}

QString subtitlesPath(const QString& type, const QString& videoId)
{
    return u"/subtitles/"_s + enc(type) + QLatin1Char('/') + enc(videoId);
}

namespace {

QJsonObject withReleaseInfo(QJsonObject o)
{
    if (o.contains("year") && !o.contains("releaseInfo"))
        o.insert("releaseInfo", QString::number(o.value("year").toInt()));
    return o;
}

} // namespace

QJsonObject catalogAsStremio(const QJsonObject& data)
{
    QJsonArray metas;
    for (const QJsonValue& v : data.value("items").toArray())
        metas.append(withReleaseInfo(v.toObject()));
    return QJsonObject{{"metas", metas}};
}

QJsonObject metaAsStremio(const QJsonObject& data)
{
    return QJsonObject{{"meta", withReleaseInfo(data)}};
}

QJsonObject streamsAsStremio(const QJsonObject& data)
{
    QJsonArray out;
    for (const QJsonValue& v : data.value("streams").toArray()) {
        const QJsonObject s = v.toObject();
        QJsonObject hints;
        if (s.contains("size"))
            hints.insert("videoSize", s.value("size"));
        if (!s.value("group").toString().isEmpty())
            hints.insert("bingeGroup", s.value("group"));
        // Typed fields beat what a label says (StremioProtocol reads these two).
        if (s.contains("quality"))
            hints.insert("cjQuality", s.value("quality"));
        if (s.contains("seeders"))
            hints.insert("cjSeeders", s.value("seeders"));
        QJsonObject o{{"name", s.value("name")}, {"description", s.value("detail")}};
        const QString kind = s.value("kind").toString();
        if (kind == "torrent"_L1) {
            o.insert("infoHash", s.value("infoHash"));
            if (s.contains("fileIdx"))
                o.insert("fileIdx", s.value("fileIdx"));
            QJsonArray sources;
            for (const QString& t : stringList(s.value("trackers")))
                sources.append(u"tracker:"_s + t);
            o.insert("sources", sources);
        } else if (kind == "http"_L1) {
            o.insert("url", s.value("url"));
            if (const QJsonObject h = s.value("headers").toObject(); !h.isEmpty())
                hints.insert("proxyHeaders", QJsonObject{{"request", h}});
        } else {
            continue;   // a kind this version does not know: only that item is dropped
        }
        if (!hints.isEmpty())
            o.insert("behaviorHints", hints);
        out.append(o);
    }
    return QJsonObject{{"streams", out}};
}

QJsonObject subtitlesAsStremio(const QJsonObject& data)
{
    return QJsonObject{{"subtitles", data.value("subtitles")}};
}

} // namespace cj::jsp
