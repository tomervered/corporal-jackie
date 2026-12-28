import QtQuick
import CorporalJackie.Player   // KeyedList
import "Format.js" as Format

// A titled, scrolling row of posters, sized so a whole number of them fill
// the width. Arrow keys move, Enter opens. "See all" opens the whole list
// (a TV: also a tile at the row's end).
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
        AbstractButton {
            id: seeAllButton
            visible: posterRow.canSeeAll && posterRow.items.length > 0
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            padding: 6
            Accessible.name: qsTr("See all of %1").arg(posterRow.title)
            contentItem: Row {
                spacing: Theme.s(2)
                PlainText { anchors.verticalCenter: parent.verticalCenter; text: qsTr("See all"); color: Theme.link; font.pixelSize: Theme.smallSize + 1; font.weight: Font.DemiBold }
                Icon { anchors.verticalCenter: parent.verticalCenter; name: "chevronRight"; size: Theme.s(14); color: Theme.link }
            }
            background: Rectangle { radius: Theme.radius; color: seeAllButton.hovered ? Theme.hover : "transparent" }
            onClicked: posterRow.seeAll()
        }
    }
    Muted {
        anchors.left: parent.left
        visible: text !== ""
        text: posterRow.loading ? qsTr("Loading…") : posterRow.error !== "" ? qsTr("Could not be loaded: %1").arg(Format.reason(posterRow.error))
            : posterRow.items.length === 0 ? qsTr("Nothing here.") : ""
    }
    // Updated in place: a row that loads keeps the posters it has.
    KeyedList { id: rowModel; values: posterRow.items }
    ListView {
        id: rowList
        objectName: "posterRowList"
        visible: posterRow.items.length > 0
        // The row runs on past the side it ends at.
        x: posterRow.bleed ? -posterRow.bleedSide - (Theme.rtl ? Theme.s(14) : 0) : 0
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
        highlightMoveDuration: Theme.animations ? 120 : 0
        reuseItems: true
        leftMargin: posterRow.bleed ? posterRow.bleedSide : Theme.posterGlowGutter
        // At the end, the See all tile shows whole inside the page.
        rightMargin: Theme.posterGlowGutter + (seeAllTile && posterRow.bleed ? posterRow.bleedSide * 2 + Theme.s(40) : 0)
        ScrollBar.horizontal: ScrollBar { policy: rowList.contentWidth > rowList.width ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
        delegate: PosterTile {
            required property var entry
            required property int index
            item: entry
            artOnly: posterRow.artOnly
            posterWidth: posterRow.tileWidth - Theme.s(2)
            current: ListView.isCurrentItem && rowList.activeFocus && !rowList.onSeeAll
            onActivated: { rowList.currentIndex = index; posterRow.opened(index) }
        }
        Keys.onReturnPressed: onSeeAll ? posterRow.seeAll() : posterRow.opened(currentIndex)
        Keys.onEnterPressed: onSeeAll ? posterRow.seeAll() : posterRow.opened(currentIndex)
        onActiveFocusChanged: { if (activeFocus) posterRow.focusedIn(); else onSeeAll = false }
        // A TV: a "See all" tile after the last poster, the remote's way to
        // the whole list (Tomer, 2026-12-15: the link above the row could
        // not be reached). Right past the last poster lights it; Left
        // comes back.
        readonly property bool seeAllTile: posterRow.canSeeAll && Theme.tenFoot
        property bool onSeeAll: false
        Keys.onRightPressed: event => Theme.rtl ? stepBack(event) : stepOn(event)
        Keys.onLeftPressed: event => Theme.rtl ? stepOn(event) : stepBack(event)
        function stepOn(event) {
            if (seeAllTile && !onSeeAll && currentIndex === count - 1) {
                onSeeAll = true
                positionViewAtEnd()
                event.accepted = true
            } else event.accepted = onSeeAll   // the tile is the row's end
        }
        function stepBack(event) {
            if (onSeeAll) { onSeeAll = false; event.accepted = true }
            else event.accepted = false
        }
        footer: Item {
            visible: rowList.seeAllTile
            width: visible ? posterRow.tileWidth + rowList.spacing : 0
            height: rowList.height
            AbstractButton {
                id: seeAllTile
                objectName: "seeAllTile"
                anchors { left: parent.left; leftMargin: rowList.spacing }
                y: Theme.posterGlowGutter / 2
                width: posterRow.tileWidth - Theme.s(2)
                height: Math.round(width * 1.5)
                focusPolicy: Qt.NoFocus
                readonly property bool lit: rowList.onSeeAll && rowList.activeFocus
                scale: lit ? 1.06 : 1
                Behavior on scale { enabled: Theme.animations; NumberAnimation { duration: 110 } }
                Accessible.name: qsTr("See all of %1").arg(posterRow.title)
                onClicked: posterRow.seeAll()
                contentItem: Item {
                Column {
                    anchors.centerIn: parent
                    spacing: Theme.s(10)
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Theme.s(44); height: width; radius: width / 2
                        color: seeAllTile.lit ? Theme.canvas : Theme.fillHover
                        Icon { anchors.centerIn: parent; name: "chevronRight"; size: Theme.s(22); color: seeAllTile.lit ? Theme.text : Theme.text }
                    }
                    PlainText {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("See all")
                        color: seeAllTile.lit ? Theme.canvas : Theme.text
                        font.pixelSize: Theme.s(16)
                        font.weight: Font.DemiBold
                    }
                }
                }
                background: Rectangle {
                    radius: Theme.s(12)
                    color: seeAllTile.lit ? Theme.text : seeAllTile.hovered ? Theme.fillHover : Theme.fill
                }
            }
        }
    }
}
