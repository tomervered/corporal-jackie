import QtQuick
import QtQuick.Controls.Basic
import "Notices.js" as Notices

// Shown on first run, and again for an install that predates it, until the
// person answers. Covers the window; nothing is contacted before the answer.
// The built-in add-ons' switch starts on (they come installed) and the rest
// start off, or as answered before when the screen asks again after gaining
// a question. The answer goes to `preferences`.
Rectangle {
    id: screen
    objectName: "privacyScreen"
    color: Theme.background

    // Keys and clicks stay here, away from the player and the pages below.
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; hoverEnabled: true; onWheel: wheel => wheel.accepted = true }
    // On a TV the arrows go on to the router, which moves the focus from
    // switch to switch (Tomer, 2026-12-14: the startup choices with the
    // remote or a gamepad).
    Keys.onPressed: event => event.accepted = !(Theme.tenFoot
        && [Qt.Key_Up, Qt.Key_Down, Qt.Key_Left, Qt.Key_Right].includes(event.key))
    onActiveFocusChanged: if (activeFocus && Theme.tenFoot) torrentsOption.focusSwitch()

    property bool catalogAddon: preferences.earlierChoices.catalogAddon === true
    property bool dht: preferences.earlierChoices.dht === true
    property bool trackers: preferences.earlierChoices.trackers === true
    property bool portMapping: preferences.earlierChoices.portMapping === true
    property bool torrents: false
    property bool uploads: false
    // Opt-in, off unless chosen before (Tomer, 2026-12-14: the setting stays
    // opt-in, and the setup offers it).
    property bool findStreams: preferences.findStreamsAutomatically

    component Option: Item {
        id: option
        property string title
        property string detail
        property alias checked: sw.checked
        property alias switchEnabled: sw.enabled
        property int indent: 0
        function focusSwitch() { sw.forceActiveFocus(Qt.TabFocusReason) }
        objectName: "privacyOption"
        width: parent ? parent.width : Theme.s(400)
        opacity: sw.enabled ? 1 : 0.45
        height: Math.max(sw.implicitHeight, texts.implicitHeight) + Theme.s(12)
        Column {
            id: texts
            anchors { left: parent.left; leftMargin: option.indent; right: sw.left; rightMargin: Theme.s(16); verticalCenter: parent.verticalCenter }
            spacing: Theme.s(2)
            Text { textFormat: Text.PlainText; width: parent.width; text: option.title; color: Theme.text; font.pixelSize: Theme.s(15); font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
            Text { textFormat: Text.PlainText; width: parent.width; text: option.detail; color: Theme.muted; font.pixelSize: Theme.s(13); wrapMode: Text.WordWrap }
        }
        AppSwitch {
            id: sw
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            // A TV: the remote's arrows reach each switch and OK flips it.
            // Elsewhere a click (or a tap) answers.
            focusPolicy: Theme.tenFoot ? Qt.StrongFocus : Qt.NoFocus
            Accessible.name: option.title
            Keys.onReturnPressed: if (enabled) toggle()
            Keys.onEnterPressed: if (enabled) toggle()
        }
    }

    Flickable {
        anchors.fill: parent
        contentWidth: width
        contentHeight: Math.max(height, column.implicitHeight + Theme.s(64))
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            width: Math.min(Theme.s(620), parent.width - Theme.s(48))
            anchors.horizontalCenter: parent.horizontalCenter
            y: Math.max(Theme.s(32), (parent.height - implicitHeight) / 2)
            spacing: Theme.s(10)

            Text {
                textFormat: Text.PlainText
                width: parent.width
                text: "Before you start"
                color: Theme.text
                font.pixelSize: Theme.s(24)
                font.weight: Font.DemiBold
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                text: "Corporal Jackie requires no account and collects no telemetry. No connections to the services below are made until you continue. Built-in add-ons are enabled by default; all other options are opt-in. You can change these preferences in Settings (P)."
                color: Theme.text
                font.pixelSize: Theme.s(14)
                wrapMode: Text.WordWrap
            }
            Text {
                objectName: "copyrightNotice"
                textFormat: Text.PlainText
                width: parent.width
                text: Notices.copyright
                color: Theme.text
                font.pixelSize: Theme.s(14)
                wrapMode: Text.WordWrap
            }
            Item { width: 1; height: Theme.s(4) }

            Option {
                id: torrentsOption
                objectName: "privacyTorrents"
                title: Notices.torrentsTitle
                detail: Notices.torrentsDetail
                checked: screen.torrents
                onCheckedChanged: { screen.torrents = checked; if (!checked) screen.uploads = false }
            }
            Option {
                id: uploadsOption
                objectName: "privacyUploads"
                indent: Theme.s(16)
                title: Notices.uploadsTitle
                detail: Notices.uploadsDetail
                switchEnabled: screen.torrents
                checked: screen.uploads
                onCheckedChanged: screen.uploads = checked
            }
            Option {
                id: findStreamsOption
                objectName: "privacyFindStreams"
                title: "Automatically search for streams"
                detail: "When enabled, add-ons are queried when you open a movie. Otherwise, select Find streams manually. In both cases, add-ons receive your IP address and the movie ID."
                checked: screen.findStreams
                onCheckedChanged: screen.findStreams = checked
            }

            Option {
                id: catalogAddonOption
                title: "Enable built-in add-ons: WikiMaze and Public Domain Movies"
                detail: "WikiMaze provides catalogs and metadata from Wikidata and TVmaze and is hosted on Vercel by the developer. Public Domain Movies provides public-domain films and torrents through Stremio's servers. Both receive your IP address and browsing or search requests. Disabling them removes catalogs and search until another add-on is installed."
                checked: screen.catalogAddon
                onCheckedChanged: screen.catalogAddon = checked
            }
            Option {
                id: dhtOption
                title: "Enable DHT and local peer discovery"
                detail: "Discover additional peers for faster torrent downloads. Exposes your IP address and torrent identifier to internet and local network peers."
                checked: screen.dht
                onCheckedChanged: screen.dht = checked
            }
            Option {
                id: trackersOption
                title: "Enable public trackers"
                detail: "Use eight public trackers for additional peer discovery. Trackers receive your IP address and torrent identifier. Trackers included in magnet links are used regardless of this setting."
                checked: screen.trackers
                onCheckedChanged: screen.trackers = checked
            }
            Option {
                id: portOption
                title: "Enable automatic port forwarding (UPnP / NAT-PMP)"
                detail: "Allows incoming peer connections by requesting port forwarding from your router during torrent activity."
                checked: screen.portMapping
                onCheckedChanged: screen.portMapping = checked
            }

            Item { width: 1; height: Theme.s(2) }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                text: "Corporal Jackie exposes your IP address to torrent peers unless you use a properly configured VPN. Disabling the options above may prevent some torrents from starting. Third-party servers and peers may be located abroad. Artwork is loaded from add-on sources. See PRIVACY.md and COPYRIGHT_POLICY.md in the Legal & Privacy folder for details."
                color: Theme.muted
                font.pixelSize: Theme.s(12)
                wrapMode: Text.WordWrap
            }
            Item { width: 1; height: Theme.s(4) }

            AppButton {
                objectName: "privacyContinue"
                primary: true
                text: "Continue with these choices"
                focusPolicy: Theme.tenFoot ? Qt.StrongFocus : Qt.NoFocus
                Keys.onReturnPressed: clicked()
                Keys.onEnterPressed: clicked()
                onClicked: {
                    preferences.findStreamsAutomatically = screen.findStreams
                    preferences.choosePrivacy(screen.catalogAddon, screen.dht, screen.trackers, screen.portMapping,
                                              screen.torrents, screen.torrents && screen.uploads)
                }
            }
        }
    }
}
