#pragma once
// Plays files packed in archives (RAR, ZIP, TAR) and Usenet posts (NZB) in
// mpv: registers a "cjpack://" protocol with mpv's stream callback API, as
// TorrentTransport does for torrents, and serves it from the readers in
// Archives.h and Usenet.h. No local server and no unpacking to disk: mpv
// reads the video's bytes straight out of the volumes.
//
// What to open is a PackPlan, made from an add-on's stream (rarUrls,
// zipUrls, tarUrls, nzbUrl + servers) or from a local archive the person
// opens. A source's origin carries the plan ("cjpack:" + JSON) so the item
// can be opened again; its url is cjpack://<id>, which names the plan here.

#include "ByteReader.h"
#include "PackPlan.h"
#include "PlaybackTypes.h"

#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QObject>
#include <QUrl>

#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

struct mpv_handle;
struct mpv_stream_cb_info;

namespace cj {

class PackedTransport : public QObject
{
    Q_OBJECT

public:
    // A web link opened as a reader, with the headers the link needs (the
    // app passes ScopedHttp's, which keeps them on their own server).
    using WebOpener = std::function<ByteReaderPtr(const QUrl& url)>;

    explicit PackedTransport(WebOpener openWeb, QObject* parent = nullptr);
    ~PackedTransport() override;

    bool registerWith(mpv_handle* mpv);

    // "cjpack:{...}" (a source's origin), or a local archive (a path or a
    // file:// link to x.rar, x.part1.rar, x.zip or x.tar): a cjpack://
    // source. Anything else: nothing.
    std::optional<PlayableSource> resolve(const QString& input);
    // A plan made from an add-on's stream: the source to play.
    PlayableSource sourceFor(const PackPlan& plan, const QString& title);

    // The item the player is on. Opens for any other plan give up.
    void setCurrent(const QUrl& url);
    void abort();

    // The packed file for a cjpack:// link, as a reader (blocks while the
    // archive is indexed or the first article arrives). For casting.
    ByteReaderPtr openReader(const QUrl& url, QString* why, QString* fileName = nullptr);

    // How much memory a Usenet stream keeps (the light version keeps less).
    void setUsenetCacheBytes(qint64 bytes) { m_usenetCache = bytes; }

    // A cjpack:// link's plan id.
    static QString idOf(const QUrl& url);

signals:
    // Opening the current item failed for a reason the user should see.
    // Emitted from mpv's thread.
    void openFailed(cj::PlaybackError error, const QString& message, const QUrl& source);
    void statusChanged(const cj::StreamStatus& status);

public:
    struct OpenState;  // one play's readers, to cancel them together

private:
    static int openCallback(void* self, char* uri, mpv_stream_cb_info* info);
    int open(const char* uri, mpv_stream_cb_info* info);
    std::optional<PackPlan> planFor(const QUrl& url) const;
    ByteReaderPtr openPlan(const PackPlan& plan, const std::shared_ptr<OpenState>& state, QString* why,
                           PlaybackError* kind, QString* fileName = nullptr);
    std::shared_ptr<OpenState> stateFor(const QUrl& url);

    WebOpener m_openWeb;
    qint64 m_usenetCache = 96ll * 1024 * 1024;
    mutable std::mutex m_mutex;
    QHash<QString, PackPlan> m_plans;   // id -> plan
    QUrl m_current;
    QHash<QString, std::weak_ptr<OpenState>> m_states;  // plan id -> its readers
    bool m_aborted = false;
};

} // namespace cj
