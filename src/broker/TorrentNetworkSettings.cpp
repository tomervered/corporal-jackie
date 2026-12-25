#include "BrokerEngine.h"

#include <QHostAddress>
#include <QUrl>

namespace cj {
namespace broker_detail {

namespace {

// Takes the trackers `unwanted` says yes to out of `atp`, with their tiers.
template <typename Unwanted>
void dropTrackers(lt::add_torrent_params& atp, Unwanted unwanted)
{
    std::vector<std::string> trackers;
    std::vector<int> tiers;
    for (std::size_t i = 0; i < atp.trackers.size(); ++i) {
        if (unwanted(atp.trackers[i]))
            continue;
        trackers.push_back(atp.trackers[i]);
        if (i < atp.tracker_tiers.size())
            tiers.push_back(atp.tracker_tiers[i]);
    }
    atp.trackers = std::move(trackers);
    atp.tracker_tiers = std::move(tiers);
}

} // namespace

void setNetworkChoices(lt::settings_pack& pack, const BrokerSettings& s, bool open)
{
    pack.set_bool(lt::settings_pack::enable_dht, open && s.dht);
    pack.set_bool(lt::settings_pack::enable_lsd, open && s.localDiscovery);
    pack.set_bool(lt::settings_pack::enable_upnp, open && s.portMapping);
    pack.set_bool(lt::settings_pack::enable_natpmp, open && s.portMapping);
}

lt::settings_pack sessionPack(const BrokerSettings& s, bool uploads)
{
    lt::settings_pack pack;
    pack.set_str(lt::settings_pack::user_agent, "CorporalJackie/0.1 libtorrent/" LIBTORRENT_VERSION);
    const std::string port = std::to_string(s.listenPort);
    pack.set_str(lt::settings_pack::listen_interfaces,
                 s.loopbackOnly ? "127.0.0.1:" + port : "0.0.0.0:" + port + ",[::]:" + port);
    setNetworkChoices(pack, s, !s.loopbackOnly);
    // We call peers over TCP only. In the benchmark's slow swarm, outgoing
    // uTP connections timed out or crawled, and playback stalled 3-7 s where
    // TCP stalled 1 s. Peers may still call us over uTP.
    pack.set_bool(lt::settings_pack::enable_outgoing_utp, false);
    pack.set_bool(lt::settings_pack::enable_incoming_utp, s.utp);
    pack.set_int(lt::settings_pack::connections_limit, s.connectionsLimit);
    pack.set_int(lt::settings_pack::download_rate_limit, s.downloadLimit);
    pack.set_int(lt::settings_pack::upload_rate_limit, s.uploadLimit);
    UploadGuard::apply(pack, uploads);
    return pack;
}

// Adds the open trackers to a public torrent, or takes them off a private one
// or when the user turned them off. t.mutex must be held and the metadata
// known. Off removes every tracker in the built-in list, even one the link
// also names: the choice is about the app's own trackers, and a link that
// needs its tracker still has the DHT, its other trackers and peers.
void Engine::syncOpenTrackers(Torrent& t)
{
    if (!t.info)
        return;
    if (t.info->priv() || !publicTrackers) {
        lt::add_torrent_params own;
        for (const lt::announce_entry& e : t.handle.trackers()) {
            own.trackers.push_back(e.url);
            own.tracker_tiers.push_back(e.tier);
        }
        const std::size_t before = own.trackers.size();
        dropExtraTrackers(own);
        if (own.trackers.size() != before) {
            std::vector<lt::announce_entry> keep;
            for (std::size_t i = 0; i < own.trackers.size(); ++i) {
                lt::announce_entry e(own.trackers[i]);
                e.tier = std::uint8_t(own.tracker_tiers[i]);
                keep.push_back(e);
            }
            t.handle.replace_trackers(keep);
            qCInfo(lcBroker).noquote() << QString::fromStdString(t.id)
                                       << (t.info->priv() ? "is private: open trackers removed" : "open trackers removed");
        }
    } else {
        for (const std::string& tracker : extraTrackers)
            t.handle.add_tracker(lt::announce_entry(tracker));
    }
}

void Engine::applyNetwork(const BrokerSettings& s)
{
    const bool trackersChanged = publicTrackers.exchange(s.publicTrackers) != s.publicTrackers;
    if (!settings.loopbackOnly && m_session) {
        lt::settings_pack pack;
        setNetworkChoices(pack, s);
        m_session->apply_settings(std::move(pack));
    }
    if (m_session) {
        // Before the settings, so no request slips through while they apply.
        if (!s.upload)
            uploadGuard->setAllowed(false);
        lt::settings_pack pack;
        UploadGuard::apply(pack, s.upload || uploadGuard->anySharing());
        m_session->apply_settings(std::move(pack));
        uploadGuard->setAllowed(s.upload);
    }
    qCInfo(lcBroker).noquote() << "Network choices: DHT" << s.dht << "LAN discovery" << s.localDiscovery
                               << "port mapping" << s.portMapping << "open trackers" << s.publicTrackers
                               << "uploads" << s.upload;
    if (!trackersChanged)
        return;
    std::vector<std::shared_ptr<Torrent>> torrents;
    {
        std::lock_guard lock(m_mutex);
        for (auto& [id, t] : m_torrents)
            torrents.push_back(t);
    }
    for (const auto& t : torrents) {
        std::lock_guard lock(t->mutex);
        if (t->hasMetadata)
            syncOpenTrackers(*t);
    }
}

void Engine::setSharing(const std::string& id, bool on)
{
    if (!on)
        uploadGuard->setSharing(id, false);
    if (m_session) {
        lt::settings_pack pack;
        UploadGuard::apply(pack, uploadGuard->allowed() || on || uploadGuard->anySharing());
        m_session->apply_settings(std::move(pack));
    }
    if (on)
        uploadGuard->setSharing(id, true);
    qCInfo(lcBroker) << "Sharing one torrent:" << (on ? "on" : "off");
}

void Engine::dropExtraTrackers(lt::add_torrent_params& atp) const
{
    dropTrackers(atp, [this](const std::string& url) {
        return std::find(extraTrackers.begin(), extraTrackers.end(), url) != extraTrackers.end()
            || std::find(std::begin(kPublicTrackers), std::end(kPublicTrackers), url) != std::end(kPublicTrackers);
    });
}

bool isHomeNetworkUrl(const std::string& url)
{
    const QUrl parsed(QString::fromStdString(url));
    QString host = parsed.host().toLower();  // no brackets around IPv6
    if (host.endsWith(QLatin1Char('.')))
        host.chop(1);
    if (!parsed.isValid() || host.isEmpty())
        return true;  // libtorrent could not use it either
    QHostAddress address;
    if (address.setAddress(host)) {
        bool mapped = false;
        const quint32 v4 = address.toIPv4Address(&mapped);  // also ::ffff:a.b.c.d
        if (mapped) {
            const QHostAddress a(v4);
            static const QList<QPair<QHostAddress, int>> home = {
                QHostAddress::parseSubnet(QStringLiteral("0.0.0.0/8")),
                QHostAddress::parseSubnet(QStringLiteral("10.0.0.0/8")),
                QHostAddress::parseSubnet(QStringLiteral("100.64.0.0/10")),  // the provider's shared space
                QHostAddress::parseSubnet(QStringLiteral("127.0.0.0/8")),
                QHostAddress::parseSubnet(QStringLiteral("169.254.0.0/16")),
                QHostAddress::parseSubnet(QStringLiteral("172.16.0.0/12")),
                QHostAddress::parseSubnet(QStringLiteral("192.168.0.0/16")),
                QHostAddress::parseSubnet(QStringLiteral("224.0.0.0/3")),    // multicast and reserved
            };
            return std::any_of(home.begin(), home.end(), [&](const auto& net) { return a.isInSubnet(net); });
        }
        return address.isLoopback() || address.isLinkLocal() || address.isSiteLocal()
            || address.isUniqueLocalUnicast() || address.isMulticast() || address == QHostAddress::AnyIPv6;
    }
    static const QStringList homeSuffixes = {
        QStringLiteral(".localhost"), QStringLiteral(".local"), QStringLiteral(".lan"),
        QStringLiteral(".home"), QStringLiteral(".home.arpa"), QStringLiteral(".internal"),
    };
    return !host.contains(QLatin1Char('.'))
        || std::any_of(homeSuffixes.begin(), homeSuffixes.end(), [&](const QString& s) { return host.endsWith(s); });
}

int dropHomeNetworkHosts(lt::add_torrent_params& atp)
{
    const auto hosts = [&atp] { return atp.trackers.size() + atp.url_seeds.size(); };
    const auto before = hosts();
    dropTrackers(atp, isHomeNetworkUrl);
    atp.url_seeds.erase(std::remove_if(atp.url_seeds.begin(), atp.url_seeds.end(), isHomeNetworkUrl), atp.url_seeds.end());
    return int(before - hosts());
}

} // namespace broker_detail
} // namespace cj
