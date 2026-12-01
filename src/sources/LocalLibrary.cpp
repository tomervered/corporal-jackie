#include "LocalLibrary.h"

#include "Logging.h"
#include "StreamRanking.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSet>

#include <algorithm>
#include <numeric>

namespace cj {
namespace {

const QString kMoviePrefix = QStringLiteral("local:");
const QString kSeriesPrefix = QStringLiteral("localseries:");
const QRegularExpression kSampleName(QStringLiteral(R"(\b(sample|trailer)\b)"), QRegularExpression::CaseInsensitiveOption);

QString clean(const QString& path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

bool insideFolder(const QString& path, const QString& folder)
{
    return path == folder || path.startsWith(folder.endsWith(QLatin1Char('/')) ? folder : folder + QLatin1Char('/'));
}

QString displayTitle(const local::ParsedName& p)
{
    return p.year > 0 ? QStringLiteral("%1 (%2)").arg(p.title).arg(p.year) : p.title;
}

} // namespace

LocalLibrary::LocalLibrary(const QString& storeFile, QObject* parent)
    : SourceAdapter(parent)
    , m_storeFile(storeFile)
{
    m_rescanTimer.setSingleShot(true);
    m_rescanTimer.setInterval(2000);
    connect(&m_rescanTimer, &QTimer::timeout, this, &LocalLibrary::rescan);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, [this] { m_rescanTimer.start(); });

