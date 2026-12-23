import QtQuick
import CorporalJackie.Player   // KeyedList
import "Format.js" as Format

// A row of what the user started and did not finish, newest first, and of
// series with a next episode to watch: a click (or Enter) goes on from
// where they left off, or opens the next episode's details, ✕ (or Delete) takes it off
// the row. `skip` leaves out the first ones (Home shows the newest on its
// own, larger). Binds to `library`.
ListView {
    id: row

    property int skip: 0
    property real tileWidth: Theme.s(150)
    signal resumed()

    readonly property var entries: library.continueWatching.slice(skip)
    function resumeAt(index) {
        const item = entries[index]
        if (!item) return
        // A series' next episode opens its details page at that episode.
        if (item.upNext) { library.openNext(item.itemKey, item.videoId); return }
        library.resume(item.key)
        row.resumed()
    }
    Keys.onReturnPressed: resumeAt(currentIndex)
    Keys.onEnterPressed: resumeAt(currentIndex)
    Keys.onDeletePressed: { const item = entries[currentIndex]; if (item) library.forget(item.itemKey) }
    // A TV has no X on the cards (Tomer, 2026-12-14: the focus got stuck
    // on it): OK held (Menu) opens the card's options.
    Keys.onMenuPressed: openOptions(currentIndex)
    function openOptions(index) {
        const tile = itemAtIndex(index)
        if (!tile || !entries[index]) return
        options.entry = entries[index]
        options.parent = tile
        options.x = Theme.s(12)
        options.y = Theme.posterGlowGutter + Theme.s(12)
        options.open()
    }
    AppMenu {
        id: options
        objectName: "continueOptions"
        property var entry: null
        onOpened: removeEntry.forceActiveFocus()
        onClosed: row.forceActiveFocus()
        AppMenuItem {
            id: removeEntry
            objectName: "continueRemove"
            text: "Remove from Continue Watching"
            onTriggered: if (options.entry) library.forget(options.entry.itemKey)
        }
        AppMenuItem { text: "Cancel" }
    }
    keyNavigationEnabled: true

    orientation: ListView.Horizontal
    // Wide cards (Gallery look, 2026-12-13): the episode's still or the
    // title's wide art, else its poster cropped, with how far in at the
    // foot; the name and what is left under the card.
    readonly property real artHeight: Math.round(tileWidth * 9 / 16)
    // A TV: room under the cards for the focused one to grow downwards.
    implicitHeight: Theme.posterGlowGutter + artHeight + Theme.s(56) + (Theme.tenFoot ? Math.ceil(artHeight * 0.12) : 0)
    implicitWidth: count * (tileWidth + spacing) - spacing
    spacing: Theme.posterGap
    clip: true
    reuseItems: true
    leftMargin: Theme.posterGlowGutter
    rightMargin: Theme.posterGlowGutter
    boundsBehavior: Flickable.StopAtBounds
    model: KeyedList { values: row.entries }
    ScrollBar.horizontal: ScrollBar { policy: row.contentWidth > row.width ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }

    delegate: Item {
        id: tile
        objectName: "continueCard"
        required property var entry
        required property int index
        readonly property bool lit: (tile.ListView.isCurrentItem && row.activeFocus && !Theme.quietFocus) || hover.hovered
        readonly property var arts: [entry.still, entry.backdrop, entry.poster].filter(u => !!u)
        property int artIndex: 0
        onArtsChanged: artIndex = 0
        width: row.tileWidth
        height: row.implicitHeight
        z: lit ? 1 : 0
        Accessible.role: Accessible.Button
        Accessible.name: entry.name || ""
        HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
        // A TV: the focused card grows and lifts on a dark shadow, with its
        // name under it; the others show only their art (TV mock-up).
        readonly property bool lift: Theme.tenFoot && tile.ListView.isCurrentItem && row.activeFocus
        TileGlow {
            art: art
            shown: tile.lift
            spread: Theme.s(40)
            accent: "#ff000000"
            transform: Translate { y: art.drop }
        }
        TapHandler {
            onTapped: { row.currentIndex = tile.index; row.resumeAt(tile.index) }
            onLongPressed: if (Theme.tenFoot) { row.currentIndex = tile.index; row.openOptions(tile.index) }
        }
        TileArt {
            id: art
            name: tile.entry.name || ""
            lit: tile.lit
            lift: tile.lift
            lightEdge: "#33ffffff"
            y: Theme.posterGlowGutter
            width: parent.width
            height: row.artHeight
            radius: Theme.cardRadius
            source: tile.artIndex < tile.arts.length ? tile.arts[tile.artIndex] : ""
            highlight: hover.hovered ? 0.08 : 0
            // A TV: the focused card grows (TV mock-up, 2026-12-13).
            scale: tile.lift ? 1.12 : 1
            // It grows downwards: its top stays put, under the row's
            // heading (Tomer, 2026-12-15: the grown card covered the heading).
            readonly property real drop: (scale - 1) * height / 2
            transform: Translate { y: art.drop }
            onStatusChanged: if (status === Image.Error) tile.artIndex++
            // How far in: a white bar on a dim track, inside the foot.
            Rectangle {
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: Theme.s(12) }
                height: Theme.s(4)
                radius: height / 2
                color: Qt.rgba(1, 1, 1, 0.28)
                visible: (tile.entry.progress || 0) > 0
                Rectangle {
                    width: parent.width * Math.min(1, Math.max(0, tile.entry.progress || 0))
                    height: parent.height
                    radius: height / 2
                    color: "white"
                }
            }
            // Play, over the card, while the pointer is on it.
            Rectangle {
                anchors.centerIn: parent
                visible: hover.hovered && !Theme.tenFoot
                width: Theme.s(48); height: Theme.s(48); radius: Theme.s(24)
                color: "#c0000000"
                Icon { anchors.centerIn: parent; anchors.horizontalCenterOffset: Theme.s(2); name: "play"; size: Theme.s(20); color: "white" }
            }
        }
        Text {
            id: cardName
            textFormat: Text.PlainText
            anchors { top: art.bottom; topMargin: Theme.tenFoot ? Theme.s(10) + 2 * art.drop : Theme.s(8) }
            x: Theme.tenFoot ? -art.width * 0.06 : 0
            visible: !Theme.tenFoot || tile.lift
            width: parent.width
            text: tile.entry.name || ""
            color: Theme.text
            font.pixelSize: Theme.big ? Theme.s(16) : Theme.bodySize - 1
            font.weight: Theme.big ? Font.Normal : Font.DemiBold
            elide: Text.ElideRight
        }
        Text {
            textFormat: Text.PlainText
            anchors { top: cardName.bottom; topMargin: Theme.s(Theme.tenFoot ? 4 : 2) }
            x: cardName.x
            visible: cardName.visible
            width: parent.width
            text: tile.entry.subtitle === "" ? Format.remaining(tile.entry)
                : tile.entry.subtitle + (tile.entry.upNext ? "" : " · " + Format.remaining(tile.entry))
            color: Theme.muted
            font.pixelSize: Theme.big ? Theme.s(14) : Theme.smallSize
            elide: Text.ElideRight
        }
        IconButton {
            x: row.tileWidth - width - Theme.s(6)
            y: art.y + Theme.s(6)
            // A touch screen has no hover: Android shows it always (Tomer,
            // 2026-12-07: held, it was gone before a finger could reach it).
            visible: !Theme.tenFoot && (hover.hovered || Qt.platform.os === "android")
            width: Theme.s(32); height: Theme.s(32)
            iconName: "close"
            iconSize: Theme.s(15)
            iconColor: "white"
            tip: "Remove"
            background: Rectangle { radius: Theme.s(16); color: parent.hovered ? "#e0000000" : "#a0000000" }
            onClicked: library.forget(tile.entry.itemKey)
            touch: Theme.device !== null   // Android: shrink and buzz
        }
    }
}
