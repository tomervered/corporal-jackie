import QtQuick
import CorporalJackie.Player   // KeyedList

// Library: what the user saved.
Flickable {
    id: libraryPage
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    function takeFocus() { libraryGrid.forceActiveFocus() }

    // The saved row as the type and sort boxes ask (Settings keep both).
    readonly property var typeChoices: [[qsTr("All types"), ""], [qsTr("Movies"), "movie"], [qsTr("Series"), "series"]]
    readonly property var sortChoices: [[qsTr("Recently added"), "added"], [qsTr("Name"), "name"], [qsTr("Recently watched"), "watched"]]
    // Watched or not (mock-up 07): a movie seen to the end, a series with
    // an episode seen. For this visit only, as Discover's chips.
    readonly property var watchChoices: [[qsTr("Unwatched"), "unwatched"], [qsTr("Watched"), "watched"]]
    property string watchFilter: ""
    function watched(i) {
        return i.type === "movie" ? library.progress(i.adapter + ":" + i.id + ":" + i.id) >= 1 : (i.watchedAt || 0) > 0
    }
    readonly property var shownItems: {
        const type = preferences.libraryType
        const sort = preferences.librarySort
        const seen = watchFilter
        // Reads historyCount so "Recently watched" follows what plays.
        const items = library.historyCount >= 0 ? library.items.filter(i => (type === "" || i.type === type)
            && (seen === "" || watched(i) === (seen === "watched"))) : []
        if (sort === "name")
            items.sort((a, b) => (a.name || "").localeCompare(b.name || "", undefined, { sensitivity: "base" }))
        else if (sort === "watched")
            items.sort((a, b) => (b.watchedAt || 0) - (a.watchedAt || 0) || (b.addedAt || 0) - (a.addedAt || 0))
        return items   // "added": the library's own order, newest first
    }
    component LibraryBox: AppCombo {
        id: box
        focusPolicy: Qt.TabFocus
        Connections {
            target: box.popup
            function onClosed() { if (libraryPage.visible) libraryGrid.forceActiveFocus() }
        }
    }

    // A grid of everything saved, the type as pills and the order in a
    // drop-down on the right (Gallery mock-up, 2026-12-13). What to go on
    // with is Home's Continue Watching row.
    // A TV: eight across, lined up with the pills above (TV mock-up).
    readonly property real minTile: nav.tv ? Theme.s(118) : !nav.phone ? Theme.s(140) : nav.tabBarShown ? Theme.s(100) : Theme.s(96)
    // A TV and a phone held upright: the posters lined up with the page's
    // sides (mock-ups 07).
    readonly property bool edge: nav.tv || nav.tabBarShown
    readonly property real gap: nav.tv ? Theme.s(18) : nav.tabBarShown ? Theme.s(17) : Theme.posterGap
    readonly property real pageWidth: edge ? width : width - Theme.s(14)
    readonly property int columns: Math.max(2, Math.floor((pageWidth + gap) / (minTile + gap)))
    readonly property real cell: edge ? Math.floor((pageWidth + gap) / columns) : Math.floor((width - Theme.s(14)) / columns)
    contentWidth: width
    contentHeight: libraryGrid.y + libraryGrid.height + Theme.s(24)
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}

    Column {
        id: libraryTop
        width: parent.width
        spacing: Theme.s(12)
        Muted {
            width: parent.width
            visible: library.items.length === 0
            text: qsTr("Your library is empty. Select Add to Library on any film or show.")
        }
        // One row at every width.
        Item {
            id: libraryFilters
            objectName: "libraryFilters"
            visible: library.items.length > 0
            width: parent.width
            // A phone held upright: the pills wrap, the sort box on a line
            // of its own under them (phone mock-up 07).
            readonly property bool stacked: libraryPage.nav.tabBarShown
            height: stacked ? typeRow.height + Theme.s(10) + sortBox.height : Math.max(typeRow.height, sortBox.height)
            Flow {
                id: typeRow
                objectName: "libraryType"
                anchors.left: parent.left
                anchors.verticalCenter: libraryFilters.stacked ? undefined : parent.verticalCenter
                width: libraryFilters.stacked ? parent.width : undefined   // one line, as wide as its pills
                spacing: Theme.s(libraryFilters.stacked ? 10 : 6)
                Repeater {
                    model: libraryPage.typeChoices
                    Chip {
                        required property var modelData
                        focusPolicy: Qt.TabFocus
                        text: modelData[1] === "" ? qsTr("All") : modelData[0]
                        selected: preferences.libraryType === modelData[1] && (modelData[1] !== "" || libraryPage.watchFilter === "")
                        onClicked: { preferences.libraryType = modelData[1]; if (modelData[1] === "") libraryPage.watchFilter = ""; libraryGrid.forceActiveFocus() }
                    }
                }
                Repeater {
                    model: libraryPage.watchChoices
                    Chip {
                        required property var modelData
                        objectName: "libraryWatched"
                        focusPolicy: Qt.TabFocus
                        // Narrow: Movies and Series first; these go on the
                        // next line rather than squeeze the sort box.
                        visible: libraryFilters.stacked || libraryFilters.width >= Theme.s(calendarButton.visible ? 680 : 620)
                        text: modelData[0]
                        selected: libraryPage.watchFilter === modelData[1]
                        onClicked: { libraryPage.watchFilter = selected ? "" : modelData[1]; libraryGrid.forceActiveFocus() }
                    }
                }
            }
            AppButton {
                id: calendarButton
                objectName: "calendarButton"
                anchors { right: libraryFilters.stacked ? parent.right : sortBox.left; rightMargin: libraryFilters.stacked ? 0 : Theme.s(8); verticalCenter: sortBox.verticalCenter }
                visible: library.items.some(i => i.type === "series")
                iconName: "calendar"
                // The words where there is room for them.
                text: libraryFilters.stacked || libraryFilters.width >= Theme.s(900) ? qsTr("Calendar") : ""
                Accessible.name: qsTr("Calendar of new episodes")
                Tip { shown: calendarButton.hovered && calendarButton.text === ""; text: calendarButton.Accessible.name }
                onClicked: libraryPage.nav.go("calendar")
            }
            LibraryBox {
                id: sortBox
                objectName: "librarySort"
                anchors { left: libraryFilters.stacked ? parent.left : undefined; right: libraryFilters.stacked ? undefined : parent.right; verticalCenter: libraryFilters.stacked ? undefined : parent.verticalCenter }
                y: libraryFilters.stacked ? typeRow.height + Theme.s(10) : 0
                width: nav.tv || libraryFilters.stacked ? implicitWidth : Math.max(Theme.s(120), Math.min(Theme.s(250), parent.width - typeRow.width - (calendarButton.visible ? calendarButton.width + Theme.s(8) : 0) - Theme.s(12)))
                label: libraryFilters.stacked || width >= Theme.s(200) ? qsTr("Sort") : ""
                Accessible.name: qsTr("Sort by")
                model: libraryPage.sortChoices.map(c => c[0])
                currentIndex: Math.max(0, libraryPage.sortChoices.findIndex(c => c[1] === preferences.librarySort))
                onActivated: index => preferences.librarySort = libraryPage.sortChoices[index][1]
            }
        }
        Muted {
            width: parent.width
            visible: library.items.length > 0 && libraryPage.shownItems.length === 0
            text: libraryPage.watchFilter !== "" ? libraryPage.watchFilter === "watched" ? qsTr("Nothing watched here.") : qsTr("Nothing unwatched here.")
                : preferences.libraryType === "series" ? qsTr("No series in your library.") : qsTr("No movies in your library.")
        }
    }
    GridView {
        id: libraryGrid
        objectName: "savedRow"
        anchors { left: parent.left; right: parent.right; top: libraryTop.bottom; topMargin: libraryPage.edge ? Theme.s(4) : Theme.s(14)
                  leftMargin: libraryPage.edge ? -Theme.posterGlowGutter : 0; rightMargin: libraryPage.edge ? -Theme.posterGlowGutter - libraryPage.gap : 0 }
        // The page scrolls, not the grid: it is as tall as its posters.
        interactive: false
        height: Math.ceil(count / libraryPage.columns) * cellHeight + Theme.posterGlowGutter
        cellWidth: libraryPage.cell
        // A TV: room for the focused poster to grow above its top (as Discover).
        cellHeight: (libraryPage.cell - libraryPage.gap) * 1.5 + (nav.tv ? Theme.s(69) + Math.ceil((libraryPage.cell - libraryPage.gap) * 1.5 * 0.04) : nav.tabBarShown ? Theme.s(64) : Theme.s(58) + Theme.s(20))
        activeFocusOnTab: true
        keyNavigationEnabled: true
        leftMargin: Theme.posterGlowGutter
        model: KeyedList { values: libraryPage.shownItems }
        delegate: PosterTile {
            required property var entry
            required property int index
            item: entry
            posterWidth: libraryPage.cell - libraryPage.gap
            current: GridView.isCurrentItem && libraryGrid.activeFocus
            onActivated: { libraryGrid.currentIndex = index; library.open(entry.key) }
        }
        onCurrentItemChanged: if (activeFocus && currentItem) libraryPage.nav.reveal(libraryPage, currentItem)
        function openCurrent() {
            const item = libraryPage.shownItems[currentIndex]
            if (item) library.open(item.key)
        }
        Keys.onReturnPressed: openCurrent()
        Keys.onEnterPressed: openCurrent()
    }
}
