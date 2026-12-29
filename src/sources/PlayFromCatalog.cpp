#include "CatalogBrowser.h"
#include "PlaybackSession.h"
#include "StreamRanking.h"
#include "SubtitleLanguages.h"
#include "Words.h"

#include <utility>

namespace cj {

namespace {
constexpr auto kOnThisComputer = "On this computer";

QString sizeText(qint64 bytes)
{
    return bytes > 0 ? QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat) : QString();
}

} // namespace

// --- Streams ----------------------------------------------------------------------

void CatalogBrowser::openVideo(int index)
{
    if (!m_detail)
        return;
    QString videoId = m_detail->preview.id;
    QString title = m_detail->preview.name;
    m_streamsVideo = VideoEntry{videoId, title, 0, 0, {}, {}};
    if (index >= 0) {
        if (index >= m_detail->videos.size())
            return;
        const VideoEntry& v = m_detail->videos[index];
        m_streamsVideo = v;
        videoId = v.id;
        title = v.season > 0 ? u"%1 %2x%3"_s.arg(title).arg(v.season).arg(v.episode, 2, 10, QLatin1Char('0'))
                             : title + u" · "_s + v.title;
    }
    const QString type = m_detail->preview.type;
    const quint64 gen = ++m_streamsGen;
    m_following = std::exchange(m_followNext, std::nullopt);
    m_streamsTitle = title;
    m_streamsType = type;
    m_streamsVideoId = videoId;
    m_streamsAdapter = m_detail->preview.adapter;
    m_streams.clear();
    m_streamProblems.clear();
    m_streamsLoading = true;
    // Downloaded before: the file on this computer comes first.
    if (const QString path = m_downloadedFile ? m_downloadedFile(videoId) : QString(); !path.isEmpty()) {
        StreamOption s;
        s.source = PlayableSource::fromUrl(QUrl::fromLocalFile(path), title);
        s.source.adapter = u"local"_s;
        s.providerName = QString::fromLatin1(kOnThisComputer);
        s.name = words("Downloaded");
        s.description = QFileInfo(path).fileName();
        s.sizeBytes = QFileInfo(path).size();
        m_streams << s;
    }
    emit streamsChanged();

    // Every adapter is asked; each answers for what it knows. Results are
    // merged and re-ranked as each provider answers.
    const QList<SourceAdapter*> asked = adaptersAskedAbout(m_streamsAdapter);
    auto left = std::make_shared<int>(int(asked.size()));
    for (SourceAdapter* a : asked) {
        a->fetchStreams(
            type, videoId,
            [this, gen, title](const QList<StreamOption>& streams, const QString& provider, const QString& error) {
                if (gen != m_streamsGen)
                    return;
                if (!error.isEmpty())
                    m_streamProblems << provider + u": "_s + error;
                for (StreamOption s : streams) {
                    if (s.source.title.isEmpty())
                        s.source.title = title;
                    m_streams << s;
                }
                ranking::sortBest(m_streams);
                std::stable_partition(m_streams.begin(), m_streams.end(), [](const StreamOption& o) {
                    return o.providerName == QLatin1String(kOnThisComputer) && o.source.kind == PlayableSource::Kind::LocalFile;
                });
                if (m_streams.size() > 500)
                    m_streams.resize(500);
                emit streamsChanged();
                playFollowed();
            },
            [this, gen, left] {
                if (gen != m_streamsGen || --*left > 0)
                    return;
                m_streamsLoading = false;
                emit streamsChanged();
            });
    }
    if (asked.isEmpty()) {
        m_streamsLoading = false;
        emit streamsChanged();
    }
}

QVariantMap CatalogBrowser::streamRow(int index) const
{
    const StreamOption& s = m_streams[index];
    QStringList facts;
    if (s.seeders >= 0)
        facts << u"%1 seeders"_s.arg(s.seeders);
    if (s.sizeBytes > 0)
        facts << sizeText(s.sizeBytes);
    facts << (s.source.kind == PlayableSource::Kind::Torrent ? u"torrent"_s
              : s.source.kind == PlayableSource::Kind::Http  ? u"web"_s
              : s.source.kind == PlayableSource::Kind::Archive ? u"archive"_s
              : s.source.kind == PlayableSource::Kind::Usenet  ? u"Usenet"_s
                                                             : u"file"_s);
    if (!s.source.subtitles.isEmpty())
        facts << u"%1 subtitles"_s.arg(s.source.subtitles.size());
    // index: what play() takes. The page can sort and filter the list, so
    // each row carries its place in the best-first order.
    return {{"index", index},
            {"group", ranking::qualityLabel(s.quality)},
            {"quality", s.quality},
            {"seeders", s.seeders},
            {"sizeBytes", double(s.sizeBytes)},
            {"provider", s.providerName},
            {"name", QString(s.name).replace(QLatin1Char('\n'), QLatin1Char(' '))},
            {"description", s.description},
            {"facts", facts.join(u" · "_s)}};
}

