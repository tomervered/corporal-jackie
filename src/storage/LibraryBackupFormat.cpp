#include "LibraryBackupFormat.h"
#include "LinkRules.h"

namespace cj {
namespace backup {

namespace {

QJsonValue toJson(const PlayableSource& source) { return LibraryDatabase::sourceToJson(source); }
QJsonValue toJson(qint64 ms) { return double(ms); }
template <typename T>
QJsonValue toJson(const T& value) { return value; }

// A time in ms since 1970 from an export. Converting a double outside
// qint64's range is undefined, so anything not finite, negative or past the
// year 9999 comes back as -1, which import refuses.
qint64 readTimestamp(const QJsonValue& v)
{
    constexpr double kLatest = 253402300800000.0;  // 10000-01-01
    const double ms = v.toDouble();
    if (!std::isfinite(ms) || ms < 0 || ms > kLatest)
        return -1;
    return qint64(ms);
}

void read(const QJsonValue& v, QString& out) { out = v.toString(); }
void read(const QJsonValue& v, int& out) { out = v.toInt(); }
void read(const QJsonValue& v, double& out) { out = v.toDouble(); }
void read(const QJsonValue& v, bool& out) { out = v.toBool(); }
void read(const QJsonValue& v, qint64& out) { out = readTimestamp(v); }
void read(const QJsonValue& v, PlayableSource& out) { out = LibraryDatabase::sourceFromJson(v.toObject()); }

template <typename T>
QJsonObject write(const T& entry)
{
    QJsonObject json;
    eachField(entry, [&](const char* name, const auto& field) { json.insert(QLatin1String(name), toJson(field)); });
    return json;
}

template <typename T>
T readEntry(const QJsonObject& json)
{
    T entry;
    eachField(entry, [&](const char* name, auto& field) { read(json.value(QLatin1String(name)), field); });
    entry.poster = links::imageLinkOrEmpty(entry.poster);  // web images only: see LinkRules.h
    return entry;
}

} // namespace

QJsonObject writeWatchHistoryEntry(const HistoryEntry& entry) { return write(entry); }
HistoryEntry readWatchHistoryEntry(const QJsonObject& json) { return readEntry<HistoryEntry>(json); }
QJsonObject writeLibraryItem(const LibraryItem& item) { return write(item); }
LibraryItem readLibraryItem(const QJsonObject& json) { return readEntry<LibraryItem>(json); }

} // namespace backup

QJsonObject LibraryDatabase::sourceToJson(const PlayableSource& source)
{
    QJsonObject headers;
    for (auto it = source.headers.begin(); it != source.headers.end(); ++it)
        headers.insert(it.key(), it.value());
    QJsonArray subtitles;
    for (const SubtitleSource& subtitle : source.subtitles)
        subtitles.append(QJsonObject{{"url", subtitle.url.toString()}, {"language", subtitle.language}, {"label", subtitle.label}});
    const char* kinds[] = {"file", "http", "torrent", "archive", "usenet"};
    static_assert(std::size(kinds) == size_t(PlayableSource::Kind::Usenet) + 1);
    QJsonObject json{{"url", source.url.toString()}, {"title", source.title}, {"kind", kinds[int(source.kind)]}};
    if (!source.origin.isEmpty())
        json.insert("origin", source.origin);
    if (!headers.isEmpty())
        json.insert("headers", headers);
    if (!subtitles.isEmpty())
        json.insert("subtitles", subtitles);
    if (!source.adapter.isEmpty())
        json.insert("adapter", source.adapter);
    return json;
}

PlayableSource LibraryDatabase::sourceFromJson(const QJsonObject& json)
{
    PlayableSource source;
    source.url = QUrl(json.value("url").toString());
    source.title = json.value("title").toString();
    const QString kind = json.value("kind").toString();
    source.kind = kind == "torrent"_L1 ? PlayableSource::Kind::Torrent
           : kind == "http"_L1    ? PlayableSource::Kind::Http
           : kind == "archive"_L1 ? PlayableSource::Kind::Archive
           : kind == "usenet"_L1  ? PlayableSource::Kind::Usenet
                                              : PlayableSource::Kind::LocalFile;
    source.origin = json.value("origin").toString();
    const QJsonObject headers = json.value("headers").toObject();
    for (auto it = headers.begin(); it != headers.end(); ++it)
        source.headers.insert(it.key(), it.value().toString());
    for (const QJsonValue& value : json.value("subtitles").toArray()) {
        const QJsonObject subtitle = value.toObject();
        source.subtitles.append({QUrl(subtitle.value("url").toString()), subtitle.value("language").toString(),
                            subtitle.value("label").toString()});
    }
    source.adapter = json.value("adapter").toString();
    return source;
}

} // namespace cj
