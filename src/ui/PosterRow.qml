import QtQuick
import QtQuick.Controls.Basic
import CorporalJackie.Player   // KeyedList

// A titled, scrolling row of posters, sized so a whole number of them fill
// the width. Arrow keys move, Enter opens. "See all" opens the whole list.
Column {
    id: posterRow
    property string title
    property var items: []
    property bool loading: false
    property string error: ""
    property bool canSeeAll: false
    // False while the row is scrolled far out of view: its tiles and their
    // posters are let go, and come back when it scrolls near again.
    property bool near: true
    signal opened(int index)
    signal seeAll()
    function takeFocus() { rowList.forceActiveFocus() }
    signal focusedIn()   // the keyboard moved into this row: scroll it into view
    width: parent ? parent.width : Theme.s(400)
    // A TV: the posters close under the title (their glow's room is above them).
    spacing: bleed && items.length > 0 ? Theme.s(12) - Theme.posterGlowGutter : Theme.s(12)

    // The narrowest a poster may get (smaller on a phone: more of them).
    property real minTileWidth: Theme.s(140)
    // A TV's Home (mock-up 2026-12-13): posters of one size, wider apart,
    // the first one lined up with the words above, the row running out
    // past the page's right side.
    property real fixedTileWidth: 0
    property real gap: Theme.posterGap
    property bool bleed: false
    property real bleedSide: 0   // how far past the sides the row may run
    property real titleSize: Theme.headingSize
    property bool artOnly: false   // posters without their names (PosterTile)
    readonly property int columns: Math.max(2, Math.floor((width + gap) / (minTileWidth + gap)))
    readonly property real tileWidth: fixedTileWidth > 0 ? fixedTileWidth : Math.floor((width - (columns - 1) * gap) / columns)

    Item {
        width: parent.width
        height: Math.max(rowTitle.implicitHeight, seeAllButton.implicitHeight)
        Heading {
            id: rowTitle
            anchors { left: parent.left; right: seeAllButton.left; rightMargin: Theme.s(12); verticalCenter: parent.verticalCenter }
            text: posterRow.title
            font.pixelSize: posterRow.titleSize
        }
        ToolButton {
            id: seeAllButton
            visible: posterRow.canSeeAll && posterRow.items.length > 0
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            Accessible.name: "See all of " + posterRow.title
            contentItem: Row {
                spacing: Theme.s(2)
                Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter; text: "See all"; color: Theme.link; font.pixelSize: Theme.smallSize + 1; font.weight: Font.DemiBold }
                Icon { anchors.verticalCenter: parent.verticalCenter; name: "chevronRight"; size: Theme.s(14); color: Theme.link }
            }
            background: Rectangle { radius: Theme.radius; color: seeAllButton.hovered ? Theme.hover : "transparent" }
            onClicked: posterRow.seeAll()
        }
    }
    Muted {
        visible: text !== ""
        text: posterRow.loading ? "Loading…" : posterRow.error !== "" ? "Could not be loaded: " + posterRow.error
            : posterRow.items.length === 0 ? "Nothing here." : ""
    }
    // Updated in place: a row that loads keeps the posters it has.
    KeyedList { id: rowModel; values: posterRow.items }
    ListView {
        id: rowList
        visible: posterRow.items.length > 0
        x: posterRow.bleed ? -posterRow.bleedSide : 0
        width: posterRow.bleed ? parent.width + posterRow.bleedSide * 2 + Theme.s(14) : parent.width
        // Room under the posters for the names, or for a TV's lifted
        // poster's shadow.
        height: posterRow.tileWidth * 1.5 + Theme.posterGlowGutter
                + (posterRow.artOnly ? (Theme.tenFoot ? Theme.s(36) : Theme.s(6)) : Theme.s(posterRow.bleed ? 54 : 68))
        orientation: ListView.Horizontal
        spacing: posterRow.gap
        clip: true
        activeFocusOnTab: true
        keyNavigationEnabled: true
        boundsBehavior: Flickable.StopAtBounds
        model: posterRow.near ? rowModel : null
        highlightFollowsCurrentItem: true
        highlightMoveDuration: 120
        reuseItems: true
        leftMargin: posterRow.bleed ? posterRow.bleedSide : Theme.posterGlowGutter
        rightMargin: Theme.posterGlowGutter
        ScrollBar.horizontal: ScrollBar { policy: rowList.contentWidth > rowList.width ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
        delegate: PosterTile {
            required property var entry
            required property int index
            item: entry
            artOnly: posterRow.artOnly
            posterWidth: posterRow.tileWidth - Theme.s(2)
            current: ListView.isCurrentItem && rowList.activeFocus
            onActivated: { rowList.currentIndex = index; posterRow.opened(index) }
        }
        Keys.onReturnPressed: posterRow.opened(currentIndex)
        Keys.onEnterPressed: posterRow.opened(currentIndex)
        onActiveFocusChanged: if (activeFocus) posterRow.focusedIn()
    }
}
