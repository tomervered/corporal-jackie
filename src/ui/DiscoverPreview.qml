import QtQuick

// Discover's preview: a card beside the poster the pointer rests on, with
// the title's wide art, what it is about, and buttons for its trailer, the
// library and its page. It stays while the pointer is on it.
Rectangle {
    id: card
    objectName: "discoverPreview"
    required property Item nav
    required property Item area   // the grid the posters are in
    signal opened(int index)

    property Item tile: null      // the poster it is about
    property int index: -1
    readonly property var title: browser.previewDetail
    readonly property bool shown: index >= 0 && title.key !== undefined

    // The pointer came to a poster, or left it.
    function offer(poster, at) {
        closing.stop()
        if (tile === poster && shown) return
        next.poster = poster
        next.at = at
        next.restart()
    }
    function leave() { next.stop(); closing.restart() }
    function close() {
        next.stop(); closing.stop()
        if (index < 0) return
        index = -1
        tile = null
        browser.preview(-1)
    }
    Timer {
        id: next
        property Item poster: null
        property int at: -1
        interval: 650
        onTriggered: { card.tile = poster; card.index = at; card.place(); browser.preview(at) }
    }
    Timer { id: closing; interval: 220; onTriggered: if (!cardHover.hovered) card.close() }
    Connections {
        target: card.area
        function onContentYChanged() { card.close() }   // the posters move on
    }
    Connections {
        target: browser
        function onItemsChanged() { if (card.index >= browser.items.length) card.close() }
    }

    // Beside the poster, on the side with room, whole on the page.
    function place() {
        const at = tile.mapToItem(parent, 0, 0)
        const right = at.x + tile.width + Theme.s(10), left = at.x - width - Theme.s(10)
        if (Theme.rtl) x = left >= 0 ? left : Math.min(right, parent.width - width)
        else x = right + width <= parent.width ? right : Math.max(0, left)
        y = Qt.binding(() => Math.max(0, Math.min(at.y + Theme.posterGlowGutter, parent.height - height - Theme.s(8))))
    }
    z: 5
    width: Theme.s(330)
    height: art.height + words.implicitHeight + Theme.s(28)
    radius: Theme.cardRadius
    color: Theme.mix(Theme.text, Theme.panel, 0.05)
    border.color: Theme.line
    visible: opacity > 0
    opacity: shown ? 1 : 0
    Behavior on opacity { enabled: Theme.animations; NumberAnimation { duration: 120 } }
    HoverHandler { id: cardHover; onHoveredChanged: if (!hovered) closing.restart(); else closing.stop() }
    MouseArea { anchors.fill: parent; onWheel: wheel => wheel.accepted = false }   // clicks stay off the posters

    RoundedArtwork {
        id: art
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: 1 }
        height: card.title.background ? Math.round(width * 9 / 16) : 0
        visible: height > 0
        radius: Theme.cardRadius - 1
        color: Theme.fill
        source: card.title.background || ""
    }
    Column {
        id: words
        anchors { left: parent.left; right: parent.right; top: art.bottom; margins: Theme.s(14) }
        spacing: Theme.s(7)
        Heading { width: parent.width; text: card.title.name || ""; wrapMode: Text.Wrap; maximumLineCount: 2 }
        Muted {
            width: parent.width
            visible: text !== ""
            text: [card.title.releaseInfo, card.title.runtime, card.title.genres, card.title.rating ? "★ " + card.title.rating : ""].filter(s => s).join(" · ")
            maximumLineCount: 2
            elide: Text.ElideRight
        }
        Muted {
            width: parent.width
            visible: text !== ""
            text: card.title.description || ""
            color: Theme.text
            maximumLineCount: 4
            elide: Text.ElideRight
        }
        Row {
            anchors.left: parent.left
            topPadding: Theme.s(5)
            spacing: Theme.s(8)
            AppButton {
                objectName: "previewOpen"
                primary: true
                focusPolicy: Qt.NoFocus
                text: qsTr("Open")
                onClicked: { const at = card.index; card.close(); card.opened(at) }
            }
            AppButton {
                objectName: "previewTrailer"
                visible: (card.title.trailer || "") !== ""
                focusPolicy: Qt.NoFocus
                iconName: "film"
                text: qsTr("Trailer")
                onClicked: { browser.playTrailer(true); card.close() }
            }
            AppButton {
                readonly property bool saved: library.items.length >= 0 && library.contains(card.title.key || "")
                focusPolicy: Qt.NoFocus
                iconName: saved ? "check" : "plus"
                Accessible.name: saved ? qsTr("In your library") : qsTr("Add to library")
                Tip { shown: parent.hovered; text: parent.Accessible.name }
                onClicked: saved ? library.remove(card.title.key) : library.add(card.title)
            }
        }
    }
}
