#pragma once
// Videos in the user's own folders, as a source adapter: two catalogs
// (movies, shows), details with episodes, and one stream per file with the
// subtitle files found next to it. Folders are scanned on a pool thread and
// watched, so new files show up without a restart.
//
// The download folder (Settings > Downloads) is scanned too, as two lists of
// its own, "Downloaded · Movies" and "Downloaded · Shows". It is not one of
// the person's folders: it follows the setting and can't be removed here.

#include "LocalNames.h"
#include "Mailbox.h"
#include "SourceAdapter.h"

#include <QDateTime>
#include <QHash>
#include <QFileSystemWatcher>
#include <QTimer>

#include <atomic>
#include <optional>
#include <memory>

namespace cj {

struct LocalVideo
{
    QString path;
    qint64 size = 0;
    QDateTime modified;
    local::ParsedName parsed;
};

class LocalLibrary : public SourceAdapter
{
    Q_OBJECT

public:
    static constexpr int kMaxFiles = 50000;       // per scan, over all folders
    static constexpr int kMaxDepth = 8;
    static constexpr int kMaxWatchedDirs = 2000;  // inotify and kqueue have limits
    static constexpr int kPageSize = 100;

    // storeFile: a JSON file the folder list is kept in. Empty: no file; the
    // app keeps the list in its database through folders(), restoreFolders()
    // and foldersChanged.
    explicit LocalLibrary(const QString& storeFile = {}, QObject* parent = nullptr);
    ~LocalLibrary() override;

    QString id() const override { return QStringLiteral("local"); }
    bool idsArePrivate() const override { return true; }  // ids are file paths
    QString name() const override { return QStringLiteral("This computer"); }

    QList<CatalogRef> catalogs() const override;
    void fetchCatalog(const CatalogRef& catalog, const QString& search, int skip, CatalogDone done) override;
    void fetchMeta(const MetaPreview& item, MetaDone done) override;
    void fetchStreams(const QString& type, const QString& videoId, StreamsPart part,
                      std::function<void()> finished) override;

    QStringList folders() const { return m_folders; }
    // The download folder; "" = none. Rescans when it changes.
    void setDownloadFolder(const QString& path);
    QString downloadFolder() const { return m_downloadFolder; }
    // Videos found in the download folder.
    int downloadedCount() const { return int(m_downloadedMovies.size() + m_downloadedEpisodes); }
    bool addFolder(const QString& path);
    bool removeFolder(const QString& path);
    // Replaces the folder list with a stored one and scans it.
    void restoreFolders(const QStringList& folders);
    void rescan();

    bool scanning() const { return m_scanning; }
    QList<LocalVideo> videos() const { return m_videos; }
    // Every video found, for the Local page: [{path, title, detail, file,
    // downloaded}], by title, then season and episode.
    QVariantList videoList() const;
    // What plays a found video, with the subtitle files next to it; nothing
    // for a path the scan did not find (a path is not a way to open any file).
    std::optional<PlayableSource> sourceFor(const QString& path) const;

    // Changes on disk are picked up after this quiet time.
    void setRescanDelay(int ms) { m_rescanTimer.setInterval(ms); }

signals:
    void foldersChanged();
    void scanningChanged();
    void libraryChanged();

private:
    struct ScanResult
    {
        QList<LocalVideo> videos;
        QStringList dirs;
        bool truncated = false;
        quint64 generation = 0;
        // Built once per scan, on the scan's thread, so a page of a catalog
        // is a slice and not a sort of every video. Indexes into `videos`
        // only (4 bytes a video): a page's entries are made when asked for.
        QList<int> movies;                      // sorted by name
        QList<int> shows;                       // first video of each series, sorted by name
        QHash<QString, QList<int>> showVideos;  // series key -> its videos, in scan order
        QList<int> byPath;                      // sorted by path
        // The same, for the videos in the download folder.
        QList<int> downloadedMovies;
        QList<int> downloadedShows;
        int downloadedEpisodes = 0;
    };
    static ScanResult scan(const QStringList& folders, const std::shared_ptr<std::atomic<bool>>& cancel);
    // `downloads`: the download folder ("" for none); `folders`: the person's.
    static void buildIndex(ScanResult& result, const QStringList& folders, const QString& downloads);
    MetaPreview previewOf(int video) const;
    void applyScan(ScanResult result);
    void save() const;
    static QString seriesKey(const QString& title);

    QString m_storeFile;
    QStringList m_folders;
    QString m_downloadFolder;
    QList<int> m_downloadedMovies;
    QList<int> m_downloadedShows;
    int m_downloadedEpisodes = 0;
    QList<LocalVideo> m_videos;
    QList<int> m_movies;
    QList<int> m_shows;
    QHash<QString, QList<int>> m_showVideos;
    QList<int> m_byPath;
    bool m_scanning = false;
    quint64 m_generation = 0;
    std::shared_ptr<std::atomic<bool>> m_cancel;
    QFileSystemWatcher m_watcher;
    QTimer m_rescanTimer;
    Mailbox m_mailbox;
};

} // namespace cj
