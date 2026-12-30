import QtQuick
import "Format.js" as Format

// The app's pages: Home, Discover, search results, an item's details, the
// ways to play it, Library, Add-ons, Local (your folders) and Settings, with
// the side bar and a search box at the top of each. They fill the window
// when nothing plays, and cover the video when opened with B. They bind to
// `browser` and `library`; picking a way to play hands it to the session.
//
// Keyboard: Tab moves between controls and rows, arrow keys move inside a
// row or grid, Enter opens, Escape goes back.
Rectangle {
    id: pages

    property string page: "home"   // home, discover, search, detail, streams, library, addons, folders, downloads, more
    // A phone (Main.phoneLayout). Upright: a bottom tab bar (Home, Discover,
    // Library, Downloads, More) in place of the side bar, which gives the
    // posters its width; More holds Add-ons, Local and Settings. Sideways:
    // the side bar's icons only, close together.
    property bool phone: false
    readonly property bool tabBarShown: phone && height > width
    // An Android TV (Main.tvLayout): tabs at the top in place of the side
    // bar, and a wider margin for the TV's edges.
    property bool tv: false
    // Settings shows over whichever page is open, and closes back to it.
    property bool settingsOpen: false
    readonly property string shownPage: settingsOpen ? "settings" : page
    readonly property var titles: ({
        home: qsTr("Home"), discover: qsTr("Discover"), search: qsTr("Search"), library: qsTr("Library"),
        addons: qsTr("Add-ons"), folders: qsTr("Local"), downloads: qsTr("Downloads"), settings: qsTr("Settings"), more: qsTr("More"), detail: "", calendar: qsTr("Calendar"),
        liveTv: qsTr("Live TV")
    })
    // What a way to a page looks like, in the side bar, the TV's tabs and
    // the phone's tab bar.
    readonly property var icons: ({
        home: "home", discover: "discover", library: "library",
        downloads: "downloads", addons: "addons", folders: "local", more: "more", liveTv: "live"
    })
    function label(name) {
        return name === "downloads" && downloads.activeCount > 0 ? qsTr("Downloads (%1)").arg(downloads.activeCount) : titles[name]
    }
    property var history: []
    property string searchType: ""     // the type picked on the search page; "" = all
    property string discoverType: ""   // the type picked on Discover
    property string streamSort: "best" // how ways to play are ordered: best, seeders, largest, smallest
    property var hiddenProviders: []   // add-ons whose ways to play are left out
    property string pendingSettingsGroup: ""
    signal closeRequested()        // back to the video
    signal leaveRequested()        // Back on the first page, with nothing behind it
    signal settingsRequested()     // opens or closes Settings
    signal openFileRequested()
    signal openLinkRequested()
    signal message(string text, bool isError)

    color: Theme.background

    function go(next) {
        if (next === page) return
        history = history.concat([page])
        page = next
    }
    // An add-on link from outside (a stremio:// link clicked in the
    // browser): the Add-ons page shows it with the usual install question.
    property string addonOffer: ""
    function offerAddon(link) {
        addonOffer = link
        goTop("addons")
    }
    // Top-level pages from the side bar start a fresh history.
    function goTop(next) {
        if (settingsOpen) settingsRequested()
        history = []
        page = next
        Qt.callLater(focusPage)
    }
    function openDiscover() {
        if (browser.catalogIndex < 0 && browser.catalogs.length > 0) browser.openCatalog(0)
        goTop("discover")
    }
    // A search of every add-on, from the box at the top of every page.
    function searchAll(text) {
        if (text.trim() === "") return
        browser.searchAll(text, searchType)
        if (settingsOpen) settingsRequested()
        go("search")
    }
    // Settings, opened at one of its groups.
    function openSettingsAt(title) {
        pendingSettingsGroup = title
        if (!settingsOpen) settingsRequested()
        showSettingsGroup()
    }
    function showSettingsGroup() {
        if (settingsPage.item && pendingSettingsGroup !== "") {
            settingsPage.item.openGroup(pendingSettingsGroup)
            pendingSettingsGroup = ""
        }
    }
    function back() {
        if (history.length > 0) {
            page = history[history.length - 1]
            history = history.slice(0, -1)
        } else if (page !== "home") {
            page = "home"
        } else if (session.hasMedia) {
            closeRequested()
        } else {
            leaveRequested()
        }
    }
    // Called when the pages appear.
    function show() {
        // Nothing is asked of the add-ons before the first-run answer.
        if (browser.homeRows.length === 0 && preferences.privacyChosen) browser.loadHome()
        focusPage()
    }
    Connections {
        target: preferences
        function onPrivacyChanged() {
            if (pages.visible && preferences.privacyChosen && browser.homeRows.length === 0) browser.loadHome()
        }
    }
    function openItem(open) {   // open: a function that sets browser.detail
        open()
        go("detail")
    }
    // Scrolls a page so an item in it shows whole.
    function reveal(flick, item) {
        const top = item.mapToItem(flick.contentItem, 0, 0).y
        if (top < flick.contentY) flick.contentY = Math.max(0, top - Theme.s(12))
        else if (top + item.height > flick.contentY + flick.height)
            flick.contentY = Math.min(flick.contentHeight - flick.height, top + item.height - flick.height + Theme.s(12))
    }
    // An add-on's own setup page (Configure, or an add-on that needs setting
    // up before it installs): in the browser. Its Install button gives a
    // stremio:// link, which comes back here and replaces the add-on in
    // place. A TV has no browser to send it to: its address is shown.
    function openAddonSetup(name, page) {
        if (Theme.tenFoot) {
            pages.message(qsTr("Set up %1 on a phone or computer at %2, then install the link it gives you.").arg(name).arg(page), false)
            return
        }
        Qt.openUrlExternally(page)
        pages.message(qsTr("Opened %1's setup page in your browser. Its Install button sends the new link here.").arg(name), false)
    }
    // The same inside a sentence; German keeps the capital there.
    function typeInText(type) {
        return type === "movie" ? qsTr("movies") : type === "series" ? qsTr("series") : type === "channel" ? qsTr("channels") : type
    }
    function typeWord(type) {
        return type === "movie" ? qsTr("Movies") : type === "series" ? qsTr("Series") : type === "tv" ? qsTr("TV")
             : type === "channel" ? qsTr("Channels") : type === "" ? qsTr("All") : type.charAt(0).toUpperCase() + type.slice(1)
    }

    Connections {
        target: browser
        function onNotice(text, isError) { pages.message(text, isError) }
        function onAddonSetupNeeded(name, page) { pages.openAddonSetup(name, page) }
        function onPlayStarted(title) { pages.closeRequested() }
        // A trailer on YouTube: its page, in the browser or the YouTube app.
        function onOpenPageRequested(page) {
            if (!Qt.openUrlExternally(page)) pages.message(qsTr("Nothing on this device opens %1").arg(page), true)
            else if (!Theme.tenFoot) pages.message(qsTr("Opened the trailer on YouTube."), false)
        }
        // Details arrive after the page opens: then it is known whether
        // there are episodes to move through.
        function onDetailChanged() { if (pages.page === "detail" && !browser.detailLoading) Qt.callLater(pages.focusPage) }
    }
    Connections {
        target: library
        function onOpenRequested() { pages.go("detail") }
    }

    // Clicks and scrolls stay here, away from the video below.
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: wheel => wheel.accepted = true }
    // Escape closes Settings, else goes back. Settings' own controls let it
    // through (a closed drop-down, a switch), so it works from any of them.
    function stepBack() { if (settingsOpen) settingsRequested(); else back() }
    Keys.onEscapePressed: stepBack()
    Keys.onBackPressed: stepBack()
    // Shortcuts that work on every page, unless a text field takes the key.
    Keys.onPressed: event => {
        switch (event.key) {
        case Qt.Key_P: pages.settingsRequested(); break
        case Qt.Key_O: pages.openFileRequested(); break
        case Qt.Key_U: pages.openLinkRequested(); break
        case Qt.Key_B: if (session.hasMedia) pages.closeRequested(); break
        case Qt.Key_Slash: pages.focusSearch(); break
        // Enter presses the focused button, as Space does.
        case Qt.Key_Return: case Qt.Key_Enter: {
            // click() is Qt 6.8 and later; before that, send the signal.
            const focused = pages.Window.activeFocusItem
            if (focused && typeof focused.click === "function") focused.click()
            else if (focused && typeof focused.clicked === "function") focused.clicked()
            else return
            break
        }
        default: return
        }
        event.accepted = true
    }
    onVisibleChanged: if (visible) show()
    // Each page starts with the keyboard on its main list, so arrows and
    // Enter work at once.
    onPageChanged: {
        if (topPages.indexOf(page) >= 0) lastTop = page
        Qt.callLater(focusPage)
    }
    onSettingsOpenChanged: {
        if (!settingsOpen) pendingSettingsGroup = ""
        Qt.callLater(focusPage)
    }
    function focusPage() {
        // The first-run screen keeps the keyboard until it is answered.
        if (!visible || !preferences.privacyChosen) return
        const current = shownPage === "home" ? homePage : pageLoaders[shownPage]?.item
        if (current) current.takeFocus()
    }
    Component.onCompleted: if (visible) show()
    readonly property var pageLoaders: ({
        search: searchPage, discover: discoverPage, detail: detailPage, streams: streamsPage,
        library: libraryPage, addons: addonsPage, folders: foldersPage, downloads: downloadsPage, settings: settingsPage,
        more: morePage, calendar: calendarPage, liveTv: liveTvPage
    })

    // Incubate on first visit and retain scroll position on return.
    // A movie's page is built ahead, in the background, a moment after the
    // app starts: built on the first open, it showed empty for about half a
    // second before its title and Find Streams button.
    Timer {
        interval: 500
        running: pages.visible
        onTriggered: { detailPage.active = true; streamsPage.active = true }
    }
    // A video took over the window: the pages it was not opened from leave
    // memory, posters and all. The one it came from and those behind it
    // (Back) stay as they were left. A little later, so that a video closed
    // at once costs nothing.
    Timer {
        interval: 5000
        running: !pages.visible
        onTriggered: {
            for (const route in pages.pageLoaders)
                if (route !== pages.shownPage && route !== pages.page && pages.history.indexOf(route) < 0)
                    pages.pageLoaders[route].active = false
        }
    }
    component PageLoader: Loader {
        id: loader
        required property string route
        // By name, so that a page's code is read when it is first wanted,
        // on Qt's loading thread, and not before the window shows.
        required property string file
        property var start: ({ nav: pages })
        function name() { setSource(file, start) }   // Qt forgets `start` once the page is made
        anchors.fill: pageArea
        visible: pages.shownPage === route
        asynchronous: true
        active: false
        onVisibleChanged: if (visible) active = true
        onActiveChanged: if (!active) name()
        Component.onCompleted: { name(); if (visible) active = true }
        onLoaded: {
            if (route === "settings") item.closeRequested.connect(pages.settingsRequested)
            if (!visible) return
            if (route === "settings") pages.showSettingsGroup()
            Qt.callLater(pages.focusPage)
        }
    }

    // --- Gamepad and remote ------------------------------------------------------

    // The top-level pages in the order LB and RB step through them, the
    // order of the side bar, the TV's tabs and the phone's tab bar.
    // Live TV, once an add-on brings a channel guide.
    readonly property var barPages: ["home", "discover", "library"].concat(liveGuide.available ? ["liveTv"] : [])
                                    .concat(["downloads", "addons", "folders"])
    readonly property var tabPages: ["home", "discover", "library", "downloads", "more"]
    readonly property var topPages: phone ? tabPages : barPages
    property string lastTop: "home"
    function openTop(name) {
        if (name === "discover") openDiscover()
        else goTop(name)
    }
    // LB / RB: the page before or after the one that shows. From Settings
    // (the last stop on a TV, where it is a tab) they go on round.
    function cyclePage(step) {
        const order = tv ? topPages.concat(["settings"]) : topPages
        const at = order.indexOf(settingsOpen ? "settings" : topPages.indexOf(page) >= 0 ? page : lastTop)
        const next = order[(Math.max(0, at) + step + order.length) % order.length]
        if (next === "settings") { if (!settingsOpen) settingsRequested() }
        else openTop(next)
        Theme.buzz("tick")
    }
    // The search page, with the keyboard in its field.
    function openSearch() {
        goTop("search")
        Qt.callLater(() => { globalSearch.forceActiveFocus(); globalSearch.selectAll() })
    }
    // "/" and Y: the side bar's field where there is one, else the search page.
    function focusSearch() {
        const field = sideParts.item?.search
        if (field?.visible) { field.forceActiveFocus(); field.selectAll() }
        else openSearch()
    }

    // Searches every add-on. Escape empties it first.
    component SearchBox: AppField {
        search: true
        Accessible.name: qsTr("Search all your add-ons")
        onAccepted: pages.searchAll(text)
        Keys.onEscapePressed: event => {
            if (text !== "") { text = ""; event.accepted = true } else event.accepted = false
        }
    }

    // --- Side bar (desktop, and a phone held sideways) -----------------------------
    //
    // The same on every page, Settings included (Tomer, 2026-12-13): the
    // logo and name with the fold button, a search field, then Home,
    // Discover, Library, Downloads, Add-ons and Local. Settings is the gear
    // at the top right of every page. Folded, it is a rail of icons, the
    // fold button above the logo and a search icon under it.
    //
    // In a narrow window (under 1100 x scale: a maximized 10 inch laptop, or a
    // window dragged small) the side bar keeps only its icons, each with its
    // name as a tooltip, and the page gets the room. The side bar's own button
    // folds it to the icons in any window, and the choice is kept
    // (Preferences.sideBarCollapsed). A TV has tabs at the top instead, and a
    // phone held upright a tab bar at the foot.
    readonly property bool narrowSide: pages.width < Theme.s(1100)
    readonly property bool compactSide: narrowSide || preferences.sideBarCollapsed || phone
    readonly property bool sideShown: !tv && !tabBarShown
    // How far a page's art at the top (Home, a title's details) runs out
    // past the page: up behind the header and the TV's tabs, and out over
    // the page's side margins (Gallery look, 2026-12-13).
    readonly property real bleedTop: content.y + pageArea.y
    readonly property real bleedSide: content.sideMargin
    // How far a page runs on under the phone's tab bar to the window's foot,
    // and where the middle of the header's line is (Back, the gear), both for
    // a page that scrolls behind them.
    readonly property real bleedFoot: tabBarShown ? pages.height - content.y - content.height : 0
    readonly property real headerMiddle: content.y + header.lineHeight / 2

    Rectangle {
        id: sideBar
        objectName: "sideBar"
        // The pad comes into the side bar at the page shown: its `selected`
        // button (InputRouter).
        readonly property bool focusSelected: true
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        visible: pages.sideShown
        width: !pages.sideShown ? 0 : pages.compactSide ? Theme.s(64) : Theme.sideBarWidth
        color: Theme.panel
        Rectangle { anchors { right: parent.right; top: parent.top; bottom: parent.bottom } width: 1; color: Theme.divider }

        // Made where it shows: a TV has tabs instead.
        Loader {
            id: sideParts
            anchors.fill: parent
            active: pages.sideShown || item !== null
            sourceComponent: Item {
                readonly property Item search: sideSearch
                // Folds the side bar to its icons and back: small, at the top right,
                // level with the logo; folded, in a row of its own above the logo.
                // Only the stripes, no round highlight behind them (Tomer). Its tip
                // opens to the right, off the logo. A narrow window shows only the
                // icons anyway, so it is not there.
                IconButton {
                    id: sideBarToggle
                    objectName: "sideBarToggle"
                    z: 1
                    visible: !pages.narrowSide && !pages.phone
                    width: Theme.s(28); height: Theme.s(28)
                    iconSize: Theme.s(20)
                    iconColor: Theme.accent
                    plain: true
                    takesFocus: true
                    x: preferences.sideBarCollapsed ? (sideBar.width - width) / 2 : Theme.rtl ? Theme.s(8) : sideBar.width - width - Theme.s(8)
                    // Level with the middle of the logo (and of the two-line name), or
                    // in the row kept for it above the logo.
                    readonly property real logoTop: sideTop.y + logoRow.y + logoImage.y - sideScroll.contentY
                    y: preferences.sideBarCollapsed ? sideTop.y - sideScroll.contentY - Theme.s(6) : logoTop + logoImage.height / 2 - height / 2
                    iconName: preferences.sideBarCollapsed ? "stripesRight" : "stripesLeft"
                    tip: preferences.sideBarCollapsed ? qsTr("Expand") : qsTr("Collapse")
                    tipOnRight: true
                    onClicked: preferences.sideBarCollapsed = !preferences.sideBarCollapsed
                }

                // The pages list scrolls when the window is too short to show it all
                // above the way back to the video.
                Flickable {
                    id: sideScroll
                    anchors { left: parent.left; right: parent.right; top: parent.top; bottom: sideBottom.top }
                    contentHeight: sideTop.implicitHeight + Theme.s(22) + Theme.s(8)
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar { policy: sideScroll.contentHeight > sideScroll.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff }
                Column {
                    id: sideTop
                    x: Theme.s(12); y: pages.phone ? Theme.s(10) : Theme.s(22)
                    width: parent.width - Theme.s(24)
                    spacing: Theme.s(4)
                    // Folded: the room for the fold button's row, above the logo.
                    Item { width: 1; height: Theme.s(16); visible: preferences.sideBarCollapsed && !pages.narrowSide && !pages.phone }
                    // A phone has no room for the logo on the side: it would push
                    // the pages under the way back to the video (2026-12-07).
                    Row {
                        id: logoRow
                        anchors.left: parent.left
                        visible: !pages.phone
                        spacing: Theme.s(10)
                        leftPadding: Theme.s(2); rightPadding: leftPadding
                        bottomPadding: Theme.s(18)
                        Image {
                            id: logoImage
                            objectName: "sideLogo"
                            anchors.verticalCenter: parent.verticalCenter
                            source: "images/logo.png"
                            width: Theme.s(36); height: Theme.s(36)
                            sourceSize: Qt.size(Theme.s(72), Theme.s(72))
                            smooth: true
                            mipmap: true
                        }
                        PlainText {
                            anchors.verticalCenter: parent.verticalCenter
                            // Room on the right for the fold button.
                            width: sideBar.width - Theme.s(36) - Theme.s(10) - Theme.s(26) - Theme.s(18)
                            visible: !pages.compactSide
                            text: qsTr("Corporal Jackie")
                            color: Theme.text
                            font.pixelSize: Theme.s(16)
                            font.weight: Font.DemiBold
                            wrapMode: Text.WordWrap
                            lineHeight: 0.95
                        }
                    }
                    // Search every add-on, from any page.
                    SearchBox {
                        id: sideSearch
                        objectName: "sideSearch"
                        visible: !pages.compactSide
                        width: parent.width
                        placeholderText: qsTr("Search")
                    }
                    Item { width: 1; height: Theme.s(6); visible: sideSearch.visible }
                    NavButton {
                        objectName: "searchNav"
                        visible: pages.compactSide && !pages.phone
                        compact: true
                        text: qsTr("Search")
                        iconName: "search"
                        selected: pages.shownPage === "search"
                        onClicked: pages.openSearch()
                    }
                    Repeater {
                        model: pages.barPages
                        NavButton {
                            required property string modelData
                            objectName: modelData + "Nav"
                            compact: pages.compactSide
                            text: pages.label(modelData)
                            iconName: pages.icons[modelData]
                            selected: pages.shownPage === modelData
                            onClicked: pages.openTop(modelData)
                        }
                    }
                }
                }

                Column {
                    id: sideBottom
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: Theme.s(12); bottomMargin: pages.phone ? Theme.s(8) : Theme.s(16) }
                    spacing: Theme.s(4)
                    // What plays behind the pages, and the way back to it.
                    // Compact side bar: only the way back to the video.
                    IconButton {
                        objectName: "backToVideoCompact"
                        visible: pages.compactSide && !pages.phone && (session.hasMedia || session.loading)
                        anchors.horizontalCenter: parent.horizontalCenter
                        iconName: "play"
                        active: true
                        tip: qsTr("Back to video (B)")
                        takesFocus: true
                        onClicked: pages.closeRequested()
                    }
                    NowPlayingCard {
                        visible: !pages.compactSide && (session.hasMedia || session.loading)
                        width: parent.width
                        onBackRequested: pages.closeRequested()
                    }
                }
            }
        }
    }

    // --- TV: tabs at the top -------------------------------------------------------------
    //
    // Android TV (InputRouter.tvDevice): search, the six pages and the gear
    // in one row at the top, the clock in the corner, as the Gallery
    // mock-up (2026-12-13). LB and RB step through them.

    component TvTab: ItemDelegate {
        id: tab
        property bool selected: false
        property string iconName: ""   // search and the gear: an icon, no words
        property string tip: ""
        // Reachable with the arrows and the D-pad (Tomer's TV demo: Discover
        // could not be reached); a tab is a control like any other.
        focusPolicy: Qt.StrongFocus
        activeFocusOnTab: true
        // The mock-up's tab: a 40 high pill, words at 16 semi-bold; the
        // page shown gets a soft fill, the focused tab turns white and
        // grows a little (TV mock-up, 2026-12-13).
        height: Theme.s(40)
        leftPadding: Theme.s(20); rightPadding: Theme.s(20)
        topPadding: 0; bottomPadding: 0
        font.pixelSize: Theme.s(16)
        font.weight: Font.DemiBold
        scale: activeFocus ? 1.06 : 1
        Behavior on scale { enabled: Theme.animations; NumberAnimation { duration: 120 } }
        Accessible.name: iconName !== "" ? tip : text
        // The page shown stands out in the accent while the focus is
        // elsewhere (Tomer, 2026-12-15: its soft fill faded into the dark
        // palettes); the focused tab is white.
        readonly property color ink: tab.activeFocus ? Theme.canvas
                                   : tab.selected ? Theme.accentText : tab.hovered ? Theme.text : Theme.muted
        contentItem: Item {
            implicitWidth: tab.iconName !== "" ? Theme.s(17) : label.implicitWidth
            implicitHeight: Theme.s(20)
            Icon {
                anchors.centerIn: parent
                visible: tab.iconName !== ""
                name: tab.iconName
                size: Theme.s(17)
                color: tab.ink
            }
            PlainText {
                id: label
                anchors.centerIn: parent
                visible: tab.iconName === ""
                text: tab.text
                font: tab.font
                color: tab.ink
            }
        }
        background: Rectangle {
            radius: height / 2
            color: tab.activeFocus ? Theme.text : tab.selected ? Theme.accent
                 : tab.down ? Theme.fillPressed : tab.hovered ? Theme.card : "transparent"
        }
    }
    Item {
        id: tvBar
        objectName: "tvBar"
        // Left and Right stop at the row's ends (InputRouter).
        readonly property bool keepsRow: true
        z: 2   // over the pages' art at the top
        visible: pages.tv
        anchors { left: parent.left; right: parent.right; top: parent.top; topMargin: Theme.s(29) }
        height: visible ? Theme.s(40) : 0
        // Back (a page reached from another one, Tomer 2026-12-15: the
        // details page had no way back but the remote's key) and the way
        // back to the video, at the left: discs that turn white when
        // focused, as the tabs.
        component TvDisc: IconButton {
            id: tvDisc
            takesFocus: true
            width: Theme.s(40); height: Theme.s(40)
            iconSize: Theme.s(19)
            iconColor: activeFocus ? Theme.canvas : Theme.text
            scale: activeFocus ? 1.08 : 1
            Behavior on scale { enabled: Theme.animations; NumberAnimation { duration: 90 } }
            background: Rectangle {
                radius: width / 2
                color: tvDisc.activeFocus ? Theme.text : tvDisc.down ? Theme.fillPressed : tvDisc.hovered ? Theme.fillHover : Theme.fill
            }
        }
        Row {
            anchors { left: parent.left; leftMargin: Theme.s(47); verticalCenter: parent.verticalCenter }
            spacing: Theme.s(12)
            TvDisc {
                objectName: "tvBack"
                visible: pages.history.length > 0 && !pages.settingsOpen
                iconName: "back"
                tip: qsTr("Back")
                onClicked: pages.back()
            }
            TvDisc {
                objectName: "tvBackToVideo"
                visible: session.hasMedia || session.loading
                iconName: "play"
                tip: qsTr("Back to video")
                onClicked: pages.closeRequested()
            }
        }
        Row {
            id: tvTabs
            anchors.centerIn: parent
            // The pad comes up into the tabs at the page shown: its
            // `selected` tab (InputRouter).
            readonly property bool focusSelected: true
            // Room for the focused tab to grow without touching the next
            // (Tomer, 2026-12-15).
            spacing: Theme.s(12)
            TvTab {
                objectName: "tvSearch"
                iconName: "search"
                tip: qsTr("Search")
                selected: pages.shownPage === "search"
                onClicked: pages.openSearch()
            }
            Repeater {
                model: pages.barPages
                TvTab {
                    required property string modelData
                    objectName: "tv" + pages.titles[modelData]
                    text: pages.label(modelData)
                    selected: pages.shownPage === modelData
                    onClicked: pages.openTop(modelData)
                }
            }
            TvTab {
                objectName: "tvSettings"
                iconName: "gear"
                tip: qsTr("Settings")
                selected: pages.settingsOpen
                onClicked: pages.settingsRequested()
            }
        }
        PlainText {
            id: tvClock
            objectName: "tvClock"
            anchors { right: parent.right; rightMargin: Theme.s(67); verticalCenter: parent.verticalCenter; verticalCenterOffset: Theme.s(10) }
            color: Theme.muted
            font.pixelSize: Theme.s(16)
            text: Qt.formatTime(clockTick.now, Qt.locale().timeFormat(Locale.ShortFormat))
        }
        Timer {
            id: clockTick
            property date now: new Date()
            running: pages.tv && pages.visible
            interval: 10000
            repeat: true
            triggeredOnStart: true
            onTriggered: now = new Date()
        }
    }

    // --- The page ------------------------------------------------------------------

    // The gear: Settings, at the top right of every page (desktop and
    // phone). Was a "Settings" entry at the foot of the side bar. 36 px at
    // the 1280 x 720 size (the mock-up's 46 was too big, Tomer 2026-12-13).
    // A button at the top of a page: bigger on a phone, where it buzzes and
    // shrinks a little on touch (Tomer, 2026-12-14).
    component HeaderButton: IconButton {
        touch: pages.phone
        takesFocus: true
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        width: pages.phone ? Theme.s(46) : implicitWidth
        height: width
        iconSize: pages.phone ? Theme.s(28) : Theme.s(20)
    }
    component GearButton: HeaderButton {
        objectName: "settingsButton"
        iconName: "gear"
        tip: qsTr("Settings (P)")
        active: pages.settingsOpen
        width: pages.phone ? Theme.s(46) : Theme.s(36)
        background: Rectangle {
            radius: Theme.s(8)
            color: pages.phone ? (parent.down ? Theme.pressed : "transparent")
                 : parent.down ? Theme.pressed : parent.hovered || parent.active ? Theme.hover : Theme.panel
            border.width: parent.visualFocus ? Theme.s(2) : pages.phone ? 0 : 1
            border.color: parent.visualFocus ? Theme.accent : Theme.line
        }
        onClicked: pages.settingsRequested()
    }

    Item {
        id: content
        readonly property real sideMargin: pages.phone ? Theme.s(21) : pages.tv ? Theme.s(73)
                                         : pages.compactSide ? Theme.s(20) : Theme.s(32)
        anchors { left: pages.sideShown ? sideBar.right : parent.left; right: parent.right
                  top: pages.tv ? tvBar.bottom : parent.top
                  bottom: pages.tabBarShown ? tabBar.top : parent.bottom
                  bottomMargin: pages.tabBarShown ? Theme.s(6) : 0
                  leftMargin: sideMargin; rightMargin: sideMargin
                  topMargin: pages.phone ? Theme.s(10) : pages.tv ? Theme.s(31) : Theme.s(22) }

        // The header: Back on a page reached from another one and the page's
        // name on the left, the gear on the right. The search field shows
        // here on the search page (desktop, phone, TV); a phone has search
        // and link buttons here for the pages its tab bar does not have.
        Item {
            id: header
            objectName: "pageHeader"
            anchors { left: parent.left; right: parent.right; top: parent.top }
            readonly property bool searchShown: pages.shownPage === "search"
            readonly property string titleText: {
                if (pages.shownPage === "streams") return browser.streamsTitle
                if (pages.tv) return ""   // TV Settings names itself, in the middle
                if (pages.shownPage === "home" && !pages.phone) return ""
                return pages.titles[pages.shownPage] !== undefined ? pages.titles[pages.shownPage] : ""
            }
            // A TV's Back is in its top bar (tvBack), and it has no page
            // names: the header shows only Search's field.
            visible: !pages.tv || titleText !== "" || searchShown
            // On a phone-narrow page the search field gets a line of its
            // own under the title (Android, 2026-12-07: beside the field the
            // title was cut to "Settin…").
            readonly property bool stacked: searchShown && content.width < Theme.s(600)
            // A phone: the big title of the mock-ups (2026-12-13).
            readonly property real lineHeight: pages.phone ? Theme.s(56) : Theme.s(44)
            height: !visible ? 0 : stacked ? lineHeight * 2 + Theme.s(8) : lineHeight
            Row {
                anchors { left: parent.left; top: parent.top }
                height: header.lineHeight
                readonly property Item next: header.searchShown && !header.stacked ? globalSearch : headerTools
                width: Math.max(0, (Theme.rtl ? header.width - next.x - next.width : next.x) - Theme.s(16))
                spacing: Theme.s(6)
                IconButton {
                    id: backButton
                    objectName: "backButton"
                    touch: pages.phone
                    visible: pages.history.length > 0 && !pages.settingsOpen && !pages.tv
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "back"
                    tip: qsTr("Back (Esc)")
                    takesFocus: true
                    onClicked: pages.back()
                }
                PageTitle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - (backButton.visible ? backButton.width + Theme.s(6) : 0)
                    text: header.titleText
                    font.pixelSize: pages.phone ? Theme.s(40) : Theme.pageTitleSize
                }
            }
            SearchBox {
                id: globalSearch
                objectName: "globalSearch"
                visible: header.searchShown
                // A TV: on the left, wide, the type pills on the right
                // (TV mock-up 03).
                width: header.stacked ? header.width : pages.tv ? Theme.s(467) : Math.min(Theme.s(290), content.width * 0.4)
                x: Theme.rtl ? (header.stacked ? 0 : pages.tv ? header.width - width : headerTools.x + headerTools.width + Theme.s(4))
                             : header.stacked || pages.tv ? 0 : headerTools.x - Theme.s(4) - width
                y: header.stacked ? header.lineHeight + Theme.s(8) + (header.lineHeight - height) / 2 : (header.lineHeight - height) / 2
                placeholderText: qsTr("Search titles")
                text: browser.searchAllText
            }
            Row {
                objectName: "tvSearchTypes"
                visible: pages.tv && header.searchShown
                anchors { right: headerTools.left; rightMargin: headerTools.width > 0 ? Theme.s(12) : 0; verticalCenter: headerTools.verticalCenter }
                spacing: Theme.s(12)
                Repeater {
                    model: ["", "movie", "series"]
                    Chip {
                        required property string modelData
                        text: pages.typeWord(modelData)
                        selected: pages.searchType === modelData
                        onClicked: { pages.searchType = modelData; browser.searchAll(browser.searchAllText, modelData) }
                    }
                }
            }
            Row {
                id: headerTools
                anchors { right: parent.right; top: parent.top }
                height: header.lineHeight
                spacing: pages.phone ? 0 : Theme.s(4)
                // A phone: the way back to the video is up here, upright or
                // sideways, not in the side bar.
                HeaderButton {
                    objectName: "tabBackToVideo"
                    visible: pages.phone && (session.hasMedia || session.loading)
                    iconName: "play"
                    active: true
                    tip: qsTr("Back to video")
                    onClicked: pages.closeRequested()
                }
                HeaderButton {
                    objectName: "headerSearch"
                    // Upright, where the phone mock-ups have it: Home,
                    // Discover, Library. Sideways, on every page.
                    visible: pages.phone && !header.searchShown
                             && (!pages.tabBarShown || ["home", "discover", "library"].indexOf(pages.shownPage) >= 0)
                    iconName: "search"
                    tip: qsTr("Search")
                    onClicked: pages.openSearch()
                }
                HeaderButton {
                    objectName: "headerLink"
                    visible: header.searchShown || (pages.phone && pages.shownPage === "home")
                    iconName: "link"
                    tip: qsTr("Open a link or magnet (U)")
                    onClicked: pages.openLinkRequested()
                }
                HeaderButton {
                    objectName: "headerFile"
                    visible: header.searchShown && !pages.phone && !pages.tv
                    iconName: "file"
                    tip: qsTr("Open a video file (O)")
                    onClicked: pages.openFileRequested()
                }
                GearButton { visible: !pages.tv }
            }
        }
        // Where a page goes.
        Item {
            id: pageArea
            anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom
                      topMargin: !header.visible ? 0 : pages.tv ? Theme.s(8) : Theme.s(18) }
        }

        HomePage { id: homePage; nav: pages; anchors.fill: pageArea; visible: pages.shownPage === "home" }
        PageLoader { id: searchPage; route: "search"; file: "SearchPage.qml" }
        PageLoader { id: discoverPage; route: "discover"; file: "DiscoverPage.qml" }
        PageLoader { id: detailPage; route: "detail"; z: -1; file: "DetailPage.qml" }   // its art runs under the header
        PageLoader { id: streamsPage; route: "streams"; file: "StreamsPage.qml" }
        PageLoader { id: libraryPage; route: "library"; file: "LibraryPage.qml" }
        PageLoader { id: addonsPage; route: "addons"; file: "AddonsPage.qml" }
        PageLoader { id: foldersPage; route: "folders"; file: "FoldersPage.qml" }
        PageLoader { id: downloadsPage; route: "downloads"; file: "DownloadsPage.qml" }
        PageLoader { id: calendarPage; route: "calendar"; file: "CalendarPage.qml" }
        PageLoader { id: morePage; route: "more"; file: "MorePage.qml" }
        PageLoader { id: liveTvPage; route: "liveTv"; file: "LiveTvPage.qml" }
        PageLoader {
            id: settingsPage
            route: "settings"
            file: "SettingsPanel.qml"
            start: ({ objectName: "settingsPanel" })
        }
    }

    // --- A phone held upright: the tab bar ------------------------------------------

    component TabEntry: AbstractButton {
        id: tab
        property string iconName
        property bool selected: false
        width: (tabBar.width - Theme.s(12)) / 5
        height: tabBar.height
        // A light buzz on a real tap (Android): not on finger-down, so a
        // scroll that starts on it stays quiet (Tomer, 2026-12-14).
        onClicked: Theme.buzz("press")
        focusPolicy: Qt.TabFocus
        Accessible.name: text
        contentItem: Column {
            spacing: Theme.s(2)
            topPadding: (tab.height - Theme.s(28) - Theme.s(2) - Theme.s(15)) / 2
            Icon {
                anchors.horizontalCenter: parent.horizontalCenter
                name: tab.iconName
                size: Theme.s(28)
                color: tab.selected ? Theme.accent : Theme.muted
            }
            PlainText {
                width: tab.availableWidth
                horizontalAlignment: Text.AlignHCenter
                text: tab.text
                color: tab.selected ? Theme.accent : Theme.muted
                font.pixelSize: Theme.s(12)
                font.weight: tab.selected ? Font.DemiBold : Font.Normal
                elide: Text.ElideRight
            }
        }
        background: Rectangle {
            radius: height / 2
            color: tab.down ? Theme.pressed : "transparent"
            border.width: tab.visualFocus ? Theme.s(2) : 0
            border.color: Theme.accent
        }
    }
    // A floating pill a little above the foot (Gallery look, 2026-12-13).
    Rectangle {
        id: tabBar
        objectName: "tabBar"
        visible: pages.tabBarShown
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom
                  leftMargin: Theme.s(19); rightMargin: Theme.s(19); bottomMargin: Theme.s(21) }
        height: visible ? Theme.s(80) : 0
        radius: height / 2
        color: Theme.mix(Theme.text, Theme.canvas, 0.09)
        border.color: Theme.divider
        clip: true
        Row {
            anchors { fill: parent; leftMargin: Theme.s(6); rightMargin: Theme.s(6) }
            Repeater {
                model: pages.phone ? pages.tabPages : []
                TabEntry {
                    required property string modelData
                    text: pages.label(modelData)
                    iconName: pages.icons[modelData]
                    // More holds Add-ons and Local.
                    selected: pages.shownPage === modelData
                              || (modelData === "more" && (pages.shownPage === "addons" || pages.shownPage === "folders"))
                    onClicked: pages.openTop(modelData)
                }
            }
        }
    }
}
