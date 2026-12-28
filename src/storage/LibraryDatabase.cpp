#include "LibraryDatabase.h"
#include "LibraryBackupFormat.h"

#include "LinkRules.h"
#include "Logging.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QSet>
#include <QUrlQuery>

#include <sqlite3.h>

#include <algorithm>
#include <cmath>
#include <condition_variable>
#include <deque>
#include <future>
#include <iterator>
#include <mutex>
#include <thread>

namespace cj {

namespace {

// Each entry moves the schema up one version. Never edit one that shipped:
// add the next.
const char* const kMigrations[] = {
    // 1: first release
    R"sql(
    CREATE TABLE meta(key TEXT PRIMARY KEY, value TEXT NOT NULL);
    CREATE TABLE settings(key TEXT PRIMARY KEY, value TEXT NOT NULL);
    CREATE TABLE addons(position INTEGER NOT NULL, transport_url TEXT PRIMARY KEY, manifest TEXT NOT NULL);
    CREATE TABLE folders(position INTEGER NOT NULL, path TEXT PRIMARY KEY);
    CREATE TABLE history(
        key TEXT PRIMARY KEY, adapter TEXT, provider TEXT, item_id TEXT, item_type TEXT,
        item_name TEXT, poster TEXT, video_id TEXT, video_title TEXT, season INTEGER, episode INTEGER,
        source TEXT, position REAL, duration REAL, updated_at INTEGER, finished INTEGER);
    CREATE INDEX history_by_time ON history(updated_at DESC);
    CREATE TABLE library(
        key TEXT PRIMARY KEY, adapter TEXT, provider TEXT, item_id TEXT, type TEXT, name TEXT,
        poster TEXT, release_info TEXT, added_at INTEGER);
    )sql",
    // 2: an add-on can be switched off without removing it
    R"sql(
    ALTER TABLE addons ADD COLUMN disabled INTEGER NOT NULL DEFAULT 0;
    )sql",
    // 3: series records, for the next episode in Continue Watching (0.4.3).
    // Empty after the upgrade: the next details page or playback of a
    // series fills its record. The history is not touched.
    R"sql(
    CREATE TABLE series(
        item_key TEXT PRIMARY KEY, provider TEXT, fetched_at INTEGER, updated_at INTEGER,
        episodes TEXT NOT NULL, watched TEXT NOT NULL);
    )sql",
};
static_assert(std::size(kMigrations) == LibraryDatabase::kSchemaVersion, "one migration per schema version");

// The last SQLite error on this thread, for the write that failed.
thread_local QString t_lastError;

void noteError(sqlite3* db, const char* what = nullptr)
{
    t_lastError = QString::fromUtf8(what ? what : sqlite3_errmsg(db));
    qCWarning(lcStorage).noquote() << "SQL error:" << t_lastError;
}

// A prepared statement: binds its values in order, reads Qt types, and
// finalizes itself.
class Statement
{
public:
    template <typename... Values>
    Statement(sqlite3* db, const char* sql, const Values&... values)
    {
        if (sqlite3_prepare_v2(db, sql, -1, &m_s, nullptr) != SQLITE_OK)
            noteError(db);
        [[maybe_unused]] int index = 0;
        (bind(++index, values), ...);
    }
    ~Statement() { sqlite3_finalize(m_s); }
    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    bool step() { return m_s && sqlite3_step(m_s) == SQLITE_ROW; }
    bool run()
    {
        if (!m_s)
            return false;
        const int rc = sqlite3_step(m_s);
        if (rc != SQLITE_DONE && rc != SQLITE_ROW) {
            noteError(sqlite3_db_handle(m_s));
            return false;
        }
        return true;
    }

    // The columns of the row step() stands on.
    QString text(int col) const
    {
        const auto* p = reinterpret_cast<const char*>(sqlite3_column_text(m_s, col));
        return p ? QString::fromUtf8(p, sqlite3_column_bytes(m_s, col)) : QString();
    }
    QJsonDocument json(int col) const { return QJsonDocument::fromJson(text(col).toUtf8()); }
    qint64 integer(int col) const { return sqlite3_column_int64(m_s, col); }
    double real(int col) const { return sqlite3_column_double(m_s, col); }

private:
    void bind(int i, const QString& v)
    {
        const QByteArray u = v.toUtf8();
        sqlite3_bind_text(m_s, i, u.constData(), int(u.size()), SQLITE_TRANSIENT);
    }
    void bind(int i, double v) { sqlite3_bind_double(m_s, i, v); }
    void bind(int i, qint64 v) { sqlite3_bind_int64(m_s, i, v); }
    void bind(int i, int v) { sqlite3_bind_int(m_s, i, v); }

    sqlite3_stmt* m_s = nullptr;
};

QString compactJson(const QJsonDocument& json) { return QString::fromUtf8(json.toJson(QJsonDocument::Compact)); }

bool exec(sqlite3* db, const char* sql)
{
    char* err = nullptr;
    if (sqlite3_exec(db, sql, nullptr, nullptr, &err) != SQLITE_OK) {
        noteError(db, err ? err : "?");
        sqlite3_free(err);
        return false;
    }
    return true;
}

// Runs `body` as one transaction: all of it lands, or none.
template <typename Body>
bool transaction(sqlite3* db, Body&& body)
{
    if (!exec(db, "BEGIN IMMEDIATE"))
        return false;
    if (body() && exec(db, "COMMIT"))
        return true;
    const QString cause = t_lastError;
    exec(db, "ROLLBACK");
    t_lastError = cause;
    return false;
}

// Writes every entry of `list` with `one`, as one transaction.
template <typename List, typename One>
bool writeAll(sqlite3* db, const List& list, One one)
{
    return transaction(db, [&] { return std::all_of(list.begin(), list.end(), [&](const auto& e) { return one(db, e); }); });
}

bool deleteHistory(sqlite3* db, const QString& key) { return Statement(db, "DELETE FROM history WHERE key = ?1", key).run(); }
bool deleteItem(sqlite3* db, const QString& key) { return Statement(db, "DELETE FROM library WHERE key = ?1", key).run(); }
bool deleteSeries(sqlite3* db, const QString& key) { return Statement(db, "DELETE FROM series WHERE item_key = ?1", key).run(); }

// Copies the WAL into the database and cuts it to zero bytes, so deleted
// rows leave no old copies of their pages there. The writes are already
// safe when this fails (another process reading, say): it only logs.
bool emptyWal(sqlite3* db)
{
    if (sqlite3_wal_checkpoint_v2(db, nullptr, SQLITE_CHECKPOINT_TRUNCATE, nullptr, nullptr) != SQLITE_OK)
        qCWarning(lcStorage) << "Could not empty the write-ahead log:" << sqlite3_errmsg(db);
    return true;
}

QString settingToText(const QVariant& v)
{
    return compactJson(QJsonDocument(QJsonArray{QJsonValue::fromVariant(v)}));
}

QVariant settingFromText(const QString& t)
{
    return QJsonDocument::fromJson(t.toUtf8()).array().at(0).toVariant();
}

