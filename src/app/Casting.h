#pragma once
// Casting for the window: the Cast devices on this network, and moving
// playback to one of them and back (PlaybackSession::setTarget). It decides
// how each kind of source reaches the TV (CastMedia): a plain web link goes
// as it is; torrents, local files, archives, Usenet posts and links with
// credentials are served by this app, to that TV only.

#include "CastDiscovery.h"
#include "CastTarget.h"

#include <QObject>
#include <QPointer>
#include <QVariantList>

#include <memory>

namespace cj {

class PackedTransport;
class PlaybackSession;
class PlaybackTarget;
class ScopedHttp;
class TorrentTransport;

class Casting : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
    Q_PROPERTY(bool searching READ searching NOTIFY devicesChanged)
    Q_PROPERTY(bool active READ active NOTIFY activeChanged)
    Q_PROPERTY(bool connecting READ connecting NOTIFY activeChanged)
    Q_PROPERTY(QString deviceName READ deviceName NOTIFY activeChanged)
    Q_PROPERTY(QString deviceId READ deviceId NOTIFY activeChanged)

public:
    Casting(PlaybackSession& session, PlaybackTarget& local, TorrentTransport* torrents, PackedTransport* packed,
            ScopedHttp* http, QObject* parent = nullptr);
    ~Casting() override;

    QVariantList devices() const;
    bool searching() const { return m_discovery.searching(); }
    bool active() const { return m_active; }
    bool connecting() const { return m_active && !m_ready; }
    QString deviceName() const { return m_active ? m_target->name() : QString(); }
    QString deviceId() const { return m_active ? m_target->device().id : QString(); }

    // Looks for devices for the next 30 seconds (the Cast menu is open).
    Q_INVOKABLE void search();
    Q_INVOKABLE void stopSearch();
    // Plays on that device from here on; what plays now moves there.
    Q_INVOKABLE void castTo(const QString& deviceId);
    // Back to this computer, where the TV was.
    Q_INVOKABLE void stopCasting();

    // How a source reaches the TV. Runs on a worker thread.
    cast::CastMedia mediaFor(const PlayableSource& source) const;

    cast::CastDiscovery& discovery() { return m_discovery; }
    cast::CastTarget& target() { return *m_target; }

signals:
    void devicesChanged();
    void activeChanged();
    // A line for the screen: "Casting to Living Room TV", "Lost ...".
    void notice(const QString& message, bool isError);

private:
    void backHere(const QString& why);

    PlaybackSession& m_session;
    PlaybackTarget& m_local;
    TorrentTransport* m_torrents;
    PackedTransport* m_packed;
    ScopedHttp* m_http;
    cast::CastDiscovery m_discovery;
    std::unique_ptr<cast::CastTarget> m_target;
    bool m_active = false;
    bool m_ready = false;
};

} // namespace cj