QVariantList CatalogBrowser::streams() const { return sortedStreams({}, {}); }

QVariantList CatalogBrowser::streamProviders() const
{
    QStringList names;
    QHash<QString, int> counts;
    for (const StreamOption& s : m_streams)
        if (++counts[s.providerName] == 1)
            names << s.providerName;
    QVariantList out;
    for (const QString& name : std::as_const(names))
        out << QVariantMap{{"name", name}, {"count", counts.value(name)}};
    return out;
}

QVariantList CatalogBrowser::sortedStreams(const QString& order, const QStringList& hiddenProviders) const
{
    QList<int> rows;
    for (int i = 0; i < m_streams.size(); ++i)
        if (!hiddenProviders.contains(m_streams[i].providerName))
            rows << i;
    const auto sortBy = [&](auto comesFirst) {
        std::stable_sort(rows.begin(), rows.end(), [&](int a, int b) { return comesFirst(m_streams[a], m_streams[b]); });
    };
    using S = const StreamOption&;
    if (order == "seeders"_L1)
        sortBy([](S a, S b) { return a.seeders > b.seeders; });
    else if (order == "largest"_L1)
        sortBy([](S a, S b) { return a.sizeBytes > b.sizeBytes; });
    else if (order == "smallest"_L1)
        sortBy([](S a, S b) { return std::pair(a.sizeBytes <= 0, a.sizeBytes) < std::pair(b.sizeBytes <= 0, b.sizeBytes); });
    QVariantList out;
    for (const int i : std::as_const(rows))
        out << streamRow(i);
    return out;
}

void CatalogBrowser::play(int streamIndex)
{
    if (streamIndex < 0 || streamIndex >= m_streams.size() || !m_session)
        return;
    const StreamOption choice = m_streams[streamIndex];
    qCInfo(lcSources).noquote() << "Playing" << choice.source.title << "from" << choice.providerName
                                << logging::redactUrl(choice.source.url);
    // Another source of the video that is playing: go on from the same
    // place instead of from the start.
    double start = 0;
    if (m_playingVideoId == m_streamsVideoId && m_session->source() == m_playingUrl
        && (m_session->hasMedia() || m_session->loading()))
        start = m_session->position();
    const auto rememberEpisode = [this] {
        if (m_detail)
            emit aboutToPlay(PlayContext{m_detail->preview, m_streamsVideo});
    };
    if (!m_session->playSource(choice.source, start, rememberEpisode))
        return;

    m_playingVideoId = m_streamsVideoId;
    m_playingUrl = m_session->source();
    m_playingRelease = {choice.providerName, choice.bingeGroup};
    m_following.reset();
    ++m_playingGen;
    if (m_detail && !m_detail->videos.isEmpty())
        m_playingShow = m_detail;
    else
        m_playingShow.reset();
    m_playingShowUrl = m_playingUrl;
    emit playingShowChanged();
    emit playStarted(choice.source.title);

    fetchAddonSubtitles(m_streamsAdapter, m_streamsType, m_streamsVideoId);
}

bool CatalogBrowser::trailerPlaying() const
{
    return m_session && !m_trailerUrl.isEmpty() && m_session->source() == m_trailerUrl;
}

void CatalogBrowser::playTrailer(bool ofPreview)
{
    const std::optional<MetaDetail>& of = ofPreview ? m_preview : m_detail;
    if (!of || of->trailers.isEmpty() || !m_session)
        return;
    const Trailer trailer = of->trailers.first();
    if (trailer.url.isEmpty()) {
        emit openPageRequested(QStringLiteral("https://www.youtube.com/watch?v=") + trailer.youtubeId);
        return;
    }
    PlayableSource source = PlayableSource::fromUrl(trailer.url, tr("%1 (trailer)").arg(of->preview.name));
    source.adapter = of->preview.adapter;
    source.unrecorded = true;
    m_trailerUrl = trailer.url;
    if (!m_session->playSource(source))
        return;
    emit trailerPlayingChanged();
    emit playStarted(source.title);
}