// A magnet reduced to what names the video: its info hash and file. The
// rest (trackers, which for a private site hold a passkey; peers; the name)
// can change between two links to the same video.
QString stableMagnet(const QString& magnet)
{
    const QUrlQuery query(magnet.mid(magnet.indexOf(QLatin1Char('?')) + 1));
    QString hash, file;
    for (const auto& [key, value] : query.queryItems(QUrl::FullyDecoded)) {
        if (key == QLatin1String("xt") && value.startsWith(QLatin1String("urn:btih:"), Qt::CaseInsensitive) && hash.isEmpty())
            hash = value.mid(9).toLower();
        else if (key == QLatin1String("so") && file.isEmpty())
            file = value;
    }
    if (hash.isEmpty())
        return magnet;
    QString out = QStringLiteral("magnet:?xt=urn:btih:") + hash;
    if (!file.isEmpty())
        out += QStringLiteral("&so=") + file;
    return out;
}

bool isMagnet(const QString& text) { return text.startsWith(QLatin1String("magnet:"), Qt::CaseInsensitive); }

// A magnet as a shareable export keeps it: the stable form when it has a
// BitTorrent v1 hash, otherwise only its xt and so parts. Trackers (which
// may hold a passkey), peers and the name go either way.
QString shareableMagnet(const QString& magnet)
{
    // stableMagnet() hands back its input when it finds no hash (an empty
    // btih counts as none); trackers and all.
    const QString stable = stableMagnet(magnet);
    if (stable != magnet)
        return stable;
    const QUrlQuery query(magnet.mid(magnet.indexOf(QLatin1Char('?')) + 1));
    QUrlQuery kept;
    for (const auto& [key, value] : query.queryItems(QUrl::FullyDecoded))
        if (key == QLatin1String("xt") || key == QLatin1String("so"))
            kept.addQueryItem(key, value);
    return kept.isEmpty() ? QString() : QStringLiteral("magnet:?") + kept.toString(QUrl::FullyEncoded);
}

// A link that may let whoever holds it in: a user:password, a query
// (signed links), a fragment.
bool carriesSecrets(const QUrl& url)
{
    return !url.userInfo().isEmpty() || url.hasQuery() || url.hasFragment();
}

bool isWeb(const QUrl& url)
{
    const QString scheme = url.scheme().toLower();
    return scheme == QLatin1String("http") || scheme == QLatin1String("https");
}

// What a shareable export keeps of a history entry, or nothing.
std::optional<HistoryEntry> shareable(const HistoryEntry& e)
{
    HistoryEntry out = e;
    PlayableSource& s = out.source;
    s.headers.clear();
    s.subtitles.clear();  // add-on subtitle links come back on the next play
    if (carriesSecrets(QUrl(out.poster)))
        out.poster.clear();
    // What the source was opened from: a magnet loses its trackers; a web
    // link with a login or a query (a signed .torrent link) is dropped, and
    // without an add-on to find the video again, so is the entry.
    if (isMagnet(s.origin)) {
        s.origin = shareableMagnet(s.origin);
    } else if (carriesSecrets(QUrl(s.origin))) {
        if (e.adapter.isEmpty())
            return std::nullopt;
        s.origin.clear();
    }
    if (isMagnet(s.url.toString()))
        s.url = QUrl(shareableMagnet(s.url.toString()));
    // Archives and Usenet posts: the plan names web links (often signed) and
    // Usenet logins. The add-on finds the stream again; with none (a local
    // archive) only links to files on this computer are kept.
    if (s.kind == PlayableSource::Kind::Usenet
        || (s.kind == PlayableSource::Kind::Archive && (!e.adapter.isEmpty() || s.origin.contains(QLatin1String("http"))))) {
        if (e.adapter.isEmpty())
            return std::nullopt;
        const QString title = s.title;
        s = PlayableSource();
        s.title = title;
    }
    if (s.kind == PlayableSource::Kind::Http || isWeb(s.url)) {
        if (!e.adapter.isEmpty()) {
            // The add-on finds a stream again from the item's ids; the
            // link itself (often signed or with a login in its path) stays.
            const QString title = s.title;
            s = PlayableSource();
            s.title = title;
        } else if (carriesSecrets(s.url) || !e.source.headers.isEmpty()) {
            return std::nullopt;  // a pasted signed link: nothing to find it again by
        }
    }
    // A link key is rebuilt from what is left of the source. With nothing
    // left (an add-on entry), the add-on's own key names the video.
    if (out.key.startsWith(QLatin1String("url:"))) {
        if (!s.url.isEmpty() || !s.origin.isEmpty())
            out.key = QStringLiteral("url:") + LibraryDatabase::sourceKey(s);
        else if (!e.adapter.isEmpty() && !e.itemId.isEmpty())
            out.key = e.adapter + QLatin1Char(':') + e.itemId + QLatin1Char(':') + e.videoId;
        else
            return std::nullopt;
    }
    return out;
}

// An add-on link is shareable only when it is the bare manifest: anything
// before /manifest.json, or a query, is how add-ons store their settings,
// API keys included.
bool isBareManifest(const QUrl& url)
{
    return isWeb(url) && !carriesSecrets(url) && url.path() == QLatin1String("/manifest.json");
}

// The link schemes an imported source may have.
bool isImportableLink(const QString& text)
{
    if (text.isEmpty() || isMagnet(text))
        return true;
    const QUrl url(text);
    const QString scheme = url.scheme().toLower();
    if (text.startsWith(QLatin1String("cjpack:{")))
        return true;  // an archive or Usenet plan; the player checks it when it opens
    return url.isValid()
        && (isWeb(url) || scheme == QLatin1String("file") || scheme == QLatin1String("torrent")
            || scheme == QLatin1String("cjpack"));
}

QString keyOf(const HistoryEntry& e) { return e.key; }
qint64 timeOf(const HistoryEntry& e) { return e.updatedAt; }
QString keyOf(const LibraryItem& i) { return i.key(); }
qint64 timeOf(const LibraryItem& i) { return i.addedAt; }

// Puts `entry` into `list`, which is newest first, in place of one with its
// key and before those of the same time.
template <typename T>
void placeNewestFirst(QList<T>& list, const T& entry)
{
    list.removeIf([key = keyOf(entry)](const T& e) { return keyOf(e) == key; });
    list.insert(std::find_if(list.begin(), list.end(), [&](const T& e) { return timeOf(e) <= timeOf(entry); }), entry);
}

// The same for every entry of `incoming`, in order. O(list + incoming log
// incoming), where placing them one at a time costs O(list) apiece.
template <typename T>
void mergeNewestFirst(QList<T>& list, const QList<T>& incoming)
{
    QSet<QString> taken;
    QList<T> fresh;  // the last copy of each key, latest inserted first
    for (auto it = incoming.crbegin(); it != incoming.crend(); ++it) {
        const auto known = taken.size();
        taken.insert(keyOf(*it));
        if (taken.size() > known)
            fresh << *it;
    }
    const auto newer = [](const T& a, const T& b) { return timeOf(a) > timeOf(b); };
    // Stable: of the same time, the one inserted last stays first, as it
    // would when inserted one at a time.
    std::stable_sort(fresh.begin(), fresh.end(), newer);
    list.removeIf([&](const T& e) { return taken.contains(keyOf(e)); });
    QList<T> out;
    out.reserve(list.size() + fresh.size());
    std::merge(fresh.cbegin(), fresh.cend(), list.cbegin(), list.cend(), std::back_inserter(out), newer);
    list = std::move(out);
}

