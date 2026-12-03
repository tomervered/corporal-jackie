#pragma once
// The app's database: settings, installed add-ons, local folders, the
// library and watch history, in one SQLite file. See src/storage/README.md.
//
// Every query runs on a worker thread. The UI thread reads from an in-memory
// copy that is loaded once at start and kept up to date by each change, so a
// read never waits on the disk and nothing polls; changes are written behind
// in order. Signals say when something changed.

#include "PlaybackTypes.h"

#include <QJsonArray>
#include <QDate>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QVariant>

#include <functional>
#include <memory>
#include <mutex>
#include <optional>

struct sqlite3;

namespace cj {

// Where the user got to in one video. `key` is "<adapter>:<item>:<video>" for
// items from a source adapter, or "url:" + LibraryDatabase::sourceKey() for anything
// opened directly (a file, a link, a magnet).
struct HistoryEntry
{
    QString key;
    QString adapter;      // "stremio", "local", or "" for a direct open
    QString provider;
    QString itemId;       // the show or movie; equal for every episode of a show
    QString itemType;     // "movie", "series", ...
    QString itemName;
    QString poster;
    QString videoId;      // the episode, or the movie's own id
    QString videoTitle;
    int season = 0;
    int episode = 0;
    PlayableSource source;  // what played, to play it again
    double position = 0;    // seconds
    double duration = 0;
    qint64 updatedAt = 0;   // ms since the epoch
    bool finished = false;  // watched to (nearly) the end

    // One row per show or movie in Continue Watching.
    QString itemKey() const { return adapter.isEmpty() ? key : adapter + QLatin1Char(':') + itemId; }
};

// One episode of a series, as the add-on behind its details page listed it.
struct SeriesEpisode
{
    QString id;
    int season = 0;      // 0: a special
    int episode = 0;
    QString title;
    QString released;    // "YYYY-MM-DD", or "" when the add-on gave no date

    bool operator==(const SeriesEpisode&) const = default;
};

// A series the person has watch history for: its episode list (kept so
// Continue Watching can show the next episode without asking the add-on
// again) and which episodes are watched. The watched set is part of the
// watch history: it keeps completions that the history's size cap has
// dropped, and goes with Clear history and Forget.
struct SeriesRecord
{
    QString itemKey;     // as HistoryEntry::itemKey()
    QString provider;    // the add-on the list came from
    qint64 fetchedAt = 0;  // when this list was taken (ms since the epoch)
    qint64 updatedAt = 0;  // last change to the list or the watched set
    QList<SeriesEpisode> episodes;
    QSet<QString> watched;  // episode ids
};

// A row of Continue Watching: an episode or movie to resume (its history
// entry), or a series' next episode (`upNext`: an entry made from the
// show's newest one, naming that episode, with no position or source).
struct ContinueRow
{
    HistoryEntry entry;
    bool upNext = false;
};

// An item the user saved to their library.
struct LibraryItem
{
    QString adapter;
    QString provider;
    QString itemId;
    QString type;
    QString name;
    QString poster;
    QString releaseInfo;
    qint64 addedAt = 0;

    QString key() const { return adapter + QLatin1Char(':') + itemId; }
};

class LibraryDatabase : public QObject
{
    Q_OBJECT

public:
    static constexpr int kSchemaVersion = 3;
    static constexpr int kMaxHistory = 2000;   // oldest entries go first
    static constexpr int kMaxLibrary = 5000;
    static constexpr int kMaxSeries = 500;     // series records; the least recently changed go first
    static constexpr double kMinResumeSeconds = 30;  // earlier than this starts from the beginning

    // Opens (or creates and migrates) the database and loads the in-memory
    // copy; returns once that is done. With an empty path, an in-memory
    // database (for tests).
    explicit LibraryDatabase(const QString& file, QObject* parent = nullptr);
    ~LibraryDatabase() override;  // waits for pending writes

    bool isOpen() const { return m_open; }
    // Why the database could not be opened, or why the last write failed,
    // in words; empty when all is well. errorChanged() says when it changes.
    // A failed write leaves the in-memory copy ahead of the file.
    QString error() const;

    // --- Settings ---------------------------------------------------------------
    QVariant setting(const QString& key, const QVariant& fallback = {}) const;
    void setSetting(const QString& key, const QVariant& value);

    // --- Add-ons and folders: stored as the source adapters hand them over -------
    // nullopt until the first save: a fresh install, so the caller seeds defaults.
    std::optional<QJsonArray> addons() const { return m_addons; }
    void saveAddons(const QJsonArray& addons);
    std::optional<QStringList> folders() const { return m_folders; }
    void saveFolders(const QStringList& folders);

