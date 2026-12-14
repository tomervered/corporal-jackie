import QtQuick
import QtQuick.Controls.Basic
import CorporalJackie.Player   // KeyedList

// Library: what the user saved.
Flickable {
    id: libraryPage
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    function takeFocus() { libraryGrid.forceActiveFocus() }

    // The saved row as the type and sort boxes ask (Settings keep both).
    readonly property var typeChoices: [["All types", ""], ["Movies", "movie"], ["Series", "series"]]
    readonly property var sortChoices: [["Recently added", "added"], ["Name", "name"], ["Recently watched", "watched"]]
    // Watched or not (mock-up 07): a movie seen to the end, a series with
    // an episode seen. For this visit only, as Discover's chips.
    readonly property var watchChoices: [["Unwatched", "unwatched"], ["Watched", "watched"]]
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
    readonly property real minTile: !nav.phone ? Theme.s(140) : nav.tabBarShown ? Theme.s(100) : Theme.s(96)
    readonly property int columns: Math.max(2, Math.floor((width - Theme.s(14) + Theme.posterGap) / (minTile + Theme.posterGap)))
    readonly property real cell: Math.floor((width - Theme.s(14)) / columns)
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
            text: "Your library is empty. Select Add to Library on any film or show."
        }
        // One row at every width.
        Item {
            id: libraryFilters
            objectName: "libraryFilters"
            visible: library.items.length > 0
            width: parent.width
            height: Math.max(typeRow.height, sortBox.height)
            Row {
                id: typeRow
                objectName: "libraryType"
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.s(6)
                Repeater {
                    model: libraryPage.typeChoices
                    Chip {
                        required property var modelData
                        focusPolicy: Qt.TabFocus
                        text: modelData[1] === "" ? "All" : modelData[0]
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
                        visible: libraryFilters.width >= Theme.s(620)
                        text: modelData[0]
                        selected: libraryPage.watchFilter === modelData[1]
                        onClicked: { libraryPage.watchFilter = selected ? "" : modelData[1]; libraryGrid.forceActiveFocus() }
                    }
                }
            }
            LibraryBox {
                id: sortBox
                objectName: "librarySort"
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                width: Math.max(Theme.s(120), Math.min(Theme.s(250), parent.width - typeRow.width - Theme.s(12)))
                label: width >= Theme.s(200) ? "Sort" : ""
                Accessible.name: "Sort by"
                model: libraryPage.sortChoices.map(c => c[0])
                currentIndex: Math.max(0, libraryPage.sortChoices.findIndex(c => c[1] === preferences.librarySort))
                onActivated: index => preferences.librarySort = libraryPage.sortChoices[index][1]
            }
        }
        Muted {
            width: parent.width
            visible: library.items.length > 0 && libraryPage.shownItems.length === 0
            text: libraryPage.watchFilter !== "" ? "Nothing " + libraryPage.watchFilter + " here."
                : preferences.libraryType === "series" ? "No series in your library." : "No movies in your library."
        }
    }
    GridView {
        id: libraryGrid
        objectName: "savedRow"
        anchors { left: parent.left; right: parent.right; top: libraryTop.bottom; topMargin: Theme.s(14) }
        // The page scrolls, not the grid: it is as tall as its posters.
        interactive: false
        height: Math.ceil(count / libraryPage.columns) * cellHeight + Theme.posterGlowGutter
        cellWidth: libraryPage.cell
        cellHeight: (libraryPage.cell - Theme.posterGap) * 1.5 + Theme.s(58) + Theme.s(20)
        activeFocusOnTab: true
        keyNavigationEnabled: true
        leftMargin: Theme.posterGlowGutter
        model: KeyedList { values: libraryPage.shownItems }
        delegate: PosterTile {
            required property var entry
            required property int index
            item: entry
            posterWidth: libraryPage.cell - Theme.posterGap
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
