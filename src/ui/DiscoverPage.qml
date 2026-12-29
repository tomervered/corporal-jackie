import QtQuick
import CorporalJackie.Player   // KeyedList

// Discover: one list at a time, the whole of it (more loads as it
// scrolls). The type chips, then one row of filters: the add-on, its list,
// the genre, the year, and a filter of this list when the list can be
// searched. Searching every add-on is the box at the top of the page.
Item {
    id: discoverPage
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    function takeFocus() { grid.forceActiveFocus() }
    // Upright on a phone the filters do not fit across: a Filters button
    // opens them in a sheet from the bottom, one under the other, and the
    // picks are written under the button (Tomer, 2026-12-07: they ran off
    // the right edge).
    readonly property bool sheet: nav.tabBarShown
    readonly property string filterSummary: [addonBox.visible ? addonBox.displayText : "", catalogBox.displayText,
        genreBox.visible ? genreBox.displayText : "", yearBox.visible ? yearBox.displayText : ""].filter(t => t !== "").join(" · ")

    // An add-on's lists are named "Add-on · List type".
    function addonOf(c) { const i = c.name.indexOf(" · "); return i >= 0 ? c.name.slice(0, i) : c.name }
    function listOf(c) { const i = c.name.indexOf(" · "); return i >= 0 ? c.name.slice(i + 3) : c.name }
    function sourceKey(c) { return c.adapter + "/" + c.provider }

    // "" = every add-on; else adapter/provider.
    property string addonKey: ""
    readonly property var open: browser.catalogIndex >= 0 ? browser.catalogs[browser.catalogIndex] : null
    onOpenChanged: if (open && addonKey !== "" && sourceKey(open) !== addonKey) addonKey = sourceKey(open)

    // The add-ons with a list of the picked type: [{key, name}].
    readonly property var addons: {
        const out = [], seen = {}
        browser.catalogs.forEach(c => {
            if (nav.discoverType !== "" && c.type !== nav.discoverType) return
            const k = sourceKey(c)
            if (seen[k]) return
            seen[k] = true
            out.push({ key: k, name: addonOf(c) })
        })
        return out
    }
    // The lists of the picked type and add-on, as [name, index in browser.catalogs].
    readonly property var typeCatalogs: {
        const out = []
        browser.catalogs.forEach((c, i) => {
            if (nav.discoverType !== "" && c.type !== nav.discoverType) return
            if (addonKey !== "" && sourceKey(c) !== addonKey) return
            out.push([addonKey !== "" ? listOf(c) : c.name, i])
        })
        return out
    }
    readonly property var types: {
        const seen = [""]
        browser.catalogs.forEach(c => { if (seen.indexOf(c.type) < 0) seen.push(c.type) })
        return seen
    }
    // The filter boxes and type chips don't keep the keyboard after a click
    // or a pick: Up and Down go back to scrolling the posters. (A focused
    // drop-down takes Up and Down itself, and changed the list instead.)
    // Tab still reaches them, and Space opens one.
    component FilterBox: AppCombo {
        id: box
        focusPolicy: Qt.TabFocus
        Connections {
            target: box.popup
            function onClosed() { if (discoverPage.visible) discoverPage.takeFocus() }
        }
    }

    // A type or add-on was picked: open its first list unless the open one fits.
    function keepAListOpen() {
        const fits = open && (nav.discoverType === "" || open.type === nav.discoverType)
                     && (addonKey === "" || sourceKey(open) === addonKey)
        if (!fits && typeCatalogs.length > 0) browser.openCatalog(typeCatalogs[0][1])
    }

    // Wide enough for the type chips and the filters on one line (the
    // Gallery mock-up); else the filters go on a line of their own.
    readonly property bool oneLine: !sheet && width >= Theme.s(1000)
    Column {
        id: discoverBar
        width: parent.width
        spacing: Theme.s(12)
        Item {
            width: parent.width
            height: Math.max(typeChips.height, discoverPage.oneLine ? filterRow.height : 0, filtersButton.visible ? filtersButton.height : 0)
            Row {
                id: typeChips
                anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                spacing: Theme.s(6)
                Repeater {
                    model: discoverPage.types
                    Chip {
                        required property string modelData
                        focusPolicy: Qt.TabFocus
                        text: nav.typeWord(modelData)
                        selected: nav.discoverType === modelData
                        onClicked: { nav.discoverType = modelData; discoverPage.keepAListOpen(); discoverPage.takeFocus() }
                    }
                }
            }
            Item {
                id: inlineSlot
                anchors { left: typeChips.right; leftMargin: Theme.s(28); right: parent.right; verticalCenter: parent.verticalCenter }
                height: discoverPage.oneLine ? filterRow.height : 0
            }
            AppButton {
                id: filtersButton
                objectName: "filtersButton"
                visible: discoverPage.sheet
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                iconName: "filters"
                text: qsTr("Filters")
                onClicked: filterSheet.open()
            }
        }
        Muted {
            objectName: "filterSummary"
            visible: discoverPage.sheet
            width: parent.width
            text: discoverPage.filterSummary
            maximumLineCount: 1
            elide: Text.ElideRight
        }
        // A list that can be searched: its own line under the summary.
        Item { id: sheetSearchSlot; visible: discoverPage.sheet && listSearch.visible; width: parent.width; height: visible ? listSearch.height : 0 }
        // Where the filters are, unless they are in the sheet or beside the chips.
        Item { id: barSlot; width: parent.width; height: discoverPage.sheet || discoverPage.oneLine ? 0 : filterRow.height; visible: !discoverPage.sheet }
        // One row at any width: the boxes keep their usual widths when they
        // fit and all narrow by the same share when they do not, down to
        // 90 x scale each. Was a Flow, which wrapped Filter this list (and
        // on narrow windows the year and genre) to a second line.
        Flow {
            id: filterRow
            objectName: "filterRow"
            parent: discoverPage.oneLine ? inlineSlot : barSlot
            width: parent.width
            spacing: nav.tv ? Theme.s(12) : Theme.s(8)
            readonly property real catalogWidth: nav.tv ? Theme.s(230) : Math.min(Theme.s(300), Math.max(Theme.s(200), discoverPage.width * 0.24))
            readonly property var wanted: [
                addonBox.visible ? Theme.s(nav.tv ? 180 : 210) : 0, catalogWidth, genreBox.visible ? Theme.s(nav.tv ? 170 : 200) : 0,
                yearBox.visible ? Theme.s(nav.tv ? 140 : 150) : 0, listSearch.visible && !discoverPage.sheet ? Theme.s(nav.tv ? 227 : 240) : 0]
            // A TV: the boxes on the right, the type pills on the left
            // (TV mock-up 04).
            readonly property real used: wanted.reduce((a, w, i) => a + (w > 0 ? fit(i) : 0), 0) + spacing * Math.max(0, shown - 1)
            readonly property real spare: nav.tv && discoverPage.oneLine ? Math.max(0, width - used) : 0
            leftPadding: Theme.rtl ? 0 : spare
            rightPadding: Theme.rtl ? spare : 0
            readonly property int shown: wanted.filter(w => w > 0).length
            readonly property real share: Math.min(1, (width - spacing * Math.max(0, shown - 1))
                                                      / Math.max(1, wanted.reduce((a, b) => a + b, 0)))
            function fit(i) { return Math.max(Theme.s(90), Math.floor(wanted[i] * share)) }
            FilterBox {
                id: addonBox
                objectName: "addonFilter"
                label: discoverPage.width >= Theme.s(900) ? qsTr("Add-on") : ""
                visible: discoverPage.addons.length > 1
                width: filterRow.fit(0)
                Accessible.name: qsTr("Add-on")
                model: [qsTr("All add-ons")].concat(discoverPage.addons.map(a => a.name))
                currentIndex: discoverPage.addonKey === "" ? 0 : 1 + discoverPage.addons.findIndex(a => a.key === discoverPage.addonKey)
                onActivated: index => {
                    discoverPage.addonKey = index === 0 ? "" : discoverPage.addons[index - 1].key
                    discoverPage.keepAListOpen()
                }
            }
            FilterBox {
                id: catalogBox
                objectName: "catalogPicker"
                label: discoverPage.width >= Theme.s(900) ? qsTr("List") : ""
                width: filterRow.fit(1)
                Accessible.name: qsTr("List")
                model: discoverPage.typeCatalogs.map(c => c[0])
                currentIndex: discoverPage.typeCatalogs.findIndex(c => c[1] === browser.catalogIndex)
                displayText: currentIndex >= 0 ? currentText : qsTr("Pick a list")
                onActivated: index => browser.openCatalog(discoverPage.typeCatalogs[index][1], "", "")
            }
            FilterBox {
                id: genreBox
                objectName: "genrePicker"
                label: discoverPage.width >= Theme.s(900) ? qsTr("Genre") : ""
                visible: browser.genres.length > 0
                width: filterRow.fit(2)
                Accessible.name: qsTr("Genre")
                model: (discoverPage.open && discoverPage.open.genreRequired ? [] : [qsTr("All genres")]).concat(browser.genres)
                currentIndex: Math.max(0, model.indexOf(browser.genre === "" ? "All genres" : browser.genre))
                onActivated: index => browser.openCatalog(browser.catalogIndex, "", model[index] === qsTr("All genres") ? "" : model[index], browser.year)
            }
            // For a list that declares a year filter (WikiMaze does).
            FilterBox {
                id: yearBox
                objectName: "yearPicker"
                label: discoverPage.width >= Theme.s(900) ? qsTr("Year") : ""
                visible: browser.years.length > 0
                width: filterRow.fit(3)
                Accessible.name: qsTr("Year")
                model: [qsTr("Any year")].concat(browser.years)
                currentIndex: Math.max(0, model.indexOf(browser.year === "" ? "Any year" : browser.year))
                onActivated: index => browser.openCatalog(browser.catalogIndex, "", browser.genre, model[index] === qsTr("Any year") ? "" : model[index])
            }
            // Only for a list that can be searched: the others have no box
            // that does nothing. The search at the top asks every add-on.
            AppField {
                id: listSearch
                objectName: "listFilter"
                parent: discoverPage.sheet ? sheetSearchSlot : filterRow
                visible: discoverPage.open !== null && discoverPage.open.searchable
                width: discoverPage.sheet ? parent.width : filterRow.fit(4)
                search: true
                text: browser.search
                placeholderText: qsTr("Search List")
                onAccepted: { browser.openCatalog(browser.catalogIndex, text, browser.genre, browser.year); discoverPage.takeFocus() }
            }
        }
        Muted {
            width: parent.width
            visible: text !== ""
            text: browser.itemsLoading && browser.items.length === 0 ? qsTr("Loading…")
                : browser.itemsError !== "" ? qsTr("This list could not be loaded: %1").arg(browser.itemsError)
                : browser.catalogs.length === 0 ? qsTr("Nothing to browse yet. Install an add-on, or add one of your folders under Local.")
                : discoverPage.open && discoverPage.open.searchOnly && browser.search === "" ? qsTr("This list only shows what you search for. Type in Filter this list.")
                : !browser.itemsLoading && browser.items.length === 0 && browser.catalogIndex >= 0 ? qsTr("Nothing here.")
                : ""
        }
    }
    // Updated in place: a new page adds posters without reloading the others.
    KeyedList { id: gridModel; values: browser.items }
    GridView {
        id: grid
        objectName: "discoverGrid"
        // A TV: the posters line up with the filters above them, the
        // glow's room goes out past the page's sides (TV mock-up).
        anchors { left: parent.left; right: parent.right; top: discoverBar.bottom; bottom: parent.bottom
                  topMargin: nav.tv ? Theme.s(9) : nav.tabBarShown ? Theme.s(4) : Theme.s(18)
                  leftMargin: grid.edge ? -Theme.posterGlowGutter : 0; rightMargin: grid.edge ? -Theme.posterGlowGutter - grid.gap : 0 }
        // A TV and a phone held upright: the posters lined up with the page's
        // sides (mock-ups 04).
        readonly property bool edge: nav.tv || nav.tabBarShown
        readonly property real minTileWidth: nav.tv ? Theme.s(118) : !nav.phone ? Theme.s(140) : nav.tabBarShown ? Theme.s(100) : Theme.s(96)
        readonly property real gap: nav.tv ? Theme.s(18) : nav.tabBarShown ? Theme.s(17) : Theme.posterGap
        readonly property real pageWidth: edge ? width - Theme.posterGlowGutter * 2 - gap : width - Theme.s(14)
        readonly property int columns: Math.max(2, Math.floor((pageWidth + gap) / (minTileWidth + gap)))
        cellWidth: edge ? Math.floor((pageWidth + gap) / columns) : Math.floor((width - Theme.s(26)) / columns)
        // A TV: room for the focused poster to grow (PosterTile, 1.08) above
        // its top without covering the year of the one over it (Tomer,
        // 2026-12-14).
        cellHeight: (cellWidth - gap) * 1.5 + (nav.tv ? Theme.s(69) + Math.ceil((cellWidth - gap) * 1.5 * 0.04) : nav.tabBarShown ? Theme.s(64) : Theme.s(58) + Theme.s(20))
        clip: true
        activeFocusOnTab: true
        keyNavigationEnabled: true
        boundsBehavior: Flickable.StopAtBounds
        Component.onCompleted: if ("reuseItems" in grid) grid.reuseItems = true
        leftMargin: Theme.rtl ? 0 : Theme.posterGlowGutter
        rightMargin: Theme.rtl ? Theme.posterGlowGutter : 0
        model: gridModel
        ScrollBar.vertical: ScrollBar {}
        delegate: PosterTile {
            required property var entry
            required property int index
            item: entry
            posterWidth: grid.cellWidth - grid.gap
            current: GridView.isCurrentItem && grid.activeFocus
            ownTip: !discoverPage.previews
            onHoveredChanged: if (discoverPage.previews) hovered ? previewCard.offer(this, index) : previewCard.leave()
            onActivated: { previewCard.close(); grid.currentIndex = index; nav.openItem(() => browser.openItem(index)) }
        }
        Keys.onReturnPressed: nav.openItem(() => browser.openItem(currentIndex))
        Keys.onEnterPressed: nav.openItem(() => browser.openItem(currentIndex))
        onAtYEndChanged: if (atYEnd && count > 0) browser.loadMore()
        // When the window's width changes, the cells change size and the
        // rows move: the poster at the top left is kept at the top, so the
        // page does not jump to other posters while the window is resized.
        property int topIndex: 0
        property bool keepingTop: false
        onContentYChanged: if (!keepingTop) topIndex = Math.max(0, indexAt(1, contentY + 1))
        function keepTop() {
            if (count === 0 || topIndex <= 0) { keepingTop = false; return }
            forceLayout()
            positionViewAtIndex(topIndex, GridView.Beginning)
            keepingTop = false
        }
        onCellWidthChanged: { keepingTop = true; Qt.callLater(keepTop) }
        onCellHeightChanged: { keepingTop = true; Qt.callLater(keepTop) }
        footer: Muted { width: grid.width; height: browser.itemsLoading && browser.items.length > 0 ? Theme.s(28) : 0; text: height > 0 ? qsTr("Loading more…") : "" }
    }

    // Resting the pointer on a poster shows what it is (Settings > Posters and images).
    // For a pointer only: a TV and a phone open the title instead.
    readonly property bool previews: preferences.discoverPreviews && !nav.phone && !nav.tv
    DiscoverPreview {
        id: previewCard
        nav: discoverPage.nav
        area: grid
        onOpened: index => { grid.currentIndex = index; nav.openItem(() => browser.openItem(index)) }
    }
    onVisibleChanged: if (!visible) previewCard.close()

    // Upright on a phone: the filters as rows of pills in a sheet from the
    // foot of the screen (Gallery mock-up, 2026-12-13).
    component SheetChips: Column {
        id: section
        property string title
        property var names: []
        property int picked: -1
        signal chosen(int index)
        width: parent ? parent.width : Theme.s(300)
        spacing: Theme.s(8)
        visible: names.length > 0
        PlainText { anchors.left: parent.left; text: section.title; color: Theme.muted; font.pixelSize: Theme.s(14) }
        Flow {
            width: parent.width
            spacing: Theme.s(8)
            Repeater {
                model: section.names
                Chip {
                    required property string modelData
                    required property int index
                    text: modelData
                    selected: section.picked === index
                    onClicked: section.chosen(index)
                }
            }
        }
    }
    Popup {
        id: filterSheet
        objectName: "filterSheet"
        parent: discoverPage.Window.contentItem   // the whole window
        modal: true
        width: parent ? parent.width : Theme.s(400)
        height: Math.min(implicitHeight, parent ? parent.height * 0.82 : implicitHeight)
        x: 0
        y: parent ? parent.height - height : 0
        padding: Theme.s(18)
        topPadding: Theme.s(10)
        bottomPadding: Theme.s(24)
        background: Rectangle {
            color: Theme.panel
            radius: Theme.s(24)
            // Square at the foot: only the top corners are round.
            Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: parent.radius; color: parent.color }
        }
        contentItem: Column {
            spacing: Theme.s(16)
            Rectangle { anchors.horizontalCenter: parent.horizontalCenter; width: Theme.s(36); height: Theme.s(4); radius: Theme.s(2); color: Theme.line }
            PageTitle { text: qsTr("Filters"); font.pixelSize: Theme.s(26) }
            Flickable {
                id: sheetScroll
                width: parent.width
                height: Math.min(sheetBody.implicitHeight, (filterSheet.parent ? filterSheet.parent.height * 0.82 : 600) - Theme.s(150))
                contentHeight: sheetBody.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                Column {
                    id: sheetBody
                    width: sheetScroll.width
                    spacing: Theme.s(18)
                    SheetChips {
                        title: qsTr("Add-on")
                        names: discoverPage.addons.length > 1 ? addonBox.model : []
                        picked: addonBox.currentIndex
                        onChosen: index => addonBox.activated(index)
                    }
                    SheetChips {
                        title: qsTr("List")
                        names: catalogBox.model
                        picked: catalogBox.currentIndex
                        onChosen: index => catalogBox.activated(index)
                    }
                    SheetChips {
                        title: qsTr("Genre")
                        names: genreBox.visible ? genreBox.model : []
                        picked: genreBox.currentIndex
                        onChosen: index => genreBox.activated(index)
                    }
                    Column {
                        visible: yearBox.visible
                        width: parent.width
                        spacing: Theme.s(8)
                        PlainText { anchors.left: parent.left; text: qsTr("Year"); color: Theme.muted; font.pixelSize: Theme.s(14) }
                        AppCombo {
                            width: parent.width
                            model: yearBox.model
                            currentIndex: yearBox.currentIndex
                            onActivated: index => yearBox.activated(index)
                        }
                    }
                }
            }
            AppButton { primary: true; width: parent.width; implicitHeight: Theme.s(48); centered: true; text: qsTr("Done"); onClicked: filterSheet.close() }
        }
    }
}
