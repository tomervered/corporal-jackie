#include "Library.h"

#include "CatalogBrowser.h"
#include "Logging.h"
#include "PlaybackSession.h"
#include "WriteFile.h"

#include <QFile>
#include <QRegularExpression>

#include <algorithm>
#include <optional>
#include <utility>

namespace cj {

namespace {

QString pathOf(const QUrl& file) { return file.isLocalFile() ? file.toLocalFile() : file.toString(); }

QString episodeLabel(const HistoryEntry& e)
{
    QString label;
    if (e.season > 0 || e.episode > 0)
        label = QStringLiteral("S%1 E%2").arg(e.season).arg(e.episode);
    if (!e.videoTitle.isEmpty() && e.videoTitle != e.itemName)
        label += (label.isEmpty() ? QString() : QStringLiteral(" · ")) + e.videoTitle;
    return label;
}

// Wide art for the Home card, from the same image service as the poster:
// Cinemeta's posters live at images.metahub.space/poster/<size>/<imdb id>/img,
// and that service has the backdrop at /background/ and episode stills on
// episodes.metahub.space. Other posters get none (Home blurs the poster).
QRegularExpression metahubPoster()
{
    static const QRegularExpression re(QStringLiteral("^https://images\\.metahub\\.space/poster/[a-z]+/(tt\\d{1,10})/img$"));
    return re;
}
QString backdropFor(const HistoryEntry& e)
{
    const QRegularExpressionMatch m = metahubPoster().match(e.poster);
    return m.hasMatch() ? QStringLiteral("https://images.metahub.space/background/medium/%1/img").arg(m.captured(1)) : QString();
}
QString stillFor(const HistoryEntry& e)
{
    const QRegularExpressionMatch m = metahubPoster().match(e.poster);
    if (!m.hasMatch() || e.season <= 0 || e.episode <= 0)
        return {};
    return QStringLiteral("https://episodes.metahub.space/%1/%2/%3/w780.jpg").arg(m.captured(1)).arg(e.season).arg(e.episode);
}
} // namespace

Library::Library(LibraryDatabase& storage, PlaybackSession& session, CatalogBrowser& browser, QObject* parent)
    : QObject(parent)
    , m_storage(storage)
    , m_session(session)
    , m_browser(browser)
{
    connect(&storage, &LibraryDatabase::historyChanged, this, [this] {
        m_progress.reset();
        emit historyChanged();
    });
    // A series' episode list is kept when it is already here: its details
    // page, the episode playing, and the first history entry of either
    // (rememberSeries stores nothing for a series with no history, and
    // writes nothing when the list is the same).
    connect(&browser, &CatalogBrowser::detailChanged, this, [this] { rememberSeries(m_browser.currentDetail()); });
    connect(&browser, &CatalogBrowser::playingShowChanged, this, [this] { rememberSeries(m_browser.playingShow()); });
    connect(&storage, &LibraryDatabase::historyChanged, this, [this] {
        rememberSeries(m_browser.playingShow());
        rememberSeries(m_browser.currentDetail());
    });
    connect(&storage, &LibraryDatabase::libraryChanged, this, &Library::itemsChanged);
    connect(&storage, &LibraryDatabase::errorChanged, this, &Library::storageErrorChanged);

    // A pick in the browse panel says what the next item is; the PlaybackSession
    // then asks where to start it, and loads it.
    connect(&browser, &CatalogBrowser::aboutToPlay, this, [this](const PlayContext& context) {
        m_pending = entryFor(context);
    });
    session.setResumeLookup([this](const PlayableSource& source) { return resumeAt(source); });
    connect(&session, &PlaybackSession::sourceChanged, this, &Library::bindPending);

    connect(&session, &PlaybackSession::resumePoint, this,
            [this](const PlayableSource& source, double position, double duration) {
        save(source, position, duration, false);
    });
    connect(&session, &PlaybackSession::stateChanged, this, [this] {
        if (m_session.state() == PlaybackState::Ended)
            save(m_session.playableSource(), m_session.position(), m_session.duration(), true);
    });
}

bool Library::isFinished(double position, double duration)
{
    // The last 5% (at least 20 seconds) is credits for nearly everything.
    return duration > 0 && duration - position <= std::max(20.0, duration * 0.05);
}

HistoryEntry Library::entryFor(const PlayContext& context)
{
    HistoryEntry e;
    e.adapter = context.item.adapter;
    e.provider = context.item.provider;
    e.itemId = context.item.id;
    e.itemType = context.item.type;
    e.itemName = context.item.name;
    e.poster = context.item.poster;
    e.videoId = context.video.id.isEmpty() ? context.item.id : context.video.id;
    e.videoTitle = context.video.title;
    e.season = context.video.season;
    e.episode = context.video.episode;
    e.key = e.adapter + QLatin1Char(':') + e.itemId + QLatin1Char(':') + e.videoId;
    return e;
}

double Library::resumeAt(const PlayableSource& source) const
{
    std::optional<HistoryEntry> e;
    if (m_pending)
        e = m_storage.find(m_pending->key);
    if (!e)
        e = m_storage.findBySource(source);
    return e && !e->finished && e->position >= LibraryDatabase::kMinResumeSeconds ? e->position : 0;
}

void Library::bindPending()
{
    const QUrl url = m_session.source();
    if (m_pending && !url.isEmpty())
        m_current = Current{*m_pending, url};
    else if (!m_current || m_current->url != url)
        m_current.reset();  // opened some other way: a file, a link
    m_pending.reset();
}

void Library::save(const PlayableSource& source, double position, double duration, bool ended)
{
    if (source.url.isEmpty() || (position <= 0 && duration <= 0))
        return;
    HistoryEntry e;
    if (m_current && m_current->url == source.url) {
        e = m_current->entry;
    } else {
        e.key = QStringLiteral("url:") + LibraryDatabase::sourceKey(source);
        e.itemName = source.title;
    }
    e.source = source;
    e.position = position;
    e.duration = duration;
    e.finished = ended || isFinished(position, duration);
    e.updatedAt = 0;  // now
    m_storage.record(e);
}

QVariantList Library::continueWatching() const
{
    QVariantList out;
    for (const ContinueRow& row : m_storage.continueWatching()) {
        const HistoryEntry& e = row.entry;
        out.append(QVariantMap{
            {"key", e.key},
            {"itemKey", e.itemKey()},
            {"videoId", e.videoId},
            {"upNext", row.upNext},
            {"name", e.itemName.isEmpty() ? e.source.title : e.itemName},
            {"subtitle", row.upNext ? QStringLiteral("Next: ") + episodeLabel(e) : episodeLabel(e)},
            {"poster", e.poster},
            {"backdrop", backdropFor(e)},
            {"still", stillFor(e)},
            {"position", e.position},
            {"duration", e.duration},
            {"progress", row.upNext ? -1.0 : e.duration > 0 ? std::clamp(e.position / e.duration, 0.0, 1.0) : 0.0},
            {"canOpen", !e.adapter.isEmpty()},
        });
    }
    return out;
}

QVariantList Library::items() const
{
    // When each show or movie last played (ms since the epoch), for sorting
    // the Library by it. The history is newest first: the first one counts.
    QHash<QString, qint64> lastWatched;
    for (const HistoryEntry& e : m_storage.history())
        if (!e.adapter.isEmpty() && !lastWatched.contains(e.itemKey()))
            lastWatched.insert(e.itemKey(), e.updatedAt);
    QVariantList out;
    for (const LibraryItem& i : m_storage.library()) {
        out.append(QVariantMap{
            {"key", i.key()}, {"adapter", i.adapter}, {"provider", i.provider}, {"id", i.itemId},
            {"type", i.type}, {"name", i.name}, {"poster", i.poster}, {"releaseInfo", i.releaseInfo},
            {"addedAt", i.addedAt}, {"watchedAt", lastWatched.value(i.key(), 0)},
        });
    }
    return out;
}

QVariantList Library::sortedItems(const QString& type, const QString& order, const QString& watched) const
{
    QVariantList out = items();
    const auto text = [](const QVariant& item, const char* key) { return item.toMap().value(QLatin1String(key)).toString(); };
    const auto time = [](const QVariant& item, const char* key) { return item.toMap().value(QLatin1String(key)).toLongLong(); };
    const auto seen = [&](const QVariant& i) {
        return text(i, "type") == QLatin1String("movie") ? progress(text(i, "key") + QLatin1Char(':') + text(i, "id")) >= 1
                                                         : time(i, "watchedAt") > 0;
    };
    out.removeIf([&](const QVariant& i) {
        return (!type.isEmpty() && text(i, "type") != type)
            || (!watched.isEmpty() && seen(i) != (watched == QLatin1String("watched")));
    });
    if (order == QLatin1String("name"))
        std::stable_sort(out.begin(), out.end(), [&](const QVariant& a, const QVariant& b) {
            return QString::localeAwareCompare(text(a, "name"), text(b, "name")) < 0;
        });
    else if (order == QLatin1String("watched"))
        std::stable_sort(out.begin(), out.end(), [&](const QVariant& a, const QVariant& b) {
            return std::pair(time(a, "watchedAt"), time(a, "addedAt")) > std::pair(time(b, "watchedAt"), time(b, "addedAt"));
        });
    return out;
}

void Library::resume(const QString& key)
{
    const auto e = m_storage.find(key);
    if (!e)
        return;
    qCInfo(lcStorage).noquote() << "Resuming" << logging::redactText(e->key) << "at" << e->position;
    if (e->source.url.isEmpty()) {
        // Imported from a shareable export, which keeps the item's ids but
        // not the stream link: show the item so its add-ons find a stream.
        // Picking one resumes here, by the same history key.
        if (!e->adapter.isEmpty())
            open(e->itemKey());
        return;
    }
    const auto rememberEpisode = [&] {
        if (!e->adapter.isEmpty())
            m_pending = *e;
    };
    // An item finished or barely started plays from the beginning.
    const double start = !e->finished && e->position >= LibraryDatabase::kMinResumeSeconds ? e->position : 0;
    if (!m_session.playSource(e->source, start, rememberEpisode))
        return;
    // The player's episode list, and the subtitle add-ons, as when the
    // stream is picked from the item's page (resuming skipped them).
    if (!e->adapter.isEmpty()) {
        m_browser.setPlaying(MetaPreview{e->adapter, e->provider, e->itemId, e->itemType, e->itemName, e->poster, {}, {}, {}},
                             e->videoId);
        m_browser.fetchAddonSubtitles(e->adapter, e->itemType, e->videoId.isEmpty() ? e->itemId : e->videoId);
    }
}

void Library::saveNow()
{
    if (m_session.hasMedia())
        save(m_session.playableSource(), m_session.position(), m_session.duration(),
             m_session.state() == PlaybackState::Ended);
}

void Library::forget(const QString& itemKey) { m_storage.forget(itemKey); }

void Library::clearHistory()
{
    m_storage.clearHistory();
    logging::clearFiles();
    qCInfo(lcStorage) << "Watch history and logs cleared";
}

void Library::setKeepHistory(bool keep)
{
    if (keep == keepHistory())
        return;
    m_storage.setKeepsHistory(keep);
    emit keepHistoryChanged();
}

bool Library::contains(const QString& key) const { return m_storage.inLibrary(key); }

double Library::progress(const QString& key) const
{
    if (!m_progress) {
        m_progress.emplace();
        for (const HistoryEntry& e : m_storage.history()) {
            if (m_progress->contains(e.key))
                continue;  // newest first: the first one is what find() gives
            m_progress->insert(e.key, e.finished           ? 1.0
                                      : e.duration > 0     ? std::clamp(e.position / e.duration, 0.0, 1.0)
                                                           : 0.0);
        }
        // Episodes watched long ago, whose history entries the size cap
        // dropped, are still in their series' watched sets.
        for (const SeriesRecord& r : m_storage.allSeries())
            for (const QString& id : r.watched)
                if (const QString key = r.itemKey + QLatin1Char(':') + id; !m_progress->contains(key))
                    m_progress->insert(key, 1.0);
    }
    return m_progress->value(key, -1);
}

QList<PlayContext> Library::detailVideos(const QString& season, const QString& videoId) const
{
    QList<PlayContext> out;
    const std::optional<MetaDetail>& detail = m_browser.currentDetail();
    if (!detail || detail->preview.adapter.isEmpty())
        return out;
    if (detail->videos.isEmpty()) {
        if (season.isEmpty() && (videoId.isEmpty() || videoId == detail->preview.id))
            out << PlayContext{detail->preview, {}};
        return out;
    }
    for (const VideoEntry& v : detail->videos)
        if (season.isEmpty() ? v.id == videoId : v.seasonLabel() == season)
            out << PlayContext{detail->preview, v};
    return out;
}

void Library::setWatched(const QList<PlayContext>& videos, bool watched)
{
    if (videos.isEmpty() || !keepHistory())
        return;
    if (!watched) {
        QStringList keys;
        for (const PlayContext& c : videos)
            keys << entryFor(c).key;
        m_storage.forgetEntries(keys);
        return;
    }
    QList<HistoryEntry> entries;
    for (const PlayContext& c : videos) {
        HistoryEntry e = entryFor(c);
        if (const auto before = m_storage.find(e.key)) {
            if (before->finished)
                continue;
            e.source = before->source;  // to play it again later
            e.duration = before->duration;
        }
        e.position = e.duration;
        e.finished = true;
        entries << e;
    }
    m_storage.recordAll(entries);
}

void Library::setWatched(const QString& videoId, bool watched)
{
    setWatched(detailVideos({}, videoId), watched);
}

void Library::setSeasonWatched(const QString& season, bool watched)
{
    if (!season.isEmpty())
        setWatched(detailVideos(season, {}), watched);
}

bool Library::seasonWatched(const QString& season) const
{
    const QList<PlayContext> videos = season.isEmpty() ? QList<PlayContext>{} : detailVideos(season, {});
    if (videos.isEmpty())
        return false;
    return std::all_of(videos.begin(), videos.end(), [this](const PlayContext& c) {
        return progress(entryFor(c).key) >= 1.0;
    });
}

void Library::rememberSeries(const std::optional<MetaDetail>& show)
{
    if (!show || show->preview.adapter.isEmpty() || show->videos.isEmpty())
        return;
    const QString itemKey = show->preview.adapter + QLatin1Char(':') + show->preview.id;
    // Only once history has this series (rememberSeries checks too; this
    // skips building the list on every progress save of a movie).
    if (!m_storage.series(itemKey)) {
        const QList<HistoryEntry> history = m_storage.history();
        if (std::none_of(history.begin(), history.end(), [&](const HistoryEntry& e) { return e.itemKey() == itemKey; }))
            return;
    }
    QList<SeriesEpisode> episodes;
    episodes.reserve(show->videos.size());
    for (const VideoEntry& v : show->videos)
        episodes.append({v.id, v.season, v.episode, v.title, v.released});
    m_storage.rememberSeries(itemKey, show->preview.provider, episodes);
}

void Library::openNext(const QString& itemKey, const QString& videoId)
{
    open(itemKey);
    m_browser.setFocusVideo(videoId);
}

void Library::add(const QVariantMap& item)
{
    LibraryItem i;
    i.adapter = item.value("adapter").toString();
    i.provider = item.value("provider").toString();
    i.itemId = item.value("id").toString();
    i.type = item.value("type").toString();
    i.name = item.value("name").toString();
    i.poster = item.value("poster").toString();
    i.releaseInfo = item.value("releaseInfo").toString();
    if (i.adapter.isEmpty() || i.itemId.isEmpty())
        return;
    m_storage.addToLibrary(i);
}

void Library::remove(const QString& key) { m_storage.removeFromLibrary(key); }

void Library::open(const QString& key)
{
    MetaPreview preview;
    const QList<LibraryItem> saved = m_storage.library();
    const auto item = std::find_if(saved.begin(), saved.end(), [&](const LibraryItem& i) { return i.key() == key; });
    if (item != saved.end()) {
        preview = {item->adapter, item->provider, item->itemId, item->type, item->name, item->poster,
                   item->releaseInfo, {}, {}};
    } else {
        const QList<HistoryEntry> history = m_storage.history();
        const auto e = std::find_if(history.begin(), history.end(), [&](const HistoryEntry& h) {
            return !h.adapter.isEmpty() && (h.itemKey() == key || h.key == key);
        });
        if (e == history.end())
            return;
        preview = {e->adapter, e->provider, e->itemId, e->itemType, e->itemName, e->poster, {}, {}, {}};
    }
    m_browser.openPreview(preview);
    emit openRequested();
}

QString Library::exportTo(const QUrl& file, bool everything) const
{
    const auto mode = everything ? LibraryDatabase::ExportMode::Full : LibraryDatabase::ExportMode::Shareable;
    if (const QString error = writeFile(pathOf(file), m_storage.exportJson(mode)); !error.isEmpty())
        return QStringLiteral("Could not save the file (%1).").arg(error);
    qCInfo(lcStorage).noquote() << "Exported to" << pathOf(file);
    return {};
}

namespace {

// An export file's bytes, or an error in words.
std::optional<QByteArray> readExport(const QString& path, QString* error)
{
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("Could not open the file (%1).").arg(in.errorString());
        return std::nullopt;
    }
    if (in.size() > 256 * 1024 * 1024) {
        *error = QStringLiteral("That file is too large to be an export.");
        return std::nullopt;
    }
    return in.readAll();
}

} // namespace

QStringList Library::importAsks(const QUrl& file) const
{
    QString error;
    const auto json = readExport(pathOf(file), &error);
    return json ? m_storage.importExtras(*json) : QStringList();
}

QString Library::importFrom(const QUrl& file, bool withAddonsAndFolders)
{
    QString error;
    const auto json = readExport(pathOf(file), &error);
    if (!json)
        return error;
    return m_storage.importJson(*json, withAddonsAndFolders ? LibraryDatabase::ImportExtras::Include : LibraryDatabase::ImportExtras::Skip);
}

} // namespace cj
