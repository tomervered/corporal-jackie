#include "CastTarget.h"

#include "Logging.h"
#include "WebVtt.h"

#include <QFileInfo>

namespace cj::cast {

namespace {

constexpr qint64 kMaxSubtitleBytes = 20 * 1024 * 1024;

// A finished buffer as a reader (a converted subtitle).
class BufferReader : public ByteReader
{
public:
    explicit BufferReader(QByteArray d) : m_data(std::move(d)) {}
    qint64 size() const override { return m_data.size(); }
    bool seek(qint64 o) override { return o >= 0 && o <= m_data.size() ? (m_pos = o, true) : false; }
    qint64 read(char* d, qint64 n) override
    {
        n = std::min(n, m_data.size() - m_pos);
        std::memcpy(d, m_data.constData() + m_pos, size_t(n));
        m_pos += n;
        return n;
    }
    void cancel() override {}
    QByteArray contentType() const override { return "text/vtt; charset=utf-8"; }
    ByteReaderPtr clone() const override { return std::make_unique<BufferReader>(m_data); }

private:
    QByteArray m_data;
    qint64 m_pos = 0;
};

Track::Type trackType(const QString& t)
{
    if (t == QLatin1String("TEXT"))
        return Track::Type::Subtitle;
    if (t == QLatin1String("AUDIO"))
        return Track::Type::Audio;
    return Track::Type::Video;
}

} // namespace

CastTarget::CastTarget(MediaProvider media, SubtitleOpener subtitles, QObject* parent)
    : PlaybackTarget(parent)
    , m_media(std::move(media))
    , m_subtitleOpener(std::move(subtitles))
{
    m_ticker.setInterval(250);
    connect(&m_ticker, &QTimer::timeout, this, &CastTarget::tick);
    m_poll.setInterval(5000);
    connect(&m_poll, &QTimer::timeout, this, [this] {
        if (m_mediaSessionId >= 0)
            m_channel.sendMedia({{"type", "GET_STATUS"}, {"mediaSessionId", m_mediaSessionId}});
    });
    connect(&m_channel, &CastChannel::ready, this, [this] {
        emit deviceReady();
        if (m_loadPending)
            sendLoad();
    });
    connect(&m_channel, &CastChannel::mediaMessage, this, &CastTarget::onMedia);
    connect(&m_channel, &CastChannel::volumeChanged, this, [this](double level, bool muted) {
        // The TV's own volume: 0..1 is 0..100 here.
        const double v = qRound(level * 100.0);
        if (qFuzzyCompare(1 + v, 1 + m_volume) && muted == m_muted)
            return;
        m_volume = v;
        m_muted = muted;
        emit volumeChanged(m_volume, m_muted);
    });
    connect(&m_channel, &CastChannel::failed, this, [this](const QString& why) {
        m_server.stop();
        m_ticker.stop();
        m_poll.stop();
        if (m_state != PlaybackState::Idle)
            emit errorOccurred(PlaybackError::TargetUnavailable, tr("Lost the connection to %1: %2").arg(name(), why));
        m_state = PlaybackState::Idle;
        emit lost(why);
    });
    connect(&m_channel, &CastChannel::appClosed, this, [this] {
        m_mediaSessionId = -1;
        m_ticker.stop();
        m_poll.stop();
        emit lost(tr("%1 is playing something else now.").arg(name()));
    });
}

CastTarget::~CastTarget()
{
    ++m_generation;
    // The channel outlives the server (members go in reverse): nothing it
    // says while it closes may reach this half-gone target.
    QObject::disconnect(&m_channel, nullptr, this, nullptr);
    m_channel.close(false);
    m_server.stop();
    for (Worker& w : m_workers)
        w.thread.join();  // the transports were told to give up before this (app quit)
}

QString CastTarget::name() const
{
    const QString n = m_channel.device().name;
    return n.isEmpty() ? tr("Cast device") : n;
}

void CastTarget::connectTo(const Device& device)
{
    m_server.stop();
    m_channel.open(device);
}

void CastTarget::disconnectDevice(bool stopApp)
{
    m_ticker.stop();
    m_poll.stop();
    m_loadPending = false;
    m_mediaSessionId = -1;
    m_channel.close(stopApp);
    m_server.stop();
    m_state = PlaybackState::Idle;
}

void CastTarget::load(const PlayableSource& source, double startSeconds)
{
    m_source = source;
    m_start = std::max(0.0, startSeconds);
    m_position = m_start;
    m_mediaSessionId = -1;
    m_textTracks.clear();
    m_active.clear();
    m_tracks.clear();
    m_buffering = false;
    m_reportedEnd = false;
    m_state = PlaybackState::Loading;
    emit stateChanged(m_state);
    emit positionChanged(m_position);
    if (m_server.running())
        m_server.clear();  // the previous item's files go at once
    const quint64 generation = ++m_generation;
    m_loadPending = false;
    const MediaProvider provider = m_media;
    // Workers that are done are joined here (each item has one).
    for (auto it = m_workers.begin(); it != m_workers.end();) {
        if (it->done->load()) {
            it->thread.join();
            it = m_workers.erase(it);
        } else {
            ++it;
        }
    }
    auto done = std::make_shared<std::atomic<bool>>(false);
    m_workers.push_back({std::thread([this, provider, source, generation, done] {
                             auto media = std::make_shared<CastMedia>(provider(source));
                             QMetaObject::invokeMethod(this, [this, generation, media] { prepared(generation, media); },
                                                       Qt::QueuedConnection);
                             *done = true;
                         }),
                         done});
}

void CastTarget::prepared(quint64 generation, std::shared_ptr<CastMedia> media)
{
    if (generation != m_generation || m_state != PlaybackState::Loading)
        return;  // another item since, or stopped
    m_cast = std::move(*media);
    if (!m_cast.error.isEmpty()) {
        m_state = PlaybackState::Idle;
        emit errorOccurred(PlaybackError::UnsupportedFile, m_cast.error);
        emit stateChanged(m_state);
        return;
    }
    // Served from here: the server listens for this device only, under a
    // new token.
    if (m_cast.direct.isEmpty()) {
        if (!m_server.running() && !m_server.start(m_channel.device().address)) {
            m_state = PlaybackState::Idle;
            emit errorOccurred(PlaybackError::TargetUnavailable, tr("Could not open a connection for %1.").arg(name()));
            emit stateChanged(m_state);
            return;
        }
        const QByteArray type = m_cast.contentType.isEmpty() ? CastServer::contentTypeFor(m_cast.name) : m_cast.contentType;
        m_mediaUrl = m_cast.openTree ? m_server.publishTree(QStringLiteral("w"), type, m_cast.openTree, m_cast.treeFirst)
                                     : m_server.publish(QStringLiteral("media/") + QFileInfo(m_cast.name).fileName(),
                                                        type, m_cast.open, std::move(m_cast.first));
    } else {
        m_mediaUrl = m_cast.direct;
    }
    for (const SubtitleSource& sub : std::as_const(m_source.subtitles))
        publishSubtitle(sub, sub.select);
    m_loadPending = true;
    if (m_channel.appReady())
        sendLoad();
}

int CastTarget::publishSubtitle(const SubtitleSource& sub, bool select)
{
    if (!m_server.running() && !m_server.start(m_channel.device().address))
        return -1;
    const int id = m_nextTextId++;
    // Fetched and turned into WebVTT when the device asks for it.
    const QUrl url = sub.url;
    const SubtitleOpener opener = m_subtitleOpener;
    const QUrl served = m_server.publish(QStringLiteral("sub/%1.vtt").arg(id), "text/vtt; charset=utf-8", [opener, url]() -> ByteReaderPtr {
        ByteReaderPtr r = opener ? opener(url) : nullptr;
        if (!r)
            return nullptr;
        QByteArray raw;
        QByteArray chunk(64 * 1024, Qt::Uninitialized);
        for (;;) {
            const qint64 n = r->read(chunk.data(), chunk.size());
            if (n < 0)
                return nullptr;
            if (n == 0)
                break;
            raw.append(chunk.constData(), n);
            if (raw.size() > kMaxSubtitleBytes)
                return nullptr;
        }
        return std::make_unique<BufferReader>(toWebVtt(raw));
    });
    QString label = sub.label.isEmpty() ? sub.language : sub.label;
    if (label.isEmpty())
        label = QFileInfo(url.path()).completeBaseName();
    m_textTracks.append({id, served, sub.language, label});
    if (select) {
        // One subtitle at a time: the new one replaces any other.
        m_active.removeIf([this](int t) {
            return std::any_of(m_textTracks.cbegin(), m_textTracks.cend(), [t](const TextTrack& x) { return x.id == t; });
        });
        m_active << id;
    }
    return id;
}

void CastTarget::sendLoad()
{
    m_loadPending = false;
    QJsonArray tracks;
    for (const TextTrack& t : std::as_const(m_textTracks))
        tracks.append(QJsonObject{{"trackId", t.id},
                                  {"type", "TEXT"},
                                  {"subtype", "SUBTITLES"},
                                  {"trackContentId", t.url.toString(QUrl::FullyEncoded)},
                                  {"trackContentType", "text/vtt"},
                                  {"name", t.label},
                                  {"language", t.language}});
    const QByteArray type = m_cast.contentType.isEmpty()
        ? CastServer::contentTypeFor(m_cast.direct.isEmpty() ? m_cast.name : m_cast.direct.path())
        : m_cast.contentType;
    QJsonObject media{{"contentId", m_mediaUrl.toString(QUrl::FullyEncoded)},
                      {"contentUrl", m_mediaUrl.toString(QUrl::FullyEncoded)},
                      {"streamType", m_cast.live ? "LIVE" : "BUFFERED"},
                      {"contentType", QString::fromLatin1(type)},
                      {"metadata", QJsonObject{{"type", 0}, {"metadataType", 0}, {"title", m_source.title}}},
                      {"tracks", tracks}};
    QJsonArray active;
    for (int id : std::as_const(m_active))
        active.append(id);
    QJsonObject load{{"type", "LOAD"}, {"media", media}, {"autoplay", true}, {"currentTime", m_start},
                     {"activeTrackIds", active}};
    if (!m_channel.sessionId().isEmpty())
        load.insert("sessionId", m_channel.sessionId());
    m_loadRequest = m_channel.sendMedia(load);
    qCInfo(lcTargets) << "Cast: loading on the device," << (m_cast.direct.isEmpty() ? "served from here" : "its own link");
}

void CastTarget::onMedia(const QJsonObject& m)
{
    const QString type = m.value("type").toString();
    if (type == QLatin1String("MEDIA_STATUS")) {
        const QJsonArray all = m.value("status").toArray();
        if (all.isEmpty()) {
            // Nothing loaded on the TV any more: stopped there.
            if (m_mediaSessionId >= 0 && m_state != PlaybackState::Idle && m_state != PlaybackState::Loading) {
                m_mediaSessionId = -1;
                m_state = PlaybackState::Idle;
                m_ticker.stop();
                emit stateChanged(m_state);
            }
            return;
        }
        applyStatus(all.first().toObject());
        return;
    }
    if ((type == QLatin1String("LOAD_FAILED") || type == QLatin1String("LOAD_CANCELLED"))
        && m.value("requestId").toInt() == m_loadRequest) {
        m_state = PlaybackState::Idle;
        m_ticker.stop();
        emit errorOccurred(PlaybackError::UnsupportedFile,
                           tr("%1 could not play this video. Its format may be one the TV does not support.").arg(name()));
        emit stateChanged(m_state);
        return;
    }
    if (type == QLatin1String("INVALID_REQUEST") || type == QLatin1String("INVALID_PLAYER_STATE"))
        qCInfo(lcTargets).noquote() << "Cast:" << type << m.value("reason").toString();
}

void CastTarget::applyStatus(const QJsonObject& st)
{
    const int session = st.value("mediaSessionId").toInt(-1);
    if (session >= 0)
        m_mediaSessionId = session;
    const QJsonObject media = st.value("media").toObject();
    if (media.contains("duration")) {
        const double d = media.value("duration").toDouble(0);
        emit durationChanged(d > 0 ? d : 0);
    }
    if (media.contains("tracks") || st.contains("activeTrackIds")) {
        if (st.contains("activeTrackIds")) {
            m_active.clear();
            for (const QJsonValue& v : st.value("activeTrackIds").toArray())
                m_active << v.toInt();
        }
        if (media.contains("tracks")) {
            m_tracks.clear();
            for (const QJsonValue& v : media.value("tracks").toArray()) {
                const QJsonObject t = v.toObject();
                Track track;
                track.type = trackType(t.value("type").toString());
                track.id = t.value("trackId").toInt();
                track.title = t.value("name").toString();
                track.language = t.value("language").toString();
                track.external = track.id >= 1000;
                m_tracks << track;
            }
        }
        for (Track& t : m_tracks)
            t.selected = m_active.contains(t.id);
        emit tracksChanged(m_tracks);
    }
    if (st.contains("playbackRate"))
        m_rate = st.value("playbackRate").toDouble(1.0);
    if (st.contains("currentTime")) {
        m_position = st.value("currentTime").toDouble();
        m_since.start();
        emit positionChanged(m_position);
    }
    const QString player = st.value("playerState").toString();
    PlaybackState next = m_state;
    bool buffering = false;
    if (player == QLatin1String("PLAYING")) {
        next = PlaybackState::Playing;
    } else if (player == QLatin1String("PAUSED")) {
        next = PlaybackState::Paused;
    } else if (player == QLatin1String("BUFFERING")) {
        next = m_state == PlaybackState::Loading ? PlaybackState::Loading : PlaybackState::Playing;
        buffering = true;
    } else if (player == QLatin1String("IDLE")) {
        const QString reason = st.value("idleReason").toString();
        if (reason == QLatin1String("FINISHED")) {
            next = PlaybackState::Ended;
        } else if (reason == QLatin1String("ERROR")) {
            next = PlaybackState::Idle;
            emit errorOccurred(PlaybackError::UnsupportedFile,
                               tr("%1 stopped: it could not play this video.").arg(name()));
        } else if (reason == QLatin1String("CANCELLED") || reason == QLatin1String("INTERRUPTED")) {
            next = PlaybackState::Idle;
        }
    }
    if (buffering != m_buffering) {
        m_buffering = buffering;
        emit bufferingChanged(buffering, 0);
    }
    if (next != m_state) {
        m_state = next;
        if (m_state == PlaybackState::Playing) {
            m_ticker.start();
            m_poll.start();
        } else {
            m_ticker.stop();
        }
        if (m_state == PlaybackState::Idle)
            m_poll.stop();
        emit stateChanged(m_state);
    }
}

void CastTarget::tick()
{
    if (m_state != PlaybackState::Playing || m_buffering || !m_since.isValid())
        return;
    emit positionChanged(m_position + m_rate * m_since.elapsed() / 1000.0);
}

void CastTarget::play()
{
    if (m_mediaSessionId >= 0)
        m_channel.sendMedia({{"type", "PLAY"}, {"mediaSessionId", m_mediaSessionId}});
}

void CastTarget::pause()
{
    if (m_mediaSessionId >= 0)
        m_channel.sendMedia({{"type", "PAUSE"}, {"mediaSessionId", m_mediaSessionId}});
}

void CastTarget::stop()
{
    ++m_generation;
    m_loadPending = false;
    if (m_mediaSessionId >= 0)
        m_channel.sendMedia({{"type", "STOP"}, {"mediaSessionId", m_mediaSessionId}});
    m_mediaSessionId = -1;
    m_ticker.stop();
    m_poll.stop();
    if (m_state != PlaybackState::Idle) {
        m_state = PlaybackState::Idle;
        emit stateChanged(m_state);
    }
}

void CastTarget::seek(double seconds)
{
    if (m_mediaSessionId < 0)
        return;
    m_channel.sendMedia({{"type", "SEEK"}, {"mediaSessionId", m_mediaSessionId}, {"currentTime", seconds}});
    // Shown at once; the device's status corrects it.
    m_position = seconds;
    m_since.start();
    emit positionChanged(seconds);
}

void CastTarget::sendTracks()
{
    if (m_mediaSessionId < 0)
        return;
    QJsonArray active;
    for (int id : std::as_const(m_active))
        active.append(id);
    m_channel.sendMedia({{"type", "EDIT_TRACKS_INFO"}, {"mediaSessionId", m_mediaSessionId}, {"activeTrackIds", active}});
}

void CastTarget::setAudioTrack(int id)
{
    m_active.removeIf([this](int t) {
        return std::any_of(m_tracks.cbegin(), m_tracks.cend(), [t](const Track& x) { return x.id == t && x.type == Track::Type::Audio; });
    });
    m_active << id;
    sendTracks();
}

void CastTarget::setSubtitleTrack(int id)
{
    m_active.removeIf([this](int t) {
        return std::any_of(m_tracks.cbegin(), m_tracks.cend(), [t](const Track& x) { return x.id == t && x.type == Track::Type::Subtitle; });
    });
    if (id >= 0)
        m_active << id;
    sendTracks();
}

void CastTarget::addSubtitleTrack(const SubtitleSource& subtitle)
{
    // Before the device has the item: part of the LOAD. After: the device
    // only takes tracks with a LOAD, so the item loads again where it is.
    const int id = publishSubtitle(subtitle, subtitle.select);
    if (id < 0 || m_loadPending || m_mediaSessionId < 0)
        return;
    m_start = m_position + (m_since.isValid() && m_state == PlaybackState::Playing ? m_since.elapsed() / 1000.0 : 0);
    sendLoad();
}

void CastTarget::addExternalSubtitle(const QUrl& url)
{
    SubtitleSource s;
    s.url = url;
    s.select = true;
    addSubtitleTrack(s);
}

void CastTarget::setSpeed(double factor)
{
    m_rate = factor;
    if (m_mediaSessionId >= 0)
        m_channel.sendMedia({{"type", "SET_PLAYBACK_RATE"}, {"mediaSessionId", m_mediaSessionId}, {"playbackRate", factor}});
}

void CastTarget::setVolume(double volume)
{
    m_volume = std::clamp(volume, 0.0, 100.0);  // a TV does not boost past its own full volume
    if (m_channel.isOpen())
        m_channel.sendReceiver({{"type", "SET_VOLUME"}, {"volume", QJsonObject{{"level", m_volume / 100.0}}}});
}

void CastTarget::setMuted(bool muted)
{
    m_muted = muted;
    if (m_channel.isOpen())
        m_channel.sendReceiver({{"type", "SET_VOLUME"}, {"volume", QJsonObject{{"muted", muted}}}});
}

} // namespace cj::cast