bool writeEntry(sqlite3* db, const HistoryEntry& e)
{
    return Statement(db, "INSERT OR REPLACE INTO history(key, adapter, provider, item_id, item_type, item_name, poster,"
                         " video_id, video_title, season, episode, source, position, duration, updated_at, finished)"
                         " VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9,?10,?11,?12,?13,?14,?15,?16)",
                     e.key, e.adapter, e.provider, e.itemId, e.itemType, e.itemName, e.poster, e.videoId, e.videoTitle,
                     e.season, e.episode, compactJson(QJsonDocument(LibraryDatabase::sourceToJson(e.source))),
                     e.position, e.duration, e.updatedAt, int(e.finished))
        .run();
}

bool writeItem(sqlite3* db, const LibraryItem& i)
{
    return Statement(db, "INSERT OR REPLACE INTO library(key, adapter, provider, item_id, type, name, poster,"
                         " release_info, added_at) VALUES(?1,?2,?3,?4,?5,?6,?7,?8,?9)",
                     i.key(), i.adapter, i.provider, i.itemId, i.type, i.name, i.poster, i.releaseInfo, i.addedAt)
        .run();
}

QString seriesEpisodesJson(const QList<SeriesEpisode>& episodes)
{
    QJsonArray out;
    for (const SeriesEpisode& e : episodes)
        out.append(QJsonObject{{"id", e.id}, {"s", e.season}, {"e", e.episode}, {"t", e.title}, {"r", e.released}});
    return compactJson(QJsonDocument(out));
}

QList<SeriesEpisode> seriesEpisodesFromJson(const QString& json)
{
    QList<SeriesEpisode> out;
    for (const QJsonValue& v : QJsonDocument::fromJson(json.toUtf8()).array()) {
        const QJsonObject o = v.toObject();
        out.append({o.value("id").toString(), o.value("s").toInt(), o.value("e").toInt(), o.value("t").toString(),
                    o.value("r").toString()});
    }
    return out;
}

// A series record as the text its row holds, made on the caller's thread:
// the worker writes only these strings (no shared containers cross threads).
struct SeriesRow
{
    QString itemKey, provider, episodes, watched;
    qint64 fetchedAt = 0, updatedAt = 0;
};

SeriesRow seriesRowOf(const SeriesRecord& r)
{
    QStringList watched(r.watched.begin(), r.watched.end());
    watched.sort();  // the same set always writes the same text
    return {r.itemKey, r.provider, seriesEpisodesJson(r.episodes),
            compactJson(QJsonDocument(QJsonArray::fromStringList(watched))),
            r.fetchedAt, r.updatedAt};
}

bool writeSeriesRow(sqlite3* db, const SeriesRow& r)
{
    return Statement(db, "INSERT OR REPLACE INTO series(item_key, provider, fetched_at, updated_at, episodes, watched)"
                         " VALUES(?1,?2,?3,?4,?5,?6)",
                     r.itemKey, r.provider, r.fetchedAt, r.updatedAt, r.episodes, r.watched)
        .run();
}

bool writeAddons(sqlite3* db, const QJsonArray& addons)
{
    if (!exec(db, "DELETE FROM addons"))
        return false;
    int position = 0;
    for (const QJsonValue& v : addons) {
        const QJsonObject o = v.toObject();
        if (!Statement(db, "INSERT OR REPLACE INTO addons(position, transport_url, manifest, disabled) VALUES(?1, ?2, ?3, ?4)",
                       position++, o.value("transportUrl").toString(),
                       compactJson(QJsonDocument(o.value("manifest").toObject())), int(o.value("disabled").toBool()))
                 .run())
            return false;
    }
    return exec(db, "INSERT OR REPLACE INTO meta(key, value) VALUES('stored.addons', '1')");
}

bool writeFolders(sqlite3* db, const QStringList& folders)
{
    if (!exec(db, "DELETE FROM folders"))
        return false;
    int position = 0;
    for (const QString& f : folders)
        if (!Statement(db, "INSERT OR REPLACE INTO folders(position, path) VALUES(?1, ?2)", position++, f).run())
            return false;
    return exec(db, "INSERT OR REPLACE INTO meta(key, value) VALUES('stored.folders', '1')");
}

} // namespace

// --- Worker: one thread that owns the connection ------------------------------

class LibraryDatabase::Worker
{
public:
    explicit Worker(const QString& file)
        : m_file(file)
        , m_thread([this] { loop(); })
    {
    }
    ~Worker()
    {
        {
            std::lock_guard lock(m_mutex);
            m_stop = true;
        }
        m_cv.notify_all();
        m_thread.join();
    }

    void post(std::function<void(sqlite3*)> job)
    {
        {
            std::lock_guard lock(m_mutex);
            m_jobs.push_back(std::move(job));
        }
        m_cv.notify_all();
    }

    // Runs `job` on the worker and waits for it.
    void run(std::function<void(sqlite3*)> job)
    {
        std::promise<void> done;
        post([&](sqlite3* db) {
            job(db);
            done.set_value();
        });
        done.get_future().wait();
    }

private:
    void loop()
    {
        sqlite3* db = nullptr;
        const QByteArray path = m_file.isEmpty() ? QByteArray(":memory:") : QFile::encodeName(m_file);
        if (sqlite3_open_v2(path.constData(), &db, SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_NOMUTEX,
                            nullptr) != SQLITE_OK) {
            qCCritical(lcStorage).noquote() << "Cannot open the database" << m_file << ":" << sqlite3_errmsg(db);
            sqlite3_close(db);
            db = nullptr;
        } else {
            // WAL: a crash or kill loses at most the write in flight, and
            // reads never wait for writes. NORMAL sync is safe with WAL
            // against app crashes, and writes far less than FULL.
            // secure_delete: deleted rows are overwritten with zeros, so a
            // forgotten title is not left readable in free pages.
            exec(db, "PRAGMA journal_mode=WAL; PRAGMA synchronous=NORMAL; PRAGMA foreign_keys=ON;"
                     " PRAGMA secure_delete=ON;");
            sqlite3_busy_timeout(db, 2000);
        }
        for (;;) {
            std::function<void(sqlite3*)> job;
            {
                std::unique_lock lock(m_mutex);
                m_cv.wait(lock, [this] { return m_stop || !m_jobs.empty(); });
                if (m_jobs.empty())
                    break;  // stopping, and every job is done
                job = std::move(m_jobs.front());
                m_jobs.pop_front();
            }
            job(db);
        }
        if (db)
            sqlite3_close(db);
    }

