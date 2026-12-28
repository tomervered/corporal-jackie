#pragma once
// A Cast device as a playback target (docs/TARGET_CONTRACT.md): the TV
// decodes and shows the video, this app sends it the link and the commands.
// Plain web links go to the device as they are; everything else (torrents,
// local files, archives, Usenet, links that need credentials) is served to
// it by CastServer. Subtitles go as WebVTT tracks.
//
// Nothing "local only" is offered (no upscalers, crop, delays, equalizer):
// the TV draws the picture. The device's player plays what it supports:
// MP4, WebM, MKV and HLS with H.264, VP8/VP9, HEVC or AV1 where the device
// has them, AAC, MP3, Opus, Vorbis, FLAC and, on many TVs, AC-3/E-AC-3. A
// file it cannot play is reported as unsupported (no transcoding).

#include "ByteReader.h"
#include "CastChannel.h"
#include "CastServer.h"
#include "PlaybackTarget.h"

#include <QElapsedTimer>
#include <QJsonArray>
#include <QTimer>

#include <functional>
#include <atomic>
#include <thread>
#include <vector>
#include <optional>

namespace cj::cast {

// How a source reaches the device.
struct CastMedia
{
    QUrl direct;            // the device fetches this itself; or
    QString name;           // a file the server serves under this name
    std::function<ByteReaderPtr()> open;
    // A web link with credentials, relayed path by path (an HLS playlist
    // and its segments): open(rest) for the path below the link's folder.
    std::function<ByteReaderPtr(const QString& rest)> openTree;
    QString treeFirst;      // the link's own name and query
    ByteReaderPtr first;    // already open, from `open` (the device's first request gets it)
    QByteArray contentType; // empty: from the name
    bool live = false;
    QString error;          // set when the source cannot be cast
};

class CastTarget : public PlaybackTarget
{
    Q_OBJECT

public:
    // Runs on a worker thread and may block (finding a torrent's peers,
    // indexing an archive): the result comes back to load() when it is in.
    using MediaProvider = std::function<CastMedia(const PlayableSource&)>;
    // Opens a subtitle file (web or local) as a reader, for conversion.
    using SubtitleOpener = std::function<ByteReaderPtr(const QUrl&)>;

    CastTarget(MediaProvider media, SubtitleOpener subtitles, QObject* parent = nullptr);
    ~CastTarget() override;

    // Connects to the device and starts its media app; load() waits for it.
    void connectTo(const Device& device);
    // Stops casting: the TV's app closes when stopApp.
    void disconnectDevice(bool stopApp);
    bool connected() const { return m_channel.isOpen(); }
    Device device() const { return m_channel.device(); }

    QString name() const override;
    bool hasOwnVolume() const override { return true; }
    Capabilities capabilities() const override { return {}; }

    void load(const PlayableSource& source, double startSeconds) override;
    void play() override;
    void pause() override;
    void stop() override;
    void seek(double seconds) override;
    void setAudioTrack(int id) override;
    void setSubtitleTrack(int id) override;
    void addExternalSubtitle(const QUrl& url) override;
    void addExternalAudio(const QUrl&) override {}
    void addSubtitleTrack(const SubtitleSource& subtitle) override;
    void setSpeed(double factor) override;
    void setVolume(double volume) override;
    void setMuted(bool muted) override;

    CastServer& server() { return m_server; }

signals:
    // Connected, with the device's media player started.
    void deviceReady();
    // The device went away or another sender took it over.
    void lost(const QString& why);

private:
    void prepared(quint64 generation, std::shared_ptr<CastMedia> media);
    void sendLoad();
    void onMedia(const QJsonObject& message);
    void applyStatus(const QJsonObject& status);
    void sendTracks();
    int publishSubtitle(const SubtitleSource& subtitle, bool select);
    void tick();

    MediaProvider m_media;
    struct Worker
    {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> done;
    };
    std::vector<Worker> m_workers;
    quint64 m_generation = 0;
    SubtitleOpener m_subtitleOpener;
    CastChannel m_channel;
    CastServer m_server;

    // The item being cast.
    PlayableSource m_source;
    CastMedia m_cast;
    QUrl m_mediaUrl;
    double m_start = 0;
    bool m_loadPending = false;
    int m_loadRequest = 0;
    int m_mediaSessionId = -1;
    struct TextTrack { int id; QUrl url; QString language; QString label; };
    QList<TextTrack> m_textTracks;
    int m_nextTextId = 1000;   // the device's own tracks have small ids
    QList<int> m_active;       // trackIds on
    QList<Track> m_tracks;

    PlaybackState m_state = PlaybackState::Idle;
    double m_position = 0;
    double m_rate = 1.0;
    QElapsedTimer m_since;     // since m_position was reported
    QTimer m_ticker;           // position while playing
    QTimer m_poll;             // asks for the status now and then
    double m_volume = 100;
    bool m_muted = false;
    bool m_buffering = false;
    bool m_reportedEnd = false;
};

} // namespace cj::cast
