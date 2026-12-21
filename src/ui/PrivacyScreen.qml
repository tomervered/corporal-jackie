import QtQuick
import QtQuick.Controls.Basic
import "Notices.js" as Notices

// Shown on first run, and again for an install that predates it, until the
// person answers. Covers the window; nothing is contacted before the answer.
// The built-in add-ons' switch starts on (they come installed) and the rest
// start off, or as answered before when the screen asks again after gaining
// a question. The answer goes to `preferences`.
//
// Gallery look (mock-ups start-1..3, Tomer 2026-12-13): logo and name, a big
// "Before you start", one card per choice with Play torrents first, then
// "Turn all on" beside "Continue with these choices" (stacked on a phone).
// Uploading to peers is not asked here: it stays off and is in Settings only.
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
    // A TV found after the screen took the focus (Android TV detection).
    Connections {
        target: Theme
        function onTenFootChanged() { if (Theme.tenFoot && screen.activeFocus) torrentsOption.focusSwitch() }
    }

    property bool catalogAddon: preferences.earlierChoices.catalogAddon === true
    property bool dht: preferences.earlierChoices.dht === true
    property bool trackers: preferences.earlierChoices.trackers === true
    property bool portMapping: preferences.earlierChoices.portMapping === true
    property bool torrents: false
    // Opt-in, off unless chosen before (Tomer, 2026-12-14: the setting stays
    // opt-in, and the setup offers it).
    property bool findStreams: preferences.findStreamsAutomatically
    // A phone, or any window too narrow for the two buttons side by side.
    readonly property bool narrow: Theme.phone || width < Theme.s(560)

    // Every switch on: the person still continues by hand.
    function turnAllOn() {
        torrents = true
        catalogAddon = true
        dht = true
        trackers = true
        portMapping = true
        findStreams = true
    }
    function accept() {
        preferences.findStreamsAutomatically = screen.findStreams
        // Uploading is a Settings choice: an install asked again keeps it.
        preferences.choosePrivacy(screen.catalogAddon, screen.dht, screen.trackers, screen.portMapping,
                                  screen.torrents, screen.torrents && preferences.allowUploads)
    }

    // One choice: a card, its name and a line under it, the switch on the
    // right. A tap anywhere on the card flips it. On a TV the card lights up
    // (bright card, dark words) while its switch has the focus.
    component Option: Item {
        id: option
        property string title
        property string detail
        property alias checked: sw.checked
        signal flipped(bool on)
        function focusSwitch() { sw.forceActiveFocus(Qt.TabFocusReason) }
        readonly property bool lit: Theme.tenFoot && sw.activeFocus
        readonly property real pad: Theme.s(Theme.big ? 24 : 20)
        objectName: "privacyOption"
        width: parent ? parent.width : Theme.s(400)
        height: Math.max(sw.implicitHeight, texts.implicitHeight) + 2 * Theme.s(Theme.tenFoot ? 11 : Theme.big ? 15 : 10)
        z: lit ? 1 : 0
        Rectangle {
            anchors.fill: parent
            radius: Theme.cardRadius
            color: option.lit ? Theme.text : Theme.card
            scale: option.lit ? 1.03 : 1
            Behavior on scale { NumberAnimation { duration: 120 } }
        }
        Column {
            id: texts
            anchors { left: parent.left; leftMargin: option.pad; right: sw.left; rightMargin: Theme.s(16); verticalCenter: parent.verticalCenter }
            spacing: Theme.s(2)
            Text { textFormat: Text.PlainText; width: parent.width; text: option.title; color: option.lit ? Theme.canvas : Theme.text; font.pixelSize: Theme.s(Theme.tenFoot ? 17 : Theme.big ? 18 : 15); font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
            Text { textFormat: Text.PlainText; width: parent.width; text: option.detail; color: option.lit ? Theme.mix(Theme.canvas, Theme.text, 0.7) : Theme.muted; font.pixelSize: Theme.s(Theme.tenFoot ? 13 : Theme.big ? 14 : 12); wrapMode: Text.WordWrap; lineHeight: 1.1 }
        }
        AppSwitch {
            id: sw
            anchors { right: parent.right; rightMargin: option.pad; verticalCenter: parent.verticalCenter }
            // A TV: the remote's arrows reach each switch and OK flips it.
            // Elsewhere a click (or a tap) answers.
            focusPolicy: Theme.tenFoot ? Qt.StrongFocus : Qt.NoFocus
            Accessible.name: option.title
            // The screen's switches follow its properties ("Turn all on"),
            // so the switch never flips itself: Space, OK or a tap asks.
            checkable: false
            onClicked: option.flipped(!checked)
            Keys.onReturnPressed: option.flipped(!checked)
            Keys.onEnterPressed: option.flipped(!checked)
        }
        // A click or tap anywhere on the card, the switch included.
        MouseArea {
            anchors.fill: parent
            onClicked: { Theme.buzz("press"); option.flipped(!sw.checked) }
        }
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentWidth: width
        contentHeight: Math.max(height, column.implicitHeight + 2 * column.y)
        clip: true
        boundsBehavior: Flickable.StopAtBounds

        Column {
            id: column
            width: Math.min(Theme.s(Theme.tenFoot ? 900 : 760), parent.width - 2 * Theme.s(screen.narrow ? 16 : 40))
            anchors.horizontalCenter: parent.horizontalCenter
            y: Math.max(Theme.s(screen.narrow ? 28 : 24), (flick.height - implicitHeight) / 2)
            spacing: Theme.s(8)

            Row {
                spacing: Theme.s(12)
                Image {
                    source: "images/logo.png"
                    width: Theme.s(screen.narrow ? 40 : 30); height: width
                    sourceSize: Qt.size(256, 256)
                    smooth: true; mipmap: true
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    textFormat: Text.PlainText
                    text: "Corporal Jackie"
                    color: Theme.text
                    font.pixelSize: Theme.s(screen.narrow ? 22 : 17)
                    font.weight: Font.Bold
                    anchors.verticalCenter: parent.verticalCenter
                }
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                text: "Before you start"
                color: Theme.text
                font.pixelSize: Theme.s(screen.narrow ? 36 : Theme.tenFoot ? 34 : 32)
                font.weight: Font.Bold
                wrapMode: Text.WordWrap
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                text: "Corporal Jackie needs no account and sends no telemetry. Nothing below connects until you continue. You can change these later in Settings."
                color: Theme.mix(Theme.text, Theme.canvas, 0.85)
                font.pixelSize: Theme.s(Theme.tenFoot ? 15 : Theme.big ? 17 : 14)
                wrapMode: Text.WordWrap
                lineHeight: 1.1
            }
            Item { width: 1; height: Theme.s(4) }

            Option {
                id: torrentsOption
                objectName: "privacyTorrents"
                title: Notices.torrentsTitle
                detail: Notices.torrentsStartup
                checked: screen.torrents
                onFlipped: on => screen.torrents = on
            }
            Option {
                title: "Built-in add-ons: WikiMaze and Public Domain Movies"
                detail: "Catalogs and details. On by default."
                checked: screen.catalogAddon
                onFlipped: on => screen.catalogAddon = on
            }
            Option {
                title: "DHT and local peer discovery"
                detail: "Finds more peers for torrents."
                checked: screen.dht
                onFlipped: on => screen.dht = on
            }
            Option {
                title: "Public trackers"
                detail: "Adds public tracker lists to torrents."
                checked: screen.trackers
                onFlipped: on => screen.trackers = on
            }
            Option {
                title: "Automatic port forwarding (UPnP / NAT-PMP)"
                detail: "Opens a port on your router."
                checked: screen.portMapping
                onFlipped: on => screen.portMapping = on
            }
            Option {
                objectName: "privacyFindStreams"
                title: "Automatically search for streams"
                detail: "Asks your add-ons for streams when you open a movie. Off: press Find streams. Either way add-ons see your IP address and the movie ID."
                checked: screen.findStreams
                onFlipped: on => screen.findStreams = on
            }

            Item { width: 1; height: Theme.s(2) }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                text: "Torrent peers see your IP address unless you use a properly set up VPN. Turning these off may stop some torrents from starting. Details: PRIVACY.md and COPYRIGHT_POLICY.md in the Legal & Privacy folder."
                color: Theme.muted
                font.pixelSize: Theme.s(Theme.tenFoot ? 12 : Theme.big ? 14 : 12)
                wrapMode: Text.WordWrap
                lineHeight: 1.1
            }
            Text {
                objectName: "copyrightNotice"
                textFormat: Text.PlainText
                width: parent.width
                text: Notices.copyright
                color: Theme.muted
                font.pixelSize: Theme.s(Theme.tenFoot ? 12 : Theme.big ? 14 : 12)
                wrapMode: Text.WordWrap
                lineHeight: 1.1
            }
            Item { width: 1; height: Theme.s(4) }

            // Side by side at the right; on a phone stacked, full width,
            // Continue at the bottom.
            Grid {
                id: buttons
                columns: screen.narrow ? 1 : 2
                spacing: Theme.s(12)
                anchors.right: parent.right
                AppButton {
                    objectName: "privacyTurnAllOn"
                    text: "Turn all on"
                    centered: true
                    width: screen.narrow ? column.width : implicitWidth
                    implicitHeight: Theme.s(screen.narrow ? 54 : Theme.tenFoot ? 56 : 44)
                    font.pixelSize: Theme.s(Theme.big ? 18 : 15)
                    focusPolicy: Theme.tenFoot ? Qt.StrongFocus : Qt.NoFocus
                    Keys.onReturnPressed: clicked()
                    Keys.onEnterPressed: clicked()
                    onClicked: screen.turnAllOn()
                }
                AppButton {
                    objectName: "privacyContinue"
                    primary: true
                    text: "Continue with these choices"
                    centered: true
                    width: screen.narrow ? column.width : implicitWidth
                    implicitHeight: Theme.s(screen.narrow ? 54 : Theme.tenFoot ? 56 : 44)
                    font.pixelSize: Theme.s(Theme.big ? 18 : 15)
                    focusPolicy: Theme.tenFoot ? Qt.StrongFocus : Qt.NoFocus
                    Keys.onReturnPressed: clicked()
                    Keys.onEnterPressed: clicked()
                    onClicked: screen.accept()
                }
            }
        }
    }
}