    QString m_file;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    std::deque<std::function<void(sqlite3*)>> m_jobs;
    bool m_stop = false;
    std::thread m_thread;
};

// --- Opening the database ----------------------------------------------------------
// The steps the constructor runs on the worker thread, in order.

namespace {

// Brings an older database file up to kSchemaVersion, one version at a time.
// Returns "" on success, or what went wrong.
QString updateSchema(sqlite3* db)
{
    int version = 0;
    {
        Statement s(db, "PRAGMA user_version");
        if (s.step())
            version = int(s.integer(0));
    }
    if (version > LibraryDatabase::kSchemaVersion)
        return QStringLiteral("The database is from a newer version of the app (schema %1).").arg(version);
    for (int v = version; v < LibraryDatabase::kSchemaVersion; ++v) {
        exec(db, "BEGIN");
        const QByteArray bump = "PRAGMA user_version=" + QByteArray::number(v + 1);
        if (!exec(db, kMigrations[v]) || !exec(db, bump.constData())) {
            exec(db, "ROLLBACK");
            return QStringLiteral("Updating the database to schema %1 failed.").arg(v + 1);
        }
        exec(db, "COMMIT");
        qCInfo(lcStorage) << "Database schema now at version" << v + 1;
    }
    return {};
}

QVariantMap loadSettings(sqlite3* db)
{
    QVariantMap settings;
    Statement s(db, "SELECT key, value FROM settings");
    while (s.step())
        settings.insert(s.text(0), settingFromText(s.text(1)));
    return settings;
}

// Which lists were ever saved ("stored.addons", "stored.folders"). A list
// never saved is left unset, so the app uses its defaults; a list saved
// empty stays empty.
QSet<QString> listsEverSaved(sqlite3* db)
{
    QSet<QString> stored;
    Statement s(db, "SELECT key FROM meta WHERE key LIKE 'stored.%'");
    while (s.step())
        stored.insert(s.text(0));
    return stored;
}

QJsonArray loadAddons(sqlite3* db)
{
    QJsonArray list;
    Statement s(db, "SELECT transport_url, manifest, disabled FROM addons ORDER BY position");
    while (s.step()) {
        QJsonObject entry{{"transportUrl", s.text(0)},
                          {"manifest", s.json(1).object()}};
        if (s.integer(2) != 0)
            entry.insert("disabled", true);
        list.append(entry);
    }
    return list;
}

QStringList loadFolders(sqlite3* db)
{
    QStringList list;
    Statement s(db, "SELECT path FROM folders ORDER BY position");
    while (s.step())
        list << s.text(0);
    return list;
}

QList<HistoryEntry> loadHistory(sqlite3* db)
{
    QList<HistoryEntry> history;
    Statement s(db, "SELECT key, adapter, provider, item_id, item_type, item_name, poster, video_id,"
                    " video_title, season, episode, source, position, duration, updated_at, finished"
                    " FROM history ORDER BY updated_at DESC");
    while (s.step()) {
        HistoryEntry e;
        e.key = s.text(0);
        e.adapter = s.text(1);
        e.provider = s.text(2);
        e.itemId = s.text(3);
        e.itemType = s.text(4);
        e.itemName = s.text(5);
        // Rows saved before posters were checked may hold any link.
        e.poster = links::imageLinkOrEmpty(s.text(6));
        e.videoId = s.text(7);
        e.videoTitle = s.text(8);
        e.season = int(s.integer(9));
        e.episode = int(s.integer(10));
        e.source = LibraryDatabase::sourceFromJson(s.json(11).object());
        e.position = s.real(12);
        e.duration = s.real(13);
        e.updatedAt = s.integer(14);
        e.finished = s.integer(15) != 0;
        history.append(e);
    }
    return history;
}

QHash<QString, SeriesRecord> loadSeries(sqlite3* db)
{
    QHash<QString, SeriesRecord> out;
    Statement s(db, "SELECT item_key, provider, fetched_at, updated_at, episodes, watched FROM series");
    while (s.step()) {
        SeriesRecord r;
        r.itemKey = s.text(0);
        r.provider = s.text(1);
        r.fetchedAt = s.integer(2);
        r.updatedAt = s.integer(3);
        r.episodes = seriesEpisodesFromJson(s.text(4));
        for (const QJsonValue& v : s.json(5).array())
            r.watched.insert(v.toString());
        out.insert(r.itemKey, r);
    }
    return out;
}

QList<LibraryItem> loadLibrary(sqlite3* db)
{
    QList<LibraryItem> library;
    Statement s(db, "SELECT adapter, provider, item_id, type, name, poster, release_info, added_at"
                    " FROM library ORDER BY added_at DESC");
    while (s.step()) {
        LibraryItem i;
        i.adapter = s.text(0);
        i.provider = s.text(1);
        i.itemId = s.text(2);
        i.type = s.text(3);
        i.name = s.text(4);
        i.poster = links::imageLinkOrEmpty(s.text(5));
        i.releaseInfo = s.text(6);
        i.addedAt = s.integer(7);
        library.append(i);
    }
    return library;
}

// Magnet keys used to be the whole link, trackers and all; now they are the
// info hash and file (sourceKey). Moves old rows over, in the file and in
// `history`. Does nothing once every row has the new key.
void moveOldMagnetKeys(sqlite3* db, QList<HistoryEntry>& history)
{
    QList<std::pair<QString, QString>> renames;  // old key, new key
    for (HistoryEntry& e : history) {
        if (!e.key.startsWith(QLatin1String("url:")) || !isMagnet(e.source.origin))
            continue;
        const QString key = QStringLiteral("url:") + LibraryDatabase::sourceKey(e.source);
        if (key != e.key)
            renames.append({std::exchange(e.key, key), key});
    }
    if (renames.isEmpty())
        return;

    const bool moved = transaction(db, [&] {
        // Two old links to one video, or an old link and a new key:
        // the newest row wins, whatever order the renames come in.
        for (const auto& [from, to] : renames) {
            if (!Statement(db, "DELETE FROM history WHERE key = ?1 AND updated_at <="
                               " (SELECT max(updated_at) FROM history WHERE key = ?2)", from, to).run()
                || !Statement(db, "UPDATE OR REPLACE history SET key = ?2 WHERE key = ?1", from, to).run())
                return false;
        }
        return true;
    });
    qCInfo(lcStorage) << "Moved" << renames.size() << "magnet history keys to info hashes" << (moved ? "" : "(failed)");
    // The same in memory: `history` is newest first, so keep the first of each key.
    QHash<QString, bool> seen;
    history.removeIf([&](const HistoryEntry& e) { return std::exchange(seen[e.key], true); });
}

} // namespace

// --- LibraryDatabase ---------------------------------------------------------------------

