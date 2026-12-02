import QtQuick
import QtQuick.Controls.Basic
import CorporalJackie.Player   // KeyedList

// Library: what to go on watching, then what the user saved.
Flickable {
    id: libraryPage
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    function takeFocus() { if (libraryContinue.count > 0) libraryContinue.forceActiveFocus(); else libraryGrid.forceActiveFocus() }

    // The saved row as the type and sort boxes ask (Settings keep both).
    readonly property var typeChoices: [["All types", ""], ["Movies", "movie"], ["Series", "series"]]
    readonly property var sortChoices: [["Recently added", "added"], ["Name", "name"], ["Recently watched", "watched"]]
    readonly property var shownItems: {
        const type = preferences.libraryType
        const sort = preferences.librarySort
        // Reads historyCount so "Recently watched" follows what plays.
        const items = library.historyCount >= 0 ? library.items.filter(i => type === "" || i.type === type) : []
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

    readonly property int columns: Math.max(2, Math.floor((width - Theme.s(14) + Theme.posterGap) / (Theme.s(140) + Theme.posterGap)))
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
        Heading { visible: libraryContinue.count > 0; text: "Continue watching" }
        ContinueWatching {
            id: libraryContinue
            visible: count > 0
            width: parent.width
            tileWidth: cell - Theme.posterGap
            height: implicitHeight
            activeFocusOnTab: true
            onResumed: nav.closeRequested()
        }
        Item { width: 1; height: libraryContinue.count > 0 ? Theme.s(8) : 0 }
        Heading { text: "Saved" }
        Muted {
            width: parent.width
            visible: library.items.length === 0
            text: "Your library is empty. Select Add to Library on any film or show."
        }
        // One row at every width, like Discover's filters.
        Row {
            id: libraryFilters
            objectName: "libraryFilters"
            visible: library.items.length > 0
            spacing: Theme.s(8)
            readonly property real boxWidth: Math.max(Theme.s(90), Math.min(Theme.s(200), (libraryPage.width - spacing) / 2))
            LibraryBox {
                objectName: "libraryType"
                width: libraryFilters.boxWidth
                Accessible.name: "Type"
                model: libraryPage.typeChoices.map(c => c[0])
                currentIndex: Math.max(0, libraryPage.typeChoices.findIndex(c => c[1] === preferences.libraryType))
                onActivated: index => preferences.libraryType = libraryPage.typeChoices[index][1]
            }
            LibraryBox {
                objectName: "librarySort"
                width: libraryFilters.boxWidth
                Accessible.name: "Sort by"
                model: libraryPage.sortChoices.map(c => c[0])
                currentIndex: Math.max(0, libraryPage.sortChoices.findIndex(c => c[1] === preferences.librarySort))
                onActivated: index => preferences.librarySort = libraryPage.sortChoices[index][1]
            }
        }
        Muted {
            width: parent.width
            visible: library.items.length > 0 && libraryPage.shownItems.length === 0
            text: preferences.libraryType === "series" ? "No series in your library." : "No movies in your library."
        }
    }
    // One row, like the other shelves: the wheel and the arrow keys move it
    // sideways.
    ListView {
        id: libraryGrid
        objectName: "savedRow"
        anchors { left: parent.left; right: parent.right; top: libraryTop.bottom; topMargin: Theme.s(12) }
        height: (cell - Theme.posterGap) * 1.5 + Theme.s(68) + Theme.posterGlowGutter
        orientation: ListView.Horizontal
        spacing: Theme.posterGap
        clip: true
        activeFocusOnTab: true
        keyNavigationEnabled: true
        boundsBehavior: Flickable.StopAtBounds
        reuseItems: true
        leftMargin: Theme.posterGlowGutter
        rightMargin: Theme.posterGlowGutter
        model: KeyedList { values: libraryPage.shownItems }
        ScrollBar.horizontal: ScrollBar { policy: libraryGrid.contentWidth > libraryGrid.width ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
        // A plain wheel (up and down) scrolls the row sideways.
        WheelHandler {
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
            enabled: libraryGrid.contentWidth > libraryGrid.width
            onWheel: event => {
                const delta = event.angleDelta.x !== 0 ? event.angleDelta.x : event.angleDelta.y
                const most = Math.max(0, libraryGrid.contentWidth - libraryGrid.width + libraryGrid.leftMargin + libraryGrid.rightMargin)
                libraryGrid.contentX = Math.max(-libraryGrid.leftMargin, Math.min(most - libraryGrid.leftMargin, libraryGrid.contentX - delta))
                event.accepted = true
            }
        }
        delegate: PosterTile {
            required property var entry
            required property int index
            item: entry
            posterWidth: cell - Theme.posterGap
            current: ListView.isCurrentItem && libraryGrid.activeFocus
            onActivated: { libraryGrid.currentIndex = index; library.open(entry.key) }
        }
        function openCurrent() {
            const item = libraryPage.shownItems[currentIndex]
            if (item) library.open(item.key)
        }
        Keys.onReturnPressed: openCurrent()
        Keys.onEnterPressed: openCurrent()
    }
}
