#include "BrokerEngine.h"

#include <QHostAddress>
#include <QUrl>

namespace cj {
namespace broker_detail {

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
        pack.set_bool(lt::settings_pack::enable_dht, s.dht);
        pack.set_bool(lt::settings_pack::enable_lsd, s.localDiscovery);
        pack.set_bool(lt::settings_pack::enable_upnp, s.portMapping);
        pack.set_bool(lt::settings_pack::enable_natpmp, s.portMapping);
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
    const auto isExtra = [this](const std::string& url) {
        return std::find(extraTrackers.begin(), extraTrackers.end(), url) != extraTrackers.end()
            || std::find(std::begin(kPublicTrackers), std::end(kPublicTrackers), url) != std::end(kPublicTrackers);
    };
    std::vector<std::string> trackers;
    std::vector<int> tiers;
    for (std::size_t i = 0; i < atp.trackers.size(); ++i) {
        if (isExtra(atp.trackers[i]))
            continue;
        trackers.push_back(atp.trackers[i]);
        if (i < atp.tracker_tiers.size())
            tiers.push_back(atp.tracker_tiers[i]);
    }
    atp.trackers = std::move(trackers);
    atp.tracker_tiers = std::move(tiers);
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
    int dropped = 0;
    std::vector<std::string> trackers;
    std::vector<int> tiers;
    for (std::size_t i = 0; i < atp.trackers.size(); ++i) {
        if (isHomeNetworkUrl(atp.trackers[i])) {
            ++dropped;
            continue;
        }
        trackers.push_back(atp.trackers[i]);
        if (i < atp.tracker_tiers.size())
            tiers.push_back(atp.tracker_tiers[i]);
    }
    atp.trackers = std::move(trackers);
    atp.tracker_tiers = std::move(tiers);
    const auto seeds = atp.url_seeds.size();
    atp.url_seeds.erase(std::remove_if(atp.url_seeds.begin(), atp.url_seeds.end(), isHomeNetworkUrl), atp.url_seeds.end());
    return dropped + int(seeds - atp.url_seeds.size());
}

} // namespace broker_detail
} // namespace cj