void CatalogBrowser::fetchAddonSubtitles(const QString& owner, const QString& type, const QString& videoId)
{
    if (!m_session)
        return;
    // Subtitle add-ons answer after the video starts; each answer is added
    // as tracks to this item as it arrives, without waiting for the slowest
    // add-on. All of them are kept: the ticked languages first, English first
    // (Settings > Subtitles > Languages). One is turned on, the first of the
    // first answer that has a ticked language, unless the video already
    // shows a subtitle. With "Preferred languages first" off, each add-on's
    // subtitles are added in the order it sent them, and none is turned on.
    const QUrl playing = m_session->source();
    const QStringList ticked = m_subtitleLanguages ? m_subtitleLanguages() : subtitleLanguages::defaults();
    const bool languagesFirst = !m_subtitleLanguagesFirst || m_subtitleLanguagesFirst();
    auto turnedOn = std::make_shared<bool>(false);
    for (SourceAdapter* a : adaptersAskedAbout(owner)) {
        QPointer<PlaybackSession> session(m_session);
        a->fetchSubtitles(type, videoId, [session, playing, ticked, turnedOn, languagesFirst](const QList<SubtitleSource>& subs) {
            if (!session || subs.isEmpty())
                return;
            if (!languagesFirst) {
                QList<SubtitleSource> asSent = subs;
                for (SubtitleSource& s : asSent)
                    s.select = false;
                session->addSubtitleTracks(asSent, playing);
                return;
            }
            QList<SubtitleSource> ordered = subtitleLanguages::order(subs, ticked);
            if (*turnedOn || session->subtitleTrack() >= 0)
                ordered.first().select = false;
            else if (ordered.first().select)
                *turnedOn = true;
            session->addSubtitleTracks(ordered, playing);
        });
    }
}

// --- The series that is playing ------------------------------------------------

QVariantList CatalogBrowser::playingEpisodes() const
{
    QVariantList out;
    if (!m_playingShow)
        return out;
    for (const VideoEntry& v : m_playingShow->videos) {
        // The player's Episodes card: the still, "1. Fog Bank", and the
        // show's running time under it ("52 min").
        out << QVariantMap{{"id", v.id},
                           {"label", v.label()},
                           {"season", v.seasonLabel()},
                           {"seasonNumber", v.season},
                           {"episode", v.episode},
                           {"title", v.title},
                           {"thumbnail", v.thumbnail},
                           {"runtime", m_playingShow->runtime}};
    }
    return out;
}

int CatalogBrowser::playingEpisodeIndex() const
{
    if (!m_playingShow)
        return -1;
    for (int i = 0; i < m_playingShow->videos.size(); ++i)
        if (m_playingShow->videos[i].id == m_playingVideoId)
            return i;
    return -1;
}

void CatalogBrowser::openPlayingEpisode(int index)
{
    if (!m_playingShow || index < 0 || index >= m_playingShow->videos.size())
        return;
    // The episode's streams come from the show's own details, whatever
    // item the browse pages have open now.
    ++m_detailGen;
    m_detail = m_playingShow;
    m_detailLoading = false;
    m_detailError.clear();
    emit detailChanged();
    openVideo(index);
}

void CatalogBrowser::followBinge()
{
    m_followNext = m_playingRelease.group.isEmpty() ? std::nullopt : std::optional(m_playingRelease);
}

// After each add-on's answer: the first stream (best first) of the same
// release, played once the answer has been handled.
void CatalogBrowser::playFollowed()
{
    if (!m_following)
        return;
    const auto match = std::find_if(m_streams.cbegin(), m_streams.cend(), [this](const StreamOption& s) {
        return s.bingeGroup == m_following->group && s.providerName == m_following->provider;
    });
    if (match == m_streams.cend())
        return;
    qCInfo(lcSources).noquote() << "Next episode: same release from" << m_following->provider;
    m_following.reset();
    QMetaObject::invokeMethod(this, [this, gen = m_streamsGen, url = match->source.url] {
        if (gen != m_streamsGen)
            return;
        for (int i = 0; i < m_streams.size(); ++i)
            if (m_streams[i].source.url == url) {
                play(i);
                return;
            }
    }, Qt::QueuedConnection);
}

void CatalogBrowser::setPlaying(const MetaPreview& item, const QString& videoId)
{
    const quint64 gen = ++m_playingGen;
    m_playingShow.reset();
    m_playingVideoId = videoId;
    m_playingRelease = {};   // not known for a video opened from history
    m_playingUrl = m_session ? m_session->source() : QUrl();
    m_playingShowUrl = m_playingUrl;
    emit playingShowChanged();
    SourceAdapter* adapter = adapterFor(item.adapter);
    if (!adapter || videoId.isEmpty() || videoId == item.id)
        return;  // a movie
    adapter->fetchMeta(item, [this, gen](const std::optional<MetaDetail>& meta, const QString&) {
        if (gen != m_playingGen || !meta || meta->videos.isEmpty())
            return;
        m_playingShow = meta;
        emit playingShowChanged();
    });
}

} // namespace cj
