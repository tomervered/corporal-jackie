import QtQuick
import QtQuick.Controls.Basic
import CorporalJackie.Player   // KeyedList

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
    keyNavigationEnabled: true

    function remaining(item) {
        const left = Math.max(0, item.duration - item.position)
        return left >= 3600 ? Math.floor(left / 3600) + " h " + Math.round((left % 3600) / 60) + " min left"
                            : Math.max(1, Math.round(left / 60)) + " min left"
    }

    orientation: ListView.Horizontal
    implicitHeight: tileWidth * 1.5 + Theme.s(68) + Theme.posterGlowGutter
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
        required property var entry
        required property int index
        width: row.tileWidth
        height: poster.height
        HoverHandler { id: hover }
        PosterTile {
            id: poster
            posterWidth: row.tileWidth
            item: tile.entry
            detail: tile.entry.subtitle !== "" ? tile.entry.subtitle : row.remaining(tile.entry)
            progress: tile.entry.progress
            current: tile.ListView.isCurrentItem && row.activeFocus
            onActivated: row.resumeAt(tile.index)
        }
        // Play, over the poster, while the pointer is on it.
        Rectangle {
            x: (row.tileWidth - width) / 2
            y: poster.topInset + (row.tileWidth * 1.5 - height) / 2
            visible: hover.hovered
            width: Theme.s(48); height: Theme.s(48); radius: Theme.s(24)
            color: "#c0000000"
            Icon { anchors.centerIn: parent; anchors.horizontalCenterOffset: Theme.s(2); name: "play"; size: Theme.s(20); color: "white" }
        }
        IconButton {
            x: row.tileWidth - width - Theme.s(4)
            y: poster.topInset + Theme.s(4)
            // A touch screen has no hover: Android shows it always (Tomer,
            // 2026-12-07: held, it was gone before a finger could reach it).
            visible: hover.hovered || Qt.platform.os === "android"
            width: Theme.s(32); height: Theme.s(32)
            iconName: "close"
            iconSize: Theme.s(15)
            iconColor: "white"
            tip: "Remove"
            background: Rectangle { radius: Theme.s(16); color: parent.hovered ? "#e0000000" : "#a0000000" }
            onClicked: library.forget(tile.entry.itemKey)
            onPressed: if (Qt.platform.os === "android" && typeof deviceScreen !== "undefined") deviceScreen.haptic("press")
        }
    }
}