    // --- Watch history -----------------------------------------------------------
    QList<HistoryEntry> history() const { return m_history; }  // newest first
    void record(const HistoryEntry& entry);  // adds or updates by key; nothing when history is off
    // Off: nothing new is recorded. What is already saved stays until it is
    // cleared. Saved as the setting "history/keep".
    bool keepsHistory() const;
    void setKeepsHistory(bool keep);
    std::optional<HistoryEntry> find(const QString& key) const;
    std::optional<HistoryEntry> findBySource(const PlayableSource& source) const;
    // Both overwrite the deleted rows (secure_delete) and empty the WAL, so
    // the entries do not linger in the database files.
    void forget(const QString& itemKey);     // every entry of one show or movie
    // Several entries by their keys (an episode or a movie marked unwatched).
    void forgetEntries(const QStringList& keys);
    // Several entries in one write and one historyChanged (a season marked watched).
    void recordAll(const QList<HistoryEntry>& entries);
    void clearHistory();
    // One row per show or movie, ordered by its newest history entry:
    //  - the newest unfinished entry past kMinResumeSeconds, to resume;
    //  - otherwise, for a series with a record, the first episode in season
    //    and episode order that is a regular one (not a special), not
    //    watched, and released by `today` (no date counts as released, as
    //    on the details page). None: the series is not shown.
    QList<ContinueRow> continueWatching(int limit = 20, const QDate& today = QDate::currentDate()) const;
    // The next episode of a series by the rule above, or nullopt.
    static std::optional<SeriesEpisode> nextEpisode(const SeriesRecord& series, const QDate& today);

    // --- Series records (the episode lists behind Continue Watching) --------------
    // Keeps a series' episode list from its add-on, when the person has
    // watch history for it (browsing alone stores nothing) and history is
    // on. A new record's watched set starts from the finished entries in
    // the history. Unchanged lists are not written again.
    void rememberSeries(const QString& itemKey, const QString& provider, const QList<SeriesEpisode>& episodes);
    std::optional<SeriesRecord> series(const QString& itemKey) const;
    QList<SeriesRecord> allSeries() const { return m_series.values(); }
    // Where to start a source: its saved position, or 0 if new or finished.
    double resumePosition(const PlayableSource& source) const;

    // --- Library -----------------------------------------------------------------
    QList<LibraryItem> library() const { return m_library; }  // newest first
    bool inLibrary(const QString& key) const;
    void addToLibrary(const LibraryItem& item);
    void removeFromLibrary(const QString& key);

    // --- Export and import: library, history, add-ons and folders -----------------
    // Shareable (the default) leaves out what lets someone else in: request
    // headers, signed and add-on stream links (history keeps the item's ids,
    // and playing it again asks the add-on for a stream), tracker passkeys in
    // magnets, and add-ons whose link holds settings (named under
    // "addonsWithSettings", to set up again). Full keeps everything, for a
    // private backup.
    enum class ExportMode { Shareable, Full };
    QByteArray exportJson(ExportMode mode = ExportMode::Shareable) const;
    // Merges: newer history wins, library items are added, and with
    // ImportExtras::Include folders and add-ons not installed yet are added
    // too. Checks the whole file first, then writes it in one transaction and
    // waits for it: either all of it is saved, or nothing changes. Returns an
    // error in words, or empty.
    //
    // An export may come from someone else (the default export is meant to
    // be shared), so its add-ons and folders are added only when the user
    // said yes to the list importExtras() gives (security review 2026-11-15:
    // an add-on decides what plays, and a folder can be a network share).
    // History entries that would play from another computer's share
    // (\\server\share, file://server/...) are left out.
    enum class ImportExtras { Skip, Include };
    QString importJson(const QByteArray& json, ImportExtras extras = ImportExtras::Skip);
    // The add-ons and folders importJson(json, Include) would add, one line
    // each ("Add-on: Torrentio (https://...)", "Folder: D:\\Videos"), for the
    // user to approve. Empty when there are none or the file is not an export.
    QStringList importExtras(const QByteArray& json) const;

    // Waits until every write so far is on disk (tests, shutdown).
    void flush();

    // What identifies a source across runs: what it was opened from (a
    // magnet link, say) when that was resolved to a local stream URL, which
    // changes from run to run; otherwise its URL. A magnet counts by its info
    // hash and file only.
    static QString sourceKey(const PlayableSource& source);
    static QJsonObject sourceToJson(const PlayableSource& source);
    static PlayableSource sourceFromJson(const QJsonObject& json);

signals:
    void historyChanged();
    void libraryChanged();
    void addonsImported();   // import added add-ons or folders: adapters reload
    void foldersImported();
    void errorChanged();

private:
    class Worker;
    // Queues a change; `job` returns false when it failed, and error() says why.
    void write(std::function<bool(sqlite3*)> job);
    void setWriteError(const QString& cause);
    void trimHistory();
    void trimLibrary();
    void keepInMemory(const HistoryEntry& e);
    void keepInMemory(const LibraryItem& i);
    // Brings the watched sets in line with these history entries (their
    // series' records only), and writes the records that changed.
    void noteWatched(const QList<HistoryEntry>& entries);
    void writeSeries(const SeriesRecord& r);
    void trimSeries();

    std::unique_ptr<Worker> m_worker;
    bool m_open = false;
    mutable std::mutex m_errorMutex;  // the worker sets m_error too
    QString m_error;
    QVariantMap m_settings;
    std::optional<QJsonArray> m_addons;
    std::optional<QStringList> m_folders;
    QList<HistoryEntry> m_history;
    QList<LibraryItem> m_library;
    QHash<QString, SeriesRecord> m_series;  // by itemKey
};

} // namespace cj