LibraryDatabase::LibraryDatabase(const QString& file, QObject* parent)
    : QObject(parent)
{
    if (!file.isEmpty())
        QDir().mkpath(QFileInfo(file).absolutePath());
    m_worker = std::make_unique<Worker>(file);

    // Open, update and load the in-memory copy: the one time the caller
    // waits for the database, at start.
    m_worker->run([this](sqlite3* db) {
        if (!db) {
            m_error = QStringLiteral("The database could not be opened.");
            return;
        }
        if (const QString problem = updateSchema(db); !problem.isEmpty()) {
            m_error = problem;
            return;
        }
        m_settings = loadSettings(db);
        const QSet<QString> saved = listsEverSaved(db);
        if (saved.contains(QStringLiteral("stored.addons")))
            m_addons = loadAddons(db);
        if (saved.contains(QStringLiteral("stored.folders")))
            m_folders = loadFolders(db);
        m_history = loadHistory(db);
        m_library = loadLibrary(db);
        m_series = loadSeries(db);
        moveOldMagnetKeys(db, m_history);
        m_open = true;
    });
    if (m_open)
        qCInfo(lcStorage).noquote() << "Database" << (file.isEmpty() ? QStringLiteral("(in memory)") : file) << ":"
                                    << m_history.size() << "history entries," << m_library.size() << "library items";
    else
        qCCritical(lcStorage).noquote() << m_error;
}

LibraryDatabase::~LibraryDatabase()
{
    m_worker.reset();  // runs every pending write, then closes
}

void LibraryDatabase::write(std::function<bool(sqlite3*)> job)
{
    if (!m_open)
        return;
    m_worker->post([this, job = std::move(job)](sqlite3* db) {
        t_lastError.clear();
        if (db && job(db))
            return;
        setWriteError(t_lastError.isEmpty() ? QStringLiteral("no database") : t_lastError);
    });
}

void LibraryDatabase::setWriteError(const QString& cause)
{
    {
        std::lock_guard lock(m_errorMutex);
        m_error = QStringLiteral("Saving to the database failed (%1). Recent changes may be lost when the app closes.").arg(cause);
    }
    qCCritical(lcStorage).noquote() << "Write failed:" << cause;
    QMetaObject::invokeMethod(this, &LibraryDatabase::errorChanged, Qt::QueuedConnection);
}

QString LibraryDatabase::error() const
{
    std::lock_guard lock(m_errorMutex);
    return m_error;
}

void LibraryDatabase::flush()
{
    m_worker->run([](sqlite3*) {});
}

// --- Settings -----------------------------------------------------------------------

QVariant LibraryDatabase::setting(const QString& key, const QVariant& fallback) const
{
    return m_settings.value(key, fallback);
}

void LibraryDatabase::setSetting(const QString& key, const QVariant& value)
{
    if (m_settings.value(key) == value && m_settings.contains(key))
        return;
    m_settings.insert(key, value);
    const QString t = settingToText(value);
    write([key, t](sqlite3* db) {
        return Statement(db, "INSERT OR REPLACE INTO settings(key, value) VALUES(?1, ?2)", key, t).run();
    });
}

// --- Add-ons and folders ----------------------------------------------------------------

void LibraryDatabase::saveAddons(const QJsonArray& addons)
{
    m_addons = addons;
    write([addons](sqlite3* db) { return transaction(db, [&] { return writeAddons(db, addons); }); });
}

void LibraryDatabase::saveFolders(const QStringList& folders)
{
    m_folders = folders;
    write([folders](sqlite3* db) { return transaction(db, [&] { return writeFolders(db, folders); }); });
}

// --- History ----------------------------------------------------------------------------

bool LibraryDatabase::keepsHistory() const { return setting(QStringLiteral("history/keep"), true).toBool(); }

void LibraryDatabase::setKeepsHistory(bool keep)
{
    if (keep != keepsHistory())
        setSetting(QStringLiteral("history/keep"), keep);
}

void LibraryDatabase::record(const HistoryEntry& entry)
{
    if (entry.key.isEmpty() || !keepsHistory())
        return;
    HistoryEntry e = entry;
    if (e.updatedAt == 0)
        e.updatedAt = QDateTime::currentMSecsSinceEpoch();
    placeNewestFirst(m_history, e);
    write([e](sqlite3* db) { return writeEntry(db, e); });
    noteWatched({e});
    trimHistory();
    emit historyChanged();
}

void LibraryDatabase::trimHistory()
{
    if (m_history.size() <= kMaxHistory)
        return;
    const qint64 cutoff = m_history.at(kMaxHistory - 1).updatedAt;
    m_history.resize(kMaxHistory);
    write([cutoff](sqlite3* db) {
        return Statement(db, "DELETE FROM history WHERE key NOT IN"
                      " (SELECT key FROM history ORDER BY updated_at DESC LIMIT ?1) AND updated_at <= ?2",
                         kMaxHistory, cutoff).run();
    });
}

std::optional<HistoryEntry> LibraryDatabase::find(const QString& key) const
{
    for (const HistoryEntry& e : m_history)
        if (e.key == key)
            return e;
    return std::nullopt;
}

std::optional<HistoryEntry> LibraryDatabase::findBySource(const PlayableSource& source) const
{
    const QString key = sourceKey(source);
    for (const HistoryEntry& e : m_history)
        if (sourceKey(e.source) == key)
            return e;
    return std::nullopt;
}

void LibraryDatabase::forget(const QString& itemKey)
{
    if (m_series.remove(itemKey) > 0)
        write([itemKey](sqlite3* db) { return deleteSeries(db, itemKey) && emptyWal(db); });
    QStringList keys;
    m_history.removeIf([&](const HistoryEntry& e) {
        if (e.itemKey() != itemKey)
            return false;
        keys << e.key;
        return true;
    });
    if (!keys.isEmpty())
        write([keys](sqlite3* db) { return writeAll(db, keys, deleteHistory) && emptyWal(db); });
    emit historyChanged();
}

void LibraryDatabase::forgetEntries(const QStringList& keys)
{
    const QSet<QString> gone(keys.begin(), keys.end());
    // Unwatched: out of the series' watched sets too.
    QList<HistoryEntry> unwatched;
    for (const HistoryEntry& e : std::as_const(m_history)) {
        if (gone.contains(e.key)) {
            HistoryEntry u = e;
            u.finished = false;
            unwatched << u;
        }
    }
    // An episode whose history entry the size cap already dropped is only
    // in its series' watched set: found by its key, "<itemKey>:<videoId>".
    for (const SeriesRecord& r : std::as_const(m_series)) {
        const QString prefix = r.itemKey + QLatin1Char(':');
        for (const QString& key : keys) {
            if (!key.startsWith(prefix) || !r.watched.contains(key.mid(prefix.size())))
                continue;
            HistoryEntry u;
            const QStringList parts = r.itemKey.split(QLatin1Char(':'));
            u.adapter = parts.value(0);
            u.itemId = r.itemKey.mid(u.adapter.size() + 1);
            u.videoId = key.mid(prefix.size());
            unwatched << u;
        }
    }
    noteWatched(unwatched);
    const auto removed = m_history.removeIf([&](const HistoryEntry& e) { return gone.contains(e.key); });
    // A series left with nothing watched and no history goes too: the
    // record exists only alongside watch history.
    QStringList emptied;
    for (const HistoryEntry& u : std::as_const(unwatched)) {
        const QString item = u.itemKey();
        const auto r = m_series.constFind(item);
        if (r == m_series.constEnd() || !r->watched.isEmpty() || emptied.contains(item))
            continue;
        if (std::none_of(m_history.begin(), m_history.end(), [&](const HistoryEntry& h) { return h.itemKey() == item; }))
            emptied << item;
    }
    for (const QString& item : std::as_const(emptied))
        m_series.remove(item);
    if (!emptied.isEmpty())
        write([emptied](sqlite3* db) { return writeAll(db, emptied, deleteSeries); });
    if (removed > 0)
        write([keys](sqlite3* db) { return writeAll(db, keys, deleteHistory) && emptyWal(db); });
    if (removed > 0 || !unwatched.isEmpty())
        emit historyChanged();
}

