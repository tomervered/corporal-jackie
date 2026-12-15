import QtQuick
import QtQuick.Controls.Basic
import CorporalJackie.Player   // KeyedList

// What a search of all the add-ons found, a row per list.
Flickable {
    id: searchPage
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    // The search box is the one at the top of every page.
    // WikiMaze's own search (src/sources/WikiMazeSearch.h), when it is installed
    // and new enough: its row comes first, with filters under the type chips.
    readonly property var wm: browser.wikimaze
    readonly property bool wmOn: wm.available && !wm.unsupported
    property string genreKey: ""
    property string yearOption: ""
    property bool customYear: false
    property string listId: ""
    readonly property string query: browser.searchAllText
    readonly property bool filtersOn: genreKey !== "" || yearOption !== "" || listId !== ""
    readonly property bool wmShown: wmOn && (query !== "" || filtersOn)
    function askWikimaze(live) { wm.search(query, nav.searchType, genreKey, yearOption, listId, live === true) }
    onQueryChanged: askWikimaze(false)
    Connections {
        target: nav
        function onSearchTypeChanged() { searchPage.listId = ""; searchPage.askWikimaze(false) }
    }
    Component.onCompleted: wm.loadFilters()
    // A genre chip for each genre of the type, with how many of the answer have it.
    function genreChips() {
        const counts = wm.genreCounts
        const haveCounts = Object.keys(counts).length > 0
        return wm.genres
            .filter(g => (nav.searchType === "" || g[nav.searchType]) && (!haveCounts || counts[g.key] > 0 || g.key === genreKey))
            .map(g => ({ key: g.key, label: g.label + (counts[g.key] ? "  " + counts[g.key] : "") }))
    }
    function yearChips() {
        const now = new Date().getFullYear()
        return [String(now), String(now - 1), "2020s", "2010s", "2000s", "1990s", "1980s", "Older"]
    }
    // A TV: the filters' names in a column of their own (TV mock-up 03).
    readonly property real labelWidth: Theme.s(75)
    // A TV: nine posters across, as the mock-up's results.
    readonly property real tileWidth: nav.tv ? Theme.s(106) : nav.tabBarShown ? Theme.s(118) : Theme.s(140)
    readonly property real tileGap: nav.tv ? Theme.s(18) : nav.tabBarShown ? Theme.s(17) : Theme.posterGap
    function listChips() { return wm.lists.filter(l => l.type === nav.searchType) }
    function takeFocus() { if (wmShown && wmRow.visible) wmRow.takeFocus(); else if (searchRows.count > 0 && searchRows.itemAt(0).visible) searchRows.itemAt(0).takeFocus(); else searchType.children[0].forceActiveFocus() }

    contentHeight: searchColumn.implicitHeight + Theme.s(24)
    clip: true
    ScrollBar.vertical: ScrollBar {}
    Column {
        id: searchColumn
        width: searchPage.width - Theme.s(14)
        spacing: nav.tv ? Theme.s(14) : Theme.s(22)
        Muted {
            width: parent.width
            visible: browser.searchAllText !== ""
            text: "Results for “" + browser.searchAllText + "” from every add-on that can search."
        }
        // A TV has these in the header, right of the field (TV mock-up 03).
        Flow {
            id: searchType
            visible: !nav.tv
            width: parent.width
            spacing: Theme.s(6)
            Repeater {
                model: ["", "movie", "series"]
                Chip {
                    required property string modelData
                    text: nav.typeWord(modelData)
                    selected: nav.searchType === modelData
                    onClicked: { nav.searchType = modelData; browser.searchAll(browser.searchAllText, modelData) }
                }
            }
        }
        // Filters for WikiMaze's search; all off until one is touched.
        Column {
            width: parent.width
            spacing: Theme.s(8)
            visible: searchPage.wmOn
            Row {
                spacing: Theme.s(10)
                Muted { text: "Genre"; width: nav.tv ? searchPage.labelWidth : implicitWidth; height: genreBox.height; verticalAlignment: Text.AlignVCenter }
                AppCombo {
                    id: genreBox
                    objectName: "genrePicker"
                    width: Theme.s(220)
                    Accessible.name: "Genre"
                    readonly property var chips: searchPage.genreChips()
                    model: ["Any genre"].concat(chips.map(g => g.label))
                    currentIndex: Math.max(0, chips.findIndex(g => g.key === searchPage.genreKey) + 1)
                    onActivated: index => { searchPage.genreKey = index === 0 ? "" : chips[index - 1].key; searchPage.askWikimaze(false) }
                }
            }
            Flow {
                width: parent.width
                spacing: Theme.s(6)
                Muted { text: "Year"; width: nav.tv ? searchPage.labelWidth : implicitWidth; height: Theme.s(nav.tv ? 39 : 34); verticalAlignment: Text.AlignVCenter }
                Repeater {
                    model: searchPage.yearChips()
                    Chip {
                        required property string modelData
                        text: modelData
                        selected: searchPage.yearOption === modelData
                        onClicked: { searchPage.customYear = false; searchPage.yearOption = selected ? "" : modelData; searchPage.askWikimaze(false) }
                    }
                }
                Chip {
                    objectName: "customYearChip"
                    text: "Custom"
                    selected: searchPage.customYear
                    onClicked: {
                        searchPage.customYear = !searchPage.customYear
                        if (!searchPage.customYear) { searchPage.yearOption = ""; searchPage.askWikimaze(false) }
                        else { searchPage.yearOption = ""; customField.forceActiveFocus() }
                    }
                }
                AppField {
                    id: customField
                    objectName: "customYearField"
                    visible: searchPage.customYear
                    width: Theme.s(200)
                    placeholderText: "1995 or 1995-2003"
                    onAccepted: { searchPage.yearOption = text.trim(); searchPage.askWikimaze(false) }
                }
            }
            Flow {
                width: parent.width
                spacing: Theme.s(6)
                visible: nav.searchType !== "" && searchPage.listChips().length > 0
                Muted { text: "Search in"; width: nav.tv ? searchPage.labelWidth : implicitWidth; height: Theme.s(nav.tv ? 39 : 34); verticalAlignment: Text.AlignVCenter }
                Chip {
                    text: "Everything"
                    selected: searchPage.listId === ""
                    onClicked: { searchPage.listId = ""; searchPage.askWikimaze(false) }
                }
                Repeater {
                    model: searchPage.listChips()
                    Chip {
                        required property var modelData
                        text: modelData.name
                        selected: searchPage.listId === modelData.id
                        onClicked: { searchPage.listId = selected ? "" : modelData.id; searchPage.askWikimaze(false) }
                    }
                }
            }
        }
        PosterRow {
            id: wmRow
            objectName: "wikimazeRow"
            visible: searchPage.wmShown
            title: "WikiMaze" + (searchPage.wm.total > searchPage.wm.results.length ? "  ·  " + searchPage.wm.total + " found" : "")
            items: searchPage.wm.results
            loading: searchPage.wm.loading
            error: searchPage.wm.error
            near: y + height >= searchPage.contentY - searchPage.height / 2
                  && y <= searchPage.contentY + searchPage.height * 1.5
            minTileWidth: searchPage.tileWidth
            gap: searchPage.tileGap
            bleed: nav.tv || nav.tabBarShown
            bleedSide: Theme.posterGlowGutter
            onOpened: i => nav.openItem(() => browser.openWikimazeItem(i))
            onFocusedIn: nav.reveal(searchPage, wmRow)
        }
        AppButton {
            objectName: "wikimazeLiveButton"
            visible: searchPage.wmShown && !searchPage.wm.loading
            text: "Search again"
            onClicked: searchPage.askWikimaze(true)
        }
        Muted {
            width: parent.width
            visible: text !== ""
            text: browser.searchAllText === "" ? ""
                : browser.searchRows.length === 0 && searchPage.wmOn ? ""
                : browser.searchRows.length === 0 ? "None of your add-ons can search" + (nav.searchType ? " " + nav.typeWord(nav.searchType).toLowerCase() : "") + "."
                : browser.searchRows.every(r => !r.loading && r.items.length === 0)
                  && !(searchPage.wmOn && (searchPage.wm.loading || searchPage.wm.results.length > 0)) ? "Nothing found for “" + browser.searchAllText + "”."
                : ""
        }
        KeyedList { id: searchRowsModel; keyRole: "catalog"; values: browser.searchRows }
        Repeater {
            id: searchRows
            model: searchRowsModel
            PosterRow {
                id: searchRow
                required property var entry
                required property int index
                // Lists with nothing found are left out once they answer.
                visible: entry.loading || entry.items.length > 0
                title: entry.name
                items: entry.items
                minTileWidth: searchPage.tileWidth
                gap: searchPage.tileGap
                bleed: nav.tv || nav.tabBarShown
                bleedSide: Theme.posterGlowGutter
                loading: entry.loading
                error: entry.error
                near: y + height >= searchPage.contentY - searchPage.height / 2
                      && y <= searchPage.contentY + searchPage.height * 1.5
                onOpened: i => nav.openItem(() => browser.openRowItem(true, index, i))
                onFocusedIn: nav.reveal(searchPage, searchRow)
            }
        }
    }
}
