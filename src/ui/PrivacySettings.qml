import QtQuick

SettingsGroup {
    title: "Privacy"
    SettingNote { text: "Corporal Jackie does not conceal your IP address. Peers, trackers and third-party services may receive your IP address and activity data. These settings control external connections and apply immediately. See PRIVACY.md in the Legal & Privacy folder for full disclosure."; bottomPadding: Theme.s(10) }
    SettingSwitch {
        title: "Enable built-in add-ons"
        detail: "WikiMaze (hosted on Vercel) and Public Domain Movies (hosted by Stremio) receive your IP address and relevant browsing and search requests. Disabling this option removes both add-ons."
        store: preferences; key: "useCatalogAddon"
    }
    SettingSwitch {
        title: "Enable DHT and local peer discovery"
        detail: "Find additional peers by sharing your IP address and torrent identifier over the internet and local network."
        store: preferences; key: "useDht"
    }
    SettingSwitch {
        title: "Enable public trackers"
        detail: "Use eight public trackers for peer discovery. Trackers receive your IP address and torrent identifier. Trackers included in magnet links are unaffected by this setting."
        store: preferences; key: "usePublicTrackers"
    }
    SettingSwitch {
        title: "Enable automatic port forwarding (UPnP / NAT-PMP)"
        detail: "Allows more peers to connect to you through your router."
        store: preferences; key: "usePortMapping"
    }
}