void LibraryDatabase::recordAll(const QList<HistoryEntry>& entries)
{
    if (entries.isEmpty() || !keepsHistory())
        return;
    QList<HistoryEntry> stamped;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    for (HistoryEntry e : entries) {
        if (e.key.isEmpty())
            continue;
        if (e.updatedAt == 0)
            e.updatedAt = now;
        placeNewestFirst(m_history, e);
        stamped << e;
    }
    noteWatched(stamped);
    write([stamped](sqlite3* db) { return writeAll(db, stamped, writeEntry); });
    trimHistory();
    emit historyChanged();
}

void LibraryDatabase::clearHistory()
{
    m_history.clear();
    m_series.clear();
    write([](sqlite3* db) { return exec(db, "DELETE FROM history") && exec(db, "DELETE FROM series") && emptyWal(db); });
    emit historyChanged();
    emit historyCleared();
}

QList<ContinueRow> LibraryDatabase::continueWatching(int limit, const QDate& today) const
{
    // Per show, its newest entry (for the order and the show's details) and
    // its newest entry to resume. The history is newest first.
    QStringList order;
    QHash<QString, const HistoryEntry*> newest;
    QHash<QString, const HistoryEntry*> resumable;
    for (const HistoryEntry& e : m_history) {
        const QString item = e.itemKey();
        if (!newest.contains(item)) {
            newest.insert(item, &e);
            order << item;
        }
        if (!e.finished && e.position >= kMinResumeSeconds && !resumable.contains(item))
            resumable.insert(item, &e);
    }
    QList<ContinueRow> out;
    for (const QString& item : std::as_const(order)) {
        if (out.size() >= limit)
            break;
        if (const HistoryEntry* e = resumable.value(item)) {
            out.append({*e, false});
            continue;
        }
        const auto record = m_series.constFind(item);
        if (record == m_series.constEnd())
            continue;
        const std::optional<SeriesEpisode> next = nextEpisode(*record, today);
        if (!next)
            continue;
        HistoryEntry e = *newest.value(item);
        e.videoId = next->id;
        e.videoTitle = next->title;
        e.season = next->season;
        e.episode = next->episode;
        e.key = e.adapter + QLatin1Char(':') + e.itemId + QLatin1Char(':') + next->id;
        e.source = {};
        e.position = 0;
        e.duration = 0;
        e.finished = false;
        out.append({e, true});
    }
    return out;
}

std::optional<SeriesEpisode> LibraryDatabase::nextEpisode(const SeriesRecord& series, const QDate& today)
{
    QList<SeriesEpisode> regular;
    for (const SeriesEpisode& e : series.episodes)
        if (e.season > 0)
            regular << e;
    std::stable_sort(regular.begin(), regular.end(), [](const SeriesEpisode& a, const SeriesEpisode& b) {
        return std::pair(a.season, a.episode) < std::pair(b.season, b.episode);
    });
    for (const SeriesEpisode& e : std::as_const(regular)) {
        if (series.watched.contains(e.id))
            continue;
        // A date not yet reached: known to be in the future. No date (or
        // one that can't be read) does not say it hasn't aired.
        const QDate released = QDate::fromString(e.released.left(10), Qt::ISODate);
        if (released.isValid() && released > today)
            continue;
        return e;
    }
    return std::nullopt;
}

// --- Series records --------------------------------------------------------------------------

void LibraryDatabase::rememberSeries(const QString& itemKey, const QString& provider, const QList<SeriesEpisode>& episodes)
{
    if (itemKey.isEmpty() || episodes.isEmpty() || !keepsHistory())
        return;
    auto it = m_series.find(itemKey);
    if (it == m_series.end()) {
        // Only for a series the person has watched some of.
        SeriesRecord r;
        r.itemKey = itemKey;
        bool watchedAny = false;
        for (const HistoryEntry& e : std::as_const(m_history)) {
            if (e.itemKey() != itemKey)
                continue;
            watchedAny = true;
            if (e.finished)
                r.watched.insert(e.videoId);
        }
        if (!watchedAny)
            return;
        it = m_series.insert(itemKey, r);
    } else if (it->provider == provider && it->episodes == episodes) {
        return;  // nothing new
    }
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    it->provider = provider;
    it->episodes = episodes;
    it->fetchedAt = now;
    it->updatedAt = now;
    writeSeries(*it);
    trimSeries();
    emit historyChanged();
}

std::optional<SeriesRecord> LibraryDatabase::series(const QString& itemKey) const
{
    const auto it = m_series.constFind(itemKey);
    return it == m_series.constEnd() ? std::nullopt : std::optional<SeriesRecord>(*it);
}

void LibraryDatabase::noteWatched(const QList<HistoryEntry>& entries)
{
    QSet<QString> changed;
    for (const HistoryEntry& e : entries) {
        const auto it = m_series.find(e.itemKey());
        if (it == m_series.end() || e.videoId.isEmpty())
            continue;
        const bool was = it->watched.contains(e.videoId);
        if (e.finished && !was)
            it->watched.insert(e.videoId);
        else if (!e.finished && was)
            it->watched.remove(e.videoId);
        else
            continue;
        it->updatedAt = QDateTime::currentMSecsSinceEpoch();
        changed.insert(it->itemKey);
    }
    for (const QString& key : std::as_const(changed))
        writeSeries(m_series.value(key));
}

void LibraryDatabase::writeSeries(const SeriesRecord& r)
{
    write([row = seriesRowOf(r)](sqlite3* db) { return writeSeriesRow(db, row); });
}

void LibraryDatabase::trimSeries()
{
    if (m_series.size() <= kMaxSeries)
        return;
    QList<const SeriesRecord*> all;
    for (const SeriesRecord& r : std::as_const(m_series))
        all << &r;
    std::sort(all.begin(), all.end(), [](const SeriesRecord* a, const SeriesRecord* b) { return a->updatedAt > b->updatedAt; });
    QStringList gone;
    for (qsizetype i = kMaxSeries; i < all.size(); ++i)
        gone << all[i]->itemKey;
    for (const QString& key : std::as_const(gone))
        m_series.remove(key);
    write([gone](sqlite3* db) { return writeAll(db, gone, deleteSeries); });
}

