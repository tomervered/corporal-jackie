#include "Casting.h"

#include "FileReader.h"
#include "LinkRules.h"
#include "Logging.h"
#include "PackedTransport.h"
#include "PickedFile.h"
#include "PlaybackSession.h"
#include "ScopedHttp.h"
#include "TorrentTransport.h"

#include <QFileInfo>

namespace cj {

using cast::CastMedia;

namespace {

constexpr qint64 kMaxSubtitleBytes = 20 * 1024 * 1024;

bool needsCredentials(const PlayableSource& s)
{
    return !s.headers.isEmpty() || !s.url.userName().isEmpty() || !s.url.password().isEmpty();
}

CastMedia failed(const QString& why)
{
    CastMedia m;
    m.error = why;
    return m;
}

} // namespace

Casting::Casting(PlaybackSession& session, PlaybackTarget& local, TorrentTransport* torrents, PackedTransport* packed,
                 ScopedHttp* http, QObject* parent)
    : QObject(parent)
    , m_session(session)
    , m_local(local)
    , m_torrents(torrents)
    , m_packed(packed)
    , m_http(http)
{
    auto subtitles = [http](const QUrl& url) -> ByteReaderPtr {
        if (url.isLocalFile())
            return FileReader::openPath(url.toLocalFile());
        return http && links::isWebLink(url) ? http->openReader(url, {}, kMaxSubtitleBytes) : nullptr;
    };
    m_target = std::make_unique<cast::CastTarget>([this](const PlayableSource& s) { return mediaFor(s); }, subtitles);
    connect(&m_discovery, &cast::CastDiscovery::devicesChanged, this, &Casting::devicesChanged);
    connect(&m_discovery, &cast::CastDiscovery::searchingChanged, this, &Casting::devicesChanged);
    connect(m_target.get(), &cast::CastTarget::lost, this, [this](const QString& why) {
        if (m_active)
            backHere(tr("Casting stopped: %1").arg(why));
    });
    connect(m_target.get(), &cast::CastTarget::deviceReady, this, [this] {
        if (m_active && !m_ready) {
            m_ready = true;
            emit activeChanged();
        }
    });
}

Casting::~Casting()
{
    if (m_active) {
        m_session.setTarget(&m_local);
        m_target->disconnectDevice(false);
    }
}

QVariantList Casting::devices() const
{
    QVariantList out;
    for (const cast::Device& d : m_discovery.devices())
        out << QVariantMap{{"id", d.id}, {"name", d.name}, {"model", d.model}};
    return out;
}

void Casting::search() { m_discovery.search(); }
void Casting::stopSearch() { m_discovery.stop(); }

void Casting::castTo(const QString& deviceId)
{
    const auto device = m_discovery.device(deviceId);
    if (!device)
        return;
    if (m_active && m_target->device().id == deviceId)
        return;
    m_target->connectTo(*device);
    m_active = true;
    m_ready = false;
    m_session.setTarget(m_target.get());
    m_discovery.stop();
    emit activeChanged();
    emit notice(tr("Casting to %1").arg(device->name), false);
}

void Casting::stopCasting()
{
    if (!m_active)
        return;
    backHere({});
}

void Casting::backHere(const QString& why)
{
    m_active = false;
    m_ready = false;
    m_session.setTarget(&m_local);  // the item goes on here, where the TV was
    m_target->disconnectDevice(why.isEmpty());
    emit activeChanged();
    if (!why.isEmpty())
        emit notice(why, true);
}

CastMedia Casting::mediaFor(const PlayableSource& s) const
{
    CastMedia m;
    switch (s.kind) {
    case PlayableSource::Kind::Http: {
        if (!needsCredentials(s)) {
            m.direct = s.url;  // the TV asks the server itself; nothing goes through here
            m.name = s.url.fileName();
            return m;
        }
        // The credentials stay here: the TV asks this app, which asks the
        // link's server. Everything beside the link (an HLS playlist's
        // segments) is reached the same way.
        ScopedHttp* http = m_http;
        const QUrl url = s.url;
        const QMap<QString, QString> headers = s.headers;
        QUrl folder = url;
        folder.setQuery(QString());
        folder.setFragment(QString());
        folder.setPath(url.path().left(url.path().lastIndexOf(QLatin1Char('/')) + 1));
        m.name = url.fileName();
        m.treeFirst = url.toString(QUrl::FullyEncoded).mid(folder.toString(QUrl::FullyEncoded).size());
        m.openTree = [http, folder, headers, url](const QString& rest) -> ByteReaderPtr {
            // Only below the link's own folder, on its own server: "..", also
            // spelled %2e%2e, is resolved before the check.
            QUrl target = QUrl(folder.toString(QUrl::FullyEncoded) + rest);
            target.setPath(target.path(QUrl::FullyDecoded));
            target = target.adjusted(QUrl::NormalizePathSegments);
            if (!target.isValid() || target.scheme() != url.scheme() || target.host() != url.host()
                || target.port() != url.port() || !target.path().startsWith(folder.path()) || target.path() == folder.path())
                return nullptr;
            QUrl withLogin = target;
            withLogin.setUserInfo(url.userInfo());
            return http ? http->openReader(withLogin, headers) : nullptr;
        };
        return m;
    }
    case PlayableSource::Kind::Torrent: {
        if (!m_torrents)
            return failed(tr("Torrents can't be cast here."));
        TorrentTransport* torrents = m_torrents;
        const QUrl url = s.url;
        QString why;
        m.first = torrents->openReader(url, &m.name, &why);
        if (!m.first)
            return failed(why);
        m.open = [torrents, url]() -> ByteReaderPtr {
            QString name, why;
            return torrents->openReader(url, &name, &why);
        };
        return m;
    }
    case PlayableSource::Kind::Archive:
    case PlayableSource::Kind::Usenet: {
        if (!m_packed)
            return failed(tr("This video can't be cast."));
        PackedTransport* packed = m_packed;
        const QUrl url = s.url;
        QString why;
        m.first = packed->openReader(url, &why, &m.name);
        if (!m.first)
            return failed(why);
        m.open = [packed, url]() -> ByteReaderPtr {
            QString why;
            return packed->openReader(url, &why);
        };
        return m;
    }
    case PlayableSource::Kind::LocalFile: {
        // A path, or on Android a document the person picked ("content:"),
        // which QFile opens by its whole link.
        const QString path = pickedPath(s.url);
        m.name = s.url.isLocalFile() ? QFileInfo(path).fileName() : QString();
        if (m.name.isEmpty())
            m.name = QStringLiteral("video");
        m.first = FileReader::openPath(path);
        if (!m.first)
            return failed(tr("Could not open %1.").arg(m.name));
        m.open = [path] { return FileReader::openPath(path); };
        return m;
    }
    }
    return failed(tr("This video can't be cast."));
}

} // namespace cj