    QFile file(m_storeFile);
    if (!m_storeFile.isEmpty() && file.open(QIODevice::ReadOnly)) {
        for (const QJsonValue& v : QJsonDocument::fromJson(file.read(1024 * 1024)).object().value("folders").toArray())
            if (const QString f = v.toString(); !f.isEmpty() && !m_folders.contains(f))
                m_folders << f;
    }
    if (!m_folders.isEmpty())
        rescan();
}

void LocalLibrary::restoreFolders(const QStringList& folders)
{
    m_folders.clear();
    for (const QString& f : folders)
        if (!f.isEmpty() && !m_folders.contains(f))
            m_folders << f;
    save();
    emit foldersChanged();
    rescan();
}

LocalLibrary::~LocalLibrary()
{
    if (m_cancel)
        *m_cancel = true;
}

void LocalLibrary::save() const
{
    if (m_storeFile.isEmpty())
        return;
    QDir().mkpath(QFileInfo(m_storeFile).absolutePath());
    QSaveFile file(m_storeFile);
    if (!file.open(QIODevice::WriteOnly)
        || file.write(QJsonDocument(QJsonObject{{"version", 1}, {"folders", QJsonArray::fromStringList(m_folders)}}).toJson()) < 0
        || !file.commit())
        qCWarning(lcSources).noquote() << "Could not save" << m_storeFile << file.errorString();
}

bool LocalLibrary::addFolder(const QString& path)
{
    const QString folder = clean(path);
    if (folder.isEmpty() || !QFileInfo(folder).isDir())
        return false;
    for (const QString& f : std::as_const(m_folders))
        if (insideFolder(folder, f))
            return false;  // already covered
    // A parent replaces the folders inside it.
    m_folders.erase(std::remove_if(m_folders.begin(), m_folders.end(),
                                   [&](const QString& f) { return insideFolder(f, folder); }),
                    m_folders.end());
    m_folders << folder;
    save();
    emit foldersChanged();
    rescan();
    return true;
}

void LocalLibrary::setDownloadFolder(const QString& path)
{
    const QString folder = path.isEmpty() ? QString() : clean(path);
    if (folder == m_downloadFolder)
        return;
    m_downloadFolder = folder;
    emit foldersChanged();
    rescan();
}

bool LocalLibrary::removeFolder(const QString& path)
{
    if (!m_folders.removeOne(path) && !m_folders.removeOne(clean(path)))
        return false;
    save();
    emit foldersChanged();
    rescan();
    return true;
}

void LocalLibrary::rescan()
{
    m_rescanTimer.stop();
    if (m_cancel)
        *m_cancel = true;  // a newer scan replaces one still running
    m_cancel = std::make_shared<std::atomic<bool>>(false);
    const quint64 generation = ++m_generation;
    if (!m_scanning) {
        m_scanning = true;
        emit scanningChanged();
    }
    // The download folder too, unless one of the person's folders holds it
    // already (scanning it twice would list its videos twice).
    const QStringList folders = m_folders;
    const QString downloads = m_downloadFolder;
    QStringList scanned = folders;
    if (!downloads.isEmpty() && QFileInfo(downloads).isDir()
        && std::none_of(folders.begin(), folders.end(), [&](const QString& f) { return insideFolder(downloads, f); }))
        scanned << downloads;
    auto cancel = m_cancel;
    m_mailbox.run(
        this,
        [scanned, folders, downloads, cancel, generation] {
            ScanResult r = scan(scanned, cancel);
            if (!*cancel)
                buildIndex(r, folders, downloads);
            r.generation = generation;
            return r;
        },
        [this](ScanResult r) { applyScan(std::move(r)); });
}

LocalLibrary::ScanResult LocalLibrary::scan(const QStringList& folders, const std::shared_ptr<std::atomic<bool>>& cancel)
{
    ScanResult r;
    QSet<QString> seen;   // a person's folder inside the download folder: each video once
    for (const QString& folder : folders) {
        r.dirs << folder;
        QDirIterator it(folder, QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable,
                        QDirIterator::Subdirectories);  // no symlinks followed: no loops
        const int baseDepth = int(folder.count(QLatin1Char('/')));
        while (it.hasNext()) {
            if (*cancel)
                return r;
            it.next();
            const QFileInfo info = it.fileInfo();
            // Nothing inside hidden folders either (".git", ".Trash").
            if (info.filePath().mid(folder.size()).contains(QLatin1String("/.")))
                continue;
            if (info.isDir()) {
                if (info.filePath().count(QLatin1Char('/')) - baseDepth <= kMaxDepth && r.dirs.size() < kMaxWatchedDirs)
                    r.dirs << info.filePath();
                continue;
            }
            if (!local::isVideoFile(info.fileName()))
                continue;
            if (info.filePath().count(QLatin1Char('/')) - baseDepth > kMaxDepth + 1)
                continue;
            // Samples and trailers that ship with releases are not the video.
            if (info.size() < 50 * 1024 * 1024
                && info.completeBaseName().contains(kSampleName))
                continue;
            if (seen.contains(info.absoluteFilePath()))
                continue;
            seen.insert(info.absoluteFilePath());
            LocalVideo v;
            v.path = info.absoluteFilePath();
            v.size = info.size();
            v.modified = info.lastModified();
            v.parsed = local::parseVideoPath(v.path);
            r.videos << v;
            if (r.videos.size() >= kMaxFiles) {
                r.truncated = true;
                return r;
            }
        }
    }
    return r;
}

void LocalLibrary::applyScan(ScanResult r)
{
    if (r.generation != m_generation)
        return;  // a newer scan is on its way
    m_videos = std::move(r.videos);
    m_movies = std::move(r.movies);
    m_shows = std::move(r.shows);
    m_showVideos = std::move(r.showVideos);
    m_byPath = std::move(r.byPath);
    m_downloadedMovies = std::move(r.downloadedMovies);
    m_downloadedShows = std::move(r.downloadedShows);
    m_downloadedEpisodes = r.downloadedEpisodes;
    if (r.truncated)
        qCWarning(lcSources) << "Local scan stopped at" << kMaxFiles << "videos";
    qCInfo(lcSources) << "Local scan found" << m_videos.size() << "videos in" << m_folders.size() << "folders";

    // Watch the folders that exist now, and nothing else.
    const QStringList watched = m_watcher.directories();
    if (!watched.isEmpty())
        m_watcher.removePaths(watched);
    if (!r.dirs.isEmpty())
        m_watcher.addPaths(r.dirs);

    m_scanning = false;
    emit scanningChanged();
    emit libraryChanged();
    emit catalogsChanged();
}

QString LocalLibrary::seriesKey(const QString& title)
{
    // Built once: this runs for every video of a scan, and on every entry of a page.
    static const QRegularExpression notWord(QStringLiteral("[^\\w]"));
    return title.toCaseFolded().remove(notWord);
}

QList<CatalogRef> LocalLibrary::catalogs() const
{
    QList<CatalogRef> out;
    CatalogRef movies;
    movies.adapter = id();
    movies.id = QStringLiteral("movies");
    movies.type = QStringLiteral("movie");
    movies.name = QStringLiteral("This computer · Movies");
    movies.searchable = true;
    CatalogRef shows = movies;
    shows.id = QStringLiteral("series");
    shows.type = QStringLiteral("series");
    shows.name = QStringLiteral("This computer · Shows");
    if (!m_folders.isEmpty())
        out << movies << shows;
    // What was downloaded, while there is something.
    if (!m_downloadedMovies.isEmpty()) {
        CatalogRef downloaded = movies;
        downloaded.provider = QStringLiteral("downloaded");
        downloaded.id = QStringLiteral("downloaded-movies");
        downloaded.name = QStringLiteral("Downloaded · Movies");
        out << downloaded;
    }
    if (!m_downloadedShows.isEmpty()) {
        CatalogRef downloaded = shows;
        downloaded.provider = QStringLiteral("downloaded");
        downloaded.id = QStringLiteral("downloaded-series");
        downloaded.name = QStringLiteral("Downloaded · Shows");
        out << downloaded;
    }
    return out;
}

// The catalog lists of a scan: movies, and the first video of each show,
// each sorted by name, and every video by path. Before, every page built and
// sorted the catalog from all the videos on the UI thread.
void LocalLibrary::buildIndex(ScanResult& r, const QStringList& folders, const QString& downloads)
{
    QSet<QString> downloadedShows;
    for (int i = 0; i < r.videos.size(); ++i) {
        const LocalVideo& v = r.videos[i];
        r.byPath << i;
        const bool mine = std::any_of(folders.begin(), folders.end(), [&](const QString& f) { return insideFolder(v.path, f); });
        const bool downloaded = !downloads.isEmpty() && insideFolder(v.path, downloads);
        if (!v.parsed.isEpisode()) {
            if (mine)
                r.movies << i;
            if (downloaded)
                r.downloadedMovies << i;
            continue;
        }
        const QString key = seriesKey(v.parsed.title);
        QList<int>& episodes = r.showVideos[key];
        if (mine && std::none_of(episodes.begin(), episodes.end(), [&](int e) {
                return std::any_of(folders.begin(), folders.end(), [&](const QString& f) { return insideFolder(r.videos[e].path, f); });
            }))
            r.shows << i;
        if (downloaded) {
            ++r.downloadedEpisodes;
            if (!downloadedShows.contains(key)) {
                downloadedShows.insert(key);
                r.downloadedShows << i;
            }
        }
        episodes << i;
    }
    const QList<LocalVideo>& videos = r.videos;
    const auto byName = [&](int a, int b) {
        return QString::localeAwareCompare(videos[a].parsed.title, videos[b].parsed.title) < 0;
    };
    std::stable_sort(r.movies.begin(), r.movies.end(), byName);
    std::stable_sort(r.shows.begin(), r.shows.end(), byName);
    std::stable_sort(r.downloadedMovies.begin(), r.downloadedMovies.end(), byName);
    std::stable_sort(r.downloadedShows.begin(), r.downloadedShows.end(), byName);
    std::stable_sort(r.byPath.begin(), r.byPath.end(), [&](int a, int b) { return videos[a].path < videos[b].path; });
}

// A catalog entry: a movie, or the show the video belongs to.
MetaPreview LocalLibrary::previewOf(int video) const
{
    const LocalVideo& v = m_videos[video];
    MetaPreview m;
    m.adapter = id();
    m.name = v.parsed.title;
    m.releaseInfo = v.parsed.year > 0 ? QString::number(v.parsed.year) : QString();
    if (v.parsed.isEpisode()) {
        m.id = kSeriesPrefix + seriesKey(v.parsed.title);
        m.type = QStringLiteral("series");
    } else {
        m.id = kMoviePrefix + v.path;
        m.type = QStringLiteral("movie");
        m.description = QDir::toNativeSeparators(v.path);
    }
    return m;
}

void LocalLibrary::fetchCatalog(const CatalogRef& catalog, const QString& search, int skip, CatalogDone done)
{
    const QString needle = search.trimmed();
    const bool downloaded = catalog.id.startsWith(QLatin1String("downloaded-"));
    const bool movies = catalog.type == QLatin1String("movie");
    const QList<int>& all = downloaded ? (movies ? m_downloadedMovies : m_downloadedShows) : (movies ? m_movies : m_shows);
    QList<int> page;
    if (needle.isEmpty()) {
        page = all.mid(skip, kPageSize);
    } else {
        // Filtering a sorted list keeps it sorted: the same order as sorting
        // the matches.
        QList<int> matches;
        for (int i : all)
            if (m_videos[i].parsed.title.contains(needle, Qt::CaseInsensitive))
                matches << i;
        page = matches.mid(skip, kPageSize);
    }
    QList<MetaPreview> items;
    items.reserve(page.size());
    for (int i : page)
        items << previewOf(i);
    QTimer::singleShot(0, this, [done, items] { done(items, {}); });
}

void LocalLibrary::fetchMeta(const MetaPreview& item, MetaDone done)
{
    MetaDetail d;
    d.preview = item;
    if (item.id.startsWith(kSeriesPrefix)) {
        const QString key = item.id.mid(kSeriesPrefix.size());
        for (int i : m_showVideos.value(key)) {
            const LocalVideo& v = m_videos[i];
            VideoEntry e;
            e.id = kMoviePrefix + v.path;
            e.season = v.parsed.season;
            e.episode = v.parsed.episode;
            e.title = v.parsed.episodeTitle.isEmpty() ? QFileInfo(v.path).completeBaseName() : v.parsed.episodeTitle;
            d.videos << e;
        }
        std::stable_sort(d.videos.begin(), d.videos.end(), [](const VideoEntry& a, const VideoEntry& b) {
            return a.season != b.season ? a.season < b.season : a.episode < b.episode;
        });
    }
    QTimer::singleShot(0, this, [done, d] { done(d, {}); });
}

QVariantList LocalLibrary::videoList() const
{
    QList<int> order(m_videos.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [this](int a, int b) {
        const local::ParsedName& x = m_videos[a].parsed;
        const local::ParsedName& y = m_videos[b].parsed;
        if (const int c = QString::compare(x.title, y.title, Qt::CaseInsensitive); c != 0)
            return c < 0;
        if (x.season != y.season)
            return x.season < y.season;
        if (x.episode != y.episode)
            return x.episode < y.episode;
        return m_videos[a].path < m_videos[b].path;
    });
    QVariantList out;
    out.reserve(order.size());
    for (int i : order) {
        const LocalVideo& v = m_videos[i];
        QStringList detail;
        if (v.parsed.isEpisode()) {
            detail << (v.parsed.season > 0 ? QStringLiteral("Season %1, episode %2").arg(v.parsed.season).arg(v.parsed.episode)
                                           : QStringLiteral("Episode %1").arg(v.parsed.episode));
            if (!v.parsed.episodeTitle.isEmpty())
                detail << v.parsed.episodeTitle;
        }
        if (v.parsed.quality > 0)
            detail << QStringLiteral("%1p").arg(v.parsed.quality);
        detail << QFileInfo(v.path).fileName();
        out << QVariantMap{{"path", v.path},
                           {"title", displayTitle(v.parsed)},
                           {"detail", detail.join(QStringLiteral("  ·  "))},
                           {"downloaded", !m_downloadFolder.isEmpty() && insideFolder(v.path, m_downloadFolder)}};
    }
    return out;
}

std::optional<PlayableSource> LocalLibrary::sourceFor(const QString& path) const
{
    const auto found = std::lower_bound(m_byPath.cbegin(), m_byPath.cend(), path,
                                        [&](int i, const QString& p) { return m_videos[i].path < p; });
    if (found == m_byPath.cend() || m_videos[*found].path != path || !QFileInfo::exists(path))
        return std::nullopt;
    const LocalVideo& video = m_videos[*found];
    PlayableSource s = PlayableSource::fromUrl(QUrl::fromLocalFile(video.path),
                                               video.parsed.isEpisode()
                                                   ? QStringLiteral("%1 %2x%3").arg(video.parsed.title).arg(video.parsed.season).arg(video.parsed.episode, 2, 10, QLatin1Char('0'))
                                                   : displayTitle(video.parsed));
    s.adapter = QStringLiteral("local");
    s.subtitles = local::findSubtitlesFor(video.path);   // one folder read, on a click
    return s;
}

void LocalLibrary::fetchStreams(const QString& /*type*/, const QString& videoId, StreamsPart part,
                                std::function<void()> finished)
{
    if (!videoId.startsWith(kMoviePrefix)) {
        QTimer::singleShot(0, this, finished);
        return;
    }
    const QString path = videoId.mid(kMoviePrefix.size());
    // Only files from the scan: an id is not a way to open any path.
    const auto found = std::lower_bound(m_byPath.cbegin(), m_byPath.cend(), path,
                                        [&](int i, const QString& p) { return m_videos[i].path < p; });
    const int at = found != m_byPath.cend() && m_videos[*found].path == path ? *found : -1;
    if (at < 0) {
        QTimer::singleShot(0, this, [this, part, finished] {
            part({}, name(), QStringLiteral("the file is no longer in your folders"));
            finished();
        });
        return;
    }
    const LocalVideo video = m_videos[at];
    m_mailbox.run(
        this,
        [video] {
            StreamOption s;
            s.source = PlayableSource::fromUrl(QUrl::fromLocalFile(video.path),
                                               video.parsed.isEpisode()
                                                   ? QStringLiteral("%1 %2x%3").arg(video.parsed.title).arg(video.parsed.season).arg(video.parsed.episode, 2, 10, QLatin1Char('0'))
                                                   : displayTitle(video.parsed));
            s.source.adapter = QStringLiteral("local");
            s.source.subtitles = local::findSubtitlesFor(video.path);  // reads the folder: off the UI thread
            s.providerName = QStringLiteral("This computer");
            s.name = QStringLiteral("Local file");
            s.description = QFileInfo(video.path).fileName();
            s.quality = video.parsed.quality;
            s.sizeBytes = video.size;
            return s;
        },
        [this, part, finished](StreamOption s) {
            part({s}, name(), {});
            finished();
        });
}

} // namespace cj