double LibraryDatabase::resumePosition(const PlayableSource& source) const
{
    const auto e = findBySource(source);
    return e && !e->finished && e->position >= kMinResumeSeconds ? e->position : 0;
}

// --- Library -------------------------------------------------------------------------------

bool LibraryDatabase::inLibrary(const QString& key) const
{
    return std::any_of(m_library.begin(), m_library.end(), [&](const LibraryItem& i) { return i.key() == key; });
}

void LibraryDatabase::addToLibrary(const LibraryItem& item)
{
    if (item.itemId.isEmpty())
        return;
    LibraryItem i = item;
    if (i.addedAt == 0)
        i.addedAt = QDateTime::currentMSecsSinceEpoch();
    placeNewestFirst(m_library, i);
    write([i](sqlite3* db) { return writeItem(db, i); });
    trimLibrary();
    emit libraryChanged();
}

void LibraryDatabase::trimLibrary()
{
    while (m_library.size() > kMaxLibrary) {
        const QString oldest = m_library.takeLast().key();
        write([oldest](sqlite3* db) { return deleteItem(db, oldest); });
    }
}

void LibraryDatabase::removeFromLibrary(const QString& key)
{
    if (m_library.removeIf([&](const LibraryItem& i) { return i.key() == key; }) == 0)
        return;
    write([key](sqlite3* db) { return deleteItem(db, key); });
    emit libraryChanged();
}

// --- Export and import -----------------------------------------------------------------------

QByteArray LibraryDatabase::exportJson(ExportMode mode) const
{
    const bool full = mode == ExportMode::Full;
    QJsonArray history;
    int left = 0;
    for (const HistoryEntry& e : m_history) {
        if (full) {
            history.append(backup::writeWatchHistoryEntry(e));
        } else if (const auto kept = shareable(e)) {
            history.append(backup::writeWatchHistoryEntry(*kept));
        } else {
            ++left;
        }
    }
    QJsonArray library;
    for (const LibraryItem& i : m_library) {
        LibraryItem kept = i;
        if (!full && carriesSecrets(QUrl(kept.poster)))
            kept.poster.clear();
        library.append(backup::writeLibraryItem(kept));
    }
    QJsonArray addons;
    QJsonArray withheld;
    for (const QJsonValue& v : m_addons.value_or(QJsonArray())) {
        const QJsonObject a = v.toObject();
        if (full || isBareManifest(QUrl(a.value("transportUrl").toString()))) {
            addons.append(a);
        } else {
            // Named, so the person importing knows what to set up again.
            const QJsonObject manifest = a.value("manifest").toObject();
            withheld.append(QJsonObject{{"id", manifest.value("id")}, {"name", manifest.value("name")}});
        }
    }
    QJsonObject root{
        {"format", "corporal-jackie-export"},
        {"version", 1},
        {"contents", full ? "full" : "shareable"},
        {"exportedAt", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)},
        {"addons", addons},
        {"folders", QJsonArray::fromStringList(m_folders.value_or(QStringList()))},
        {"library", library},
        {"history", history},
    };
    if (!withheld.isEmpty())
        root.insert("addonsWithSettings", withheld);
    if (left > 0)
        qCInfo(lcStorage) << "Export left out" << left << "history entries played from signed links";
    return QJsonDocument(root).toJson();
}

namespace {

QString damagedEntryMessage(const char* list, qsizetype index)
{
    return QStringLiteral("That export is damaged (entry %1 of \"%2\"). Nothing was imported.")
        .arg(index + 1).arg(QLatin1String(list));
}

// The add-ons and folders an export would add here: the ones not installed
// or listed yet. `error` is set when that part of the file is damaged.
struct ImportedExtras
{
    QJsonArray addons;
    QStringList folders;
    QString error;
};

ImportedExtras newExtras(const QJsonObject& root, const QJsonArray& installed, const QStringList& listed)
{
    ImportedExtras out;
    // Links and folders already here or already taken: a lookup per entry,
    // since the file decides how many entries there are.
    QSet<QString> seenAddons;
    for (const QJsonValue& a : installed)
        seenAddons.insert(a.toObject().value("transportUrl").toString());
    QSet<QString> seenFolders(listed.begin(), listed.end());
    const QJsonArray addonsIn = root.value("addons").toArray();
    for (qsizetype n = 0; n < addonsIn.size(); ++n) {
        const QUrl url(addonsIn.at(n).toObject().value("transportUrl").toString());
        if (!addonsIn.at(n).isObject() || !isWeb(url)) {
            out.error = damagedEntryMessage("addons", n);
            return out;
        }
        if (!seenAddons.contains(url.toString())) {
            seenAddons.insert(addonsIn.at(n).toObject().value("transportUrl").toString());
            out.addons.append(addonsIn.at(n));
        }
    }
    const QJsonArray foldersIn = root.value("folders").toArray();
    for (qsizetype n = 0; n < foldersIn.size(); ++n) {
        if (!foldersIn.at(n).isString()) {
            out.error = damagedEntryMessage("folders", n);
            return out;
        }
        if (const QString f = foldersIn.at(n).toString(); !f.isEmpty() && !seenFolders.contains(f)) {
            seenFolders.insert(f);
            out.folders << f;
        }
    }
    return out;
}

} // namespace

QStringList LibraryDatabase::importExtras(const QByteArray& json) const
{
    const QJsonObject root = QJsonDocument::fromJson(json).object();
    if (root.value("format").toString() != QLatin1String("corporal-jackie-export"))
        return {};
    const ImportedExtras extras = newExtras(root, m_addons.value_or(QJsonArray()), m_folders.value_or(QStringList()));
    if (!extras.error.isEmpty())
        return {};
    QStringList lines;
    for (const QJsonValue& a : extras.addons) {
        const QString url = logging::redactUrl(QUrl(a.toObject().value("transportUrl").toString()));
        const QString name = a.toObject().value("manifest").toObject().value("name").toString();
        lines << (name.isEmpty() ? QStringLiteral("Add-on: %1").arg(url) : QStringLiteral("Add-on: %1 (%2)").arg(name, url));
    }
    for (const QString& f : extras.folders)
        lines << QStringLiteral("Folder: %1").arg(QDir::toNativeSeparators(f));
    return lines;
}

// --- Reading an export file ---------------------------------------------------------
// Each function returns "" when the part is fine, or the sentence to show the
// user. Nothing in the app changes until the whole file has been checked.

