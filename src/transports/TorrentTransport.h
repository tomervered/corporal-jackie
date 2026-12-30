#pragma once
// Plays torrents in mpv with no local HTTP server: registers a "torrent://"
// protocol through mpv's stream callback API and answers mpv's open, read,
// seek, size, cancel and close calls from the stream broker.
//
// Stream URLs are torrent://<info hash>/<file index>, or torrent://<info hash>
// for the largest file. The two parts match the future HTTP path
// /stream/<info hash>/<file index>, so the Cast transport can reuse them.

#include "BrokerTypes.h"
#include "ByteReader.h"
#include "PlaybackTypes.h"

#include <QHash>
#include <QObject>
#include <QUrl>

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

struct mpv_handle;
struct mpv_stream_cb_info;

namespace cj {

class StreamBroker;
class StreamHandle;

class TorrentTransport : public QObject
{
    Q_OBJECT

public:
    explicit TorrentTransport(const BrokerSettings& settings, QObject* parent = nullptr);
    ~TorrentTransport() override;

    // Adds the torrent:// protocol to an initialized mpv instance. The
    // transport must outlive that instance.
    bool registerWith(mpv_handle* mpv);

    // A magnet link, a 40-character info hash, a .torrent file or a
    // torrent:// URL becomes a playable torrent:// source. Anything else:
    // nothing. Remembers the magnet's trackers and peers for the open.
    std::optional<PlayableSource> resolve(const QString& input);

    // The item the player is on now. Opens and reads for any other torrent
    // stop waiting at once (an item switch or stop mid-buffer).
    void setCurrent(const QUrl& url);

    // Makes every open and read give up now. Call before mpv is destroyed:
    // mpv waits for its open streams, and those may be waiting for peers.
    void abort();

    // The video's real length, once the player knows it: sharpens the read-ahead.
    void setDuration(double seconds);

    // Started on first use, so people who never open a torrent never get a
    // firewall prompt or an open port.
    StreamBroker& broker();
    // Whether broker() has started the engine (for tests and the log).
    bool engineStarted();

    // What the engine may reach out to (torrents at all, uploads, DHT, LAN
    // discovery, port mapping, open trackers: the same fields of BrokerSettings). Applies at once to a
    // running engine, and is what a later start uses. Callable from any thread.
    void setNetwork(const BrokerSettings& settings);

    // The disk cache: what it uses, and emptying it of everything not being
    // watched. Blocking (walks the folder); call off the UI thread.
    qint64 cacheUsage() const;
    void clearCache();

    static QString infoHashOf(const QUrl& torrentUrl);

    // A torrent:// file as a reader, for a Cast device: blocks like mpv's
    // open (finding peers, the file list), with the same rules (torrents
    // must be on; moving to another item cancels it). nullptr and *why on
    // failure. *fileName gets the file's name.
    ByteReaderPtr openReader(const QUrl& url, QString* fileName, QString* why);

    // Tests: the engine listens on 127.0.0.1 only.
    bool loopbackOnly() const { return m_settings.loopbackOnly; }

signals:
    // Twice a second while a torrent is the current item. Emitted from a
    // worker thread (libtorrent calls can block), so connections are queued.
    void statusChanged(const cj::StreamStatus& status);

    // Opening the current torrent failed for a reason the user should see
    // (no peers, a torrent error). Emitted from mpv's thread, before mpv
    // reports its own, vaguer error.
    void openFailed(cj::PlaybackError error, const QString& message, const QUrl& source);

public:
    struct Stream;  // one stream mpv has open; defined in the .cpp

private:
    static int openCallback(void* self, char* uri, mpv_stream_cb_info* info);
    int open(const char* uri, mpv_stream_cb_info* info);
    // The steps of open(), in order.
    bool torrentsAllowed();
    // The URL the player is on, if it is this torrent. Empty otherwise.
    QUrl currentUrlFor(const QString& hash) const;
    // Blocks until the broker has the file or gives up (no peers, cancelled).
    std::shared_ptr<StreamHandle> openWithBroker(const QString& hash, int fileIndex, BrokerError* error);
    // Tells the user why, when the failed open was for what they are watching.
    void reportOpenFailure(const QString& hash, int fileIndex, BrokerError error);
    void giveStreamToMpv(const std::shared_ptr<StreamHandle>& handle, const QUrl& url, mpv_stream_cb_info* info);
    void statusLoop();
    void pollStatus();
    bool isCurrent(const StreamHandle& h) const;

    BrokerSettings m_settings;
    std::mutex m_brokerMutex;
    std::shared_ptr<StreamBroker> m_broker;
    std::thread m_statusThread;
    std::condition_variable m_statusWake;

    mutable std::mutex m_mutex;  // guards everything below
    QHash<QString, QString> m_requests;               // info hash -> what the user gave (magnet...)
    QString m_currentHash;
    QUrl m_currentUrl;
    double m_duration = 0;
    std::vector<std::weak_ptr<StreamHandle>> m_handles;
    QHash<QString, int> m_opening;                     // info hash -> opens in progress
    std::atomic<quint64> m_generation{0};
    std::atomic<bool> m_closing{false};
};

} // namespace cj