namespace {

// Is this a Corporal Jackie export, from a version this one understands,
// whose four lists (if present) really are lists?
QString checkExportShape(const QJsonDocument& doc, const QJsonObject& root)
{
    if (doc.isNull() || root.value("format").toString() != QLatin1String("corporal-jackie-export"))
        return QStringLiteral("That file is not a Corporal Jackie export.");
    if (root.value("version").toInt() > 1)
        return QStringLiteral("That export is from a newer version of the app.");
    for (const char* list : {"history", "library", "addons", "folders"})
        if (root.contains(QLatin1String(list)) && !root.value(QLatin1String(list)).isArray())
            return QStringLiteral("That export is damaged (\"%1\" is not a list).").arg(QLatin1String(list));
    return {};
}

// A history entry the app can safely keep: it has a key, sane numbers, and
// only links it would open itself.
bool isAcceptableHistoryEntry(const HistoryEntry& e)
{
    if (e.key.isEmpty() || !std::isfinite(e.position) || !std::isfinite(e.duration))
        return false;
    if (e.position < 0 || e.duration < 0 || e.updatedAt < 0)
        return false;
    if (!isImportableLink(e.source.url.toString()) || !isImportableLink(e.source.origin))
        return false;
    for (const SubtitleSource& sub : e.source.subtitles)
        if (!sub.url.isLocalFile() && !isWeb(sub.url))
            return false;
    return true;
}

// A video or subtitle on another computer's share. Playing it would send the
// user's Windows sign-in to that server.
bool isOnNetworkShare(const HistoryEntry& e)
{
    if (links::isNetworkPath(e.source.url.toString()) || links::isNetworkPath(e.source.origin))
        return true;
    return std::any_of(e.source.subtitles.begin(), e.source.subtitles.end(),
                       [](const SubtitleSource& sub) { return links::isNetworkPath(sub.url.toString()); });
}

// The history entries in the file that are new here (or newer than ours).
// `mine` maps each key already here to its time, so each imported entry
// costs one lookup instead of a scan of the whole history.
QString readNewHistory(const QJsonArray& in, const QHash<QString, qint64>& mine, QList<HistoryEntry>* out)
{
    for (qsizetype n = 0; n < in.size(); ++n) {
        if (!in.at(n).isObject())
            return damagedEntryMessage("history", n);
        const HistoryEntry e = backup::readWatchHistoryEntry(in.at(n).toObject());
        if (!isAcceptableHistoryEntry(e))
            return damagedEntryMessage("history", n);
        // Left out, not an error, so the rest of a file from a NAS user still imports.
        if (isOnNetworkShare(e))
            continue;
        if (const auto it = mine.constFind(e.key); it == mine.cend() || *it < e.updatedAt)
            out->append(e);
    }
    return {};
}

// The library items in the file that are not in the library yet.
QString readNewLibraryItems(const QJsonArray& in, const QSet<QString>& haveKeys, QList<LibraryItem>* out)
{
    for (qsizetype n = 0; n < in.size(); ++n) {
        if (!in.at(n).isObject())
            return damagedEntryMessage("library", n);
        const LibraryItem item = backup::readLibraryItem(in.at(n).toObject());
        if (item.itemId.isEmpty() || item.addedAt < 0)
            return damagedEntryMessage("library", n);
        if (!haveKeys.contains(item.key()))
            out->append(item);
    }
    return {};
}

} // namespace

// Adds what an export file holds that is not here yet. All or nothing: a
// damaged file changes nothing. Returns "" or the sentence to show.
QString LibraryDatabase::importJson(const QByteArray& json, ImportExtras extrasWanted)
{
    // 1. Read and check all of it. Nothing changes unless the whole file is good.
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json, &parseError);
    const QJsonObject root = doc.object();
    if (const QString problem = checkExportShape(doc, root); !problem.isEmpty())
        return problem;

    QHash<QString, qint64> mine;  // key -> time, of what is here
    for (const HistoryEntry& h : std::as_const(m_history))
        if (!mine.contains(h.key))
            mine.insert(h.key, h.updatedAt);
    QSet<QString> libraryKeys;
    for (const LibraryItem& i : std::as_const(m_library))
        libraryKeys.insert(i.key());

    QList<HistoryEntry> newHistory;
    if (const QString problem = readNewHistory(root.value("history").toArray(), mine, &newHistory); !problem.isEmpty())
        return problem;
    QList<LibraryItem> newItems;
    if (const QString problem = readNewLibraryItems(root.value("library").toArray(), libraryKeys, &newItems);
        !problem.isEmpty())
        return problem;
    // Add-ons and folders only with the user's yes (see the header).
    const ImportedExtras extras = newExtras(root, m_addons.value_or(QJsonArray()), m_folders.value_or(QStringList()));
    if (!extras.error.isEmpty())
        return extras.error;
    const bool include = extrasWanted == ImportExtras::Include;
    const bool addonsAdded = include && !extras.addons.isEmpty();
    const bool foldersAdded = include && !extras.folders.isEmpty();
    QJsonArray addons = m_addons.value_or(QJsonArray());
    for (const QJsonValue& a : extras.addons)
        addons.append(a);
    const QStringList folders = m_folders.value_or(QStringList()) + extras.folders;
    if (newHistory.isEmpty() && newItems.isEmpty() && !addonsAdded && !foldersAdded)
        return {};
    if (!m_open)
        return QStringLiteral("The database is not open. Nothing was imported.");

    // 2. Write it as one transaction, and wait to hear that it landed.
    for (LibraryItem& i : newItems)
        if (i.addedAt == 0)
            i.addedAt = QDateTime::currentMSecsSinceEpoch();
    bool saved = false;
    QString cause;
    m_worker->run([&](sqlite3* db) {
        t_lastError.clear();
        saved = db && transaction(db, [&] {
            for (const HistoryEntry& e : newHistory)
                if (!writeEntry(db, e))
                    return false;
            for (const LibraryItem& i : newItems)
                if (!writeItem(db, i))
                    return false;
            return (!addonsAdded || writeAddons(db, addons)) && (!foldersAdded || writeFolders(db, folders));
        });
        cause = t_lastError;
    });
    if (!saved) {
        qCWarning(lcStorage).noquote() << "Import not saved:" << cause;
        return QStringLiteral("The import could not be saved (%1). Nothing was imported.").arg(cause);
    }

    // 3. Only now the in-memory copy, and the signals.
    mergeNewestFirst(m_history, newHistory);
    noteWatched(newHistory);
    mergeNewestFirst(m_library, newItems);
    trimHistory();
    trimLibrary();
    if (!newHistory.isEmpty())
        emit historyChanged();
    if (!newItems.isEmpty())
        emit libraryChanged();
    if (addonsAdded) {
        m_addons = addons;
        emit addonsImported();
    }
    if (foldersAdded) {
        m_folders = folders;
        emit foldersImported();
    }
    qCInfo(lcStorage) << "Imported" << newHistory.size() << "history entries," << newItems.size() << "library items"
                      << (addonsAdded ? "and add-ons" : "") << (foldersAdded ? "and folders" : "");
    return {};
}

// --- Playable sources as JSON --------------------------------------------------------------------

QString LibraryDatabase::sourceKey(const PlayableSource& source)
{
    const QString opened = source.origin.isEmpty() ? source.url.toString() : source.origin;
    if (!isMagnet(opened))
        return opened;
    // Without a v1 hash (a v2-only magnet), the xt and so parts still name
    // the video; the trackers, which may hold a passkey, never key it.
    const QString reduced = shareableMagnet(opened);
    return reduced.isEmpty() ? opened : reduced;
}

} // namespace cj
