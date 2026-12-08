import QtQuick
import QtQuick.Controls.Basic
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
    // Settings shows over whichever page is open, and closes back to it.
    property bool settingsOpen: false
    readonly property string shownPage: settingsOpen ? "settings" : page
    readonly property var titles: ({
        home: "Home", discover: "Discover", search: "Search", library: "Library",
        addons: "Add-ons", folders: "Local", downloads: "Downloads", settings: "Settings", more: "More", detail: ""
    })
    property var history: []
    property string searchType: ""     // the type picked on the search page; "" = all
    property string discoverType: ""   // the type picked on Discover
    property string streamSort: "best" // how ways to play are ordered: best, seeders, largest, smallest
    property var hiddenProviders: []   // add-ons whose ways to play are left out
    property string pendingSettingsGroup: ""
    signal closeRequested()        // back to the video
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
    function focusSearch() { globalSearch.forceActiveFocus(); globalSearch.selectAll() }
    function back() {
        if (history.length > 0) {
            page = history[history.length - 1]
            history = history.slice(0, -1)
        } else if (page !== "home") {
            page = "home"
        } else if (session.hasMedia) {
            closeRequested()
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
    function typeWord(type) {
        return type === "movie" ? "Movies" : type === "series" ? "Series" : type === "tv" ? "TV"
             : type === "channel" ? "Channels" : type === "" ? "All" : type.charAt(0).toUpperCase() + type.slice(1)
    }

    Connections {
        target: browser
        function onNotice(text, isError) { pages.message(text, isError) }
        function onPlayStarted(title) { pages.closeRequested() }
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
    Keys.onEscapePressed: settingsOpen ? settingsRequested() : pages.back()
    Keys.onBackPressed: settingsOpen ? settingsRequested() : pages.back()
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
    onPageChanged: Qt.callLater(focusPage)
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
        more: morePage
    })

    // Incubate on first visit and retain scroll position on return.
    // A movie's page is built ahead, in the background, a moment after the
    // app starts: built on the first open, it showed empty for about half a
    // second before its title and Find Streams button.
    Timer {
        interval: 500
        running: true
        onTriggered: { detailPage.active = true; streamsPage.active = true }
    }
    component PageLoader: Loader {
        required property string route
        anchors.fill: pageArea
        visible: pages.shownPage === route
        asynchronous: true
        active: false
        onVisibleChanged: if (visible) active = true
        Component.onCompleted: if (visible) active = true
        onLoaded: if (visible) {
            if (route === "settings") pages.showSettingsGroup()
            Qt.callLater(pages.focusPage)
        }
    }

    // --- Side bar ----------------------------------------------------------------

    // In a narrow window (under 1100 x scale: a maximized 10 inch laptop, or a
    // window dragged small) the side bar keeps only its icons, each with its
    // name as a tooltip, and the page gets the room. Before: 132 px wide with
    // names under 760 px, else 184.
    // The side bar's own button folds it to the icons in any window, and
    // the choice is kept (Preferences.sideBarCollapsed).
    readonly property bool narrowSide: pages.width < Theme.s(1100)
    readonly property bool compactSide: narrowSide || preferences.sideBarCollapsed || phone

    Rectangle {
        id: sideBar
        objectName: "sideBar"
        anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
        visible: !pages.tabBarShown
        width: pages.tabBarShown ? 0 : pages.compactSide ? Theme.s(64) : Theme.sideBarWidth
        color: Theme.panel
        Rectangle { anchors { right: parent.right; top: parent.top; bottom: parent.bottom } width: 1; color: Theme.divider }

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
            x: preferences.sideBarCollapsed ? (sideBar.width - width) / 2 : sideBar.width - width - Theme.s(8)
            // Level with the middle of the logo (and of the two-line name), or
            // in the row kept for it above the logo.
            readonly property real logoTop: sideTop.y + logoRow.y + logoImage.y - sideScroll.contentY
            y: preferences.sideBarCollapsed ? sideTop.y - sideScroll.contentY - Theme.s(6) : logoTop + logoImage.height / 2 - height / 2
            iconName: preferences.sideBarCollapsed ? "stripesRight" : "stripesLeft"
            tip: preferences.sideBarCollapsed ? "Expand" : "Collapse"
            tipOnRight: true
            onClicked: preferences.sideBarCollapsed = !preferences.sideBarCollapsed
        }

        // The pages list scrolls when the window is too short to show it all
        // above Settings and the version.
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
                visible: !pages.phone
                spacing: Theme.s(10)
                leftPadding: Theme.s(2)
                bottomPadding: pages.phone ? Theme.s(8) : Theme.s(26)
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
                Text {
                    textFormat: Text.PlainText
                    anchors.verticalCenter: parent.verticalCenter
                    // Room on the right for the fold button.
                    width: sideBar.width - Theme.s(36) - Theme.s(10) - Theme.s(26) - Theme.s(18)
                    visible: !pages.compactSide
                    text: "Corporal Jackie"
                    color: Theme.text
                    font.pixelSize: Theme.s(16)
                    font.weight: Font.DemiBold
                    wrapMode: Text.WordWrap
                    lineHeight: 0.95
                }
            }
            NavButton { objectName: "homeNav"; compact: pages.compactSide; text: "Home"; iconName: "home"; selected: pages.shownPage === "home"; onClicked: pages.goTop("home") }
            NavButton {
                compact: pages.compactSide
                text: "Discover"
                iconName: "discover"
                selected: pages.shownPage === "discover"
                onClicked: pages.openDiscover()
            }
            NavButton { compact: pages.compactSide; text: "Library"; iconName: "library"; selected: pages.shownPage === "library"; onClicked: pages.goTop("library") }
            NavButton { compact: pages.compactSide; text: "Add-ons"; iconName: "addons"; selected: pages.shownPage === "addons"; onClicked: pages.goTop("addons") }
            NavButton { compact: pages.compactSide; text: "Local"; iconName: "local"; selected: pages.shownPage === "folders"; onClicked: pages.goTop("folders") }
            NavButton {
                compact: pages.compactSide
                objectName: "downloadsNav"
                text: downloads.activeCount > 0 ? "Downloads (" + downloads.activeCount + ")" : "Downloads"
                iconName: "downloads"
                selected: pages.shownPage === "downloads"
                onClicked: pages.goTop("downloads")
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
                tip: "Back to video (B)"
                takesFocus: true
                onClicked: pages.closeRequested()
            }
            Rectangle {
                objectName: "nowPlaying"
                visible: !pages.compactSide && (session.hasMedia || session.loading)
                width: parent.width
                height: nowColumn.implicitHeight + Theme.s(20)
                radius: Theme.s(8)
                color: Theme.raised
                border.color: Theme.line
                Column {
                    id: nowColumn
                    anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.s(10) }
                    spacing: Theme.s(8)
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width
                        text: session.loading && !session.hasMedia ? "Opening…" : session.paused ? "Paused" : "Playing"
                        color: Theme.muted
                        font.pixelSize: Theme.s(12)
                    }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width
                        text: session.title
                        visible: text !== ""
                        color: Theme.text
                        font.pixelSize: Theme.s(14)
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        maximumLineCount: 2
                        wrapMode: Text.Wrap
                    }
                    // How far in, and how much is left.
                    Column {
                        width: parent.width
                        spacing: Theme.s(4)
                        visible: session.duration > 0
                        Rectangle {
                            objectName: "nowPlayingProgress"
                            width: parent.width
                            height: Theme.s(4)
                            radius: Theme.s(2)
                            color: Theme.line
                            Rectangle {
                                width: parent.width * Math.min(1, session.position / Math.max(1, session.duration))
                                height: parent.height
                                radius: Theme.s(2)
                                color: Theme.accent
                            }
                        }
                        Text {
                            textFormat: Text.PlainText
                            width: parent.width
                            text: Format.time(session.position) + " / " + Format.time(session.duration)
                            color: Theme.muted
                            font.pixelSize: Theme.s(11)
                            elide: Text.ElideRight
                        }
                    }
                    AppButton {
                        objectName: "backToVideo"
                        width: parent.width
                        font.pixelSize: Theme.smallSize + 1
                        primary: true
                        iconName: "play"
                        text: "Back to video"
                        onClicked: pages.closeRequested()
                    }
                }
            }
            NavButton {
                compact: pages.compactSide
                text: "Settings"
                iconName: "settings"
                selected: pages.settingsOpen
                onClicked: pages.settingsRequested()
            }
            Text {
                textFormat: Text.PlainText
                visible: !pages.compactSide
                leftPadding: Theme.s(14)
                text: "Version " + appVersion
                color: Theme.faint
                font.pixelSize: Theme.s(11)
            }
        }
    }

    // --- The page ------------------------------------------------------------------

    Item {
        id: content
        anchors { left: pages.tabBarShown ? parent.left : sideBar.right; right: parent.right; top: parent.top
                  bottom: pages.tabBarShown ? tabBar.top : parent.bottom
                  leftMargin: pages.phone ? Theme.s(14) : pages.compactSide ? Theme.s(20) : Theme.s(32)
                  rightMargin: pages.phone ? Theme.s(14) : pages.compactSide ? Theme.s(20) : Theme.s(32)
                  topMargin: pages.phone ? Theme.s(10) : Theme.s(22) }

        // The title, Back on a page reached from another one, and search,
        // which is the same on every page: it asks every add-on.
        Item {
            id: header
            objectName: "pageHeader"
            anchors { left: parent.left; right: parent.right; top: parent.top }
            // On a phone-narrow page the search field gets a line of its
            // own under the title (Android, 2026-12-07: beside the field the
            // title was cut to "Settin…").
            readonly property bool stacked: content.width < Theme.s(600)
            readonly property real lineHeight: Theme.s(44)
            height: stacked ? lineHeight * 2 + Theme.s(8) : lineHeight
            Row {
                anchors { left: parent.left; top: parent.top }
                height: header.lineHeight
                width: Math.max(0, (header.stacked ? headerTools.x : globalSearch.x) - Theme.s(16))
                spacing: Theme.s(6)
                IconButton {
                    id: backButton
                    objectName: "backButton"
                    visible: pages.history.length > 0 && !pages.settingsOpen
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "back"
                    tip: "Back (Esc)"
                    takesFocus: true
                    onClicked: pages.back()
                }
                PageTitle {
                    anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - (backButton.visible ? backButton.width + Theme.s(6) : 0)
                    text: pages.titles[pages.shownPage] !== undefined ? pages.titles[pages.shownPage]
                        : pages.shownPage === "streams" ? browser.streamsTitle : ""
                }
            }
            AppField {
                id: globalSearch
                objectName: "globalSearch"
                search: true
                width: header.stacked ? header.width : Math.min(Theme.s(290), content.width * 0.4)
                x: header.stacked ? 0 : headerTools.x - Theme.s(4) - width
                y: header.stacked ? header.lineHeight + Theme.s(8) + (header.lineHeight - height) / 2 : (header.lineHeight - height) / 2
                placeholderText: "Search titles"
                Accessible.name: "Search all your add-ons"
                onAccepted: pages.searchAll(text)
                Keys.onEscapePressed: event => {
                    if (text !== "") { text = ""; event.accepted = true } else event.accepted = false
                }
            }
            Row {
                id: headerTools
                anchors { right: parent.right; top: parent.top }
                height: header.lineHeight
                spacing: Theme.s(4)
                // A phone: the way back to the video is up here, upright or
                // sideways, not in the side bar.
                IconButton {
                    objectName: "tabBackToVideo"
                    visible: (pages.tabBarShown || pages.phone) && (session.hasMedia || session.loading)
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "play"
                    active: true
                    tip: "Back to video"
                    takesFocus: true
                    onClicked: pages.closeRequested()
                }
                IconButton {
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "link"
                    tip: "Open a link or magnet (U)"
                    takesFocus: true
                    onClicked: pages.openLinkRequested()
                }
                IconButton {
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "file"
                    tip: "Open a video file (O)"
                    takesFocus: true
                    onClicked: pages.openFileRequested()
                }
            }
        }
        // Where a page goes.
        Item {
            id: pageArea
            anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; topMargin: Theme.s(18) }
        }

        HomePage { id: homePage; nav: pages; anchors.fill: pageArea; visible: pages.shownPage === "home" }
        PageLoader { id: searchPage; route: "search"; sourceComponent: SearchPage { nav: pages } }
        PageLoader { id: discoverPage; route: "discover"; sourceComponent: DiscoverPage { nav: pages } }
        PageLoader { id: detailPage; route: "detail"; sourceComponent: DetailPage { nav: pages } }
        PageLoader { id: streamsPage; route: "streams"; sourceComponent: StreamsPage { nav: pages } }
        PageLoader { id: libraryPage; route: "library"; sourceComponent: LibraryPage { nav: pages } }
        PageLoader { id: addonsPage; route: "addons"; sourceComponent: AddonsPage { nav: pages } }
        PageLoader { id: foldersPage; route: "folders"; sourceComponent: FoldersPage { nav: pages } }
        PageLoader { id: downloadsPage; route: "downloads"; sourceComponent: DownloadsPage { nav: pages } }
        PageLoader { id: morePage; route: "more"; sourceComponent: MorePage { nav: pages } }
        PageLoader {
            id: settingsPage
            route: "settings"
            sourceComponent: SettingsPanel {
                objectName: "settingsPanel"
                onCloseRequested: pages.settingsRequested()
            }
        }
    }

    // --- A phone held upright: the tab bar ------------------------------------------

    component TabEntry: ToolButton {
        id: tab
        property string iconName
        property bool selected: false
        width: tabBar.width / 5
        height: tabBar.height
        padding: 0   // the style's side padding pushed the names off centre
        // Android: a light buzz on touch (the phone's own touch-vibration
        // setting decides; Tomer, 2026-12-08).
        onPressed: if (Qt.platform.os === "android" && typeof deviceScreen !== "undefined") deviceScreen.haptic("press")
        focusPolicy: Qt.TabFocus
        Accessible.name: text
        contentItem: Column {
            spacing: Theme.s(3)
            topPadding: Theme.s(8)
            Icon {
                anchors.horizontalCenter: parent.horizontalCenter
                name: tab.iconName
                size: Theme.s(22)
                color: tab.selected ? Theme.accent : Theme.muted
            }
            Text {
                textFormat: Text.PlainText
                width: tab.availableWidth
                horizontalAlignment: Text.AlignHCenter
                text: tab.text
                color: tab.selected ? Theme.accent : Theme.muted
                font.pixelSize: Theme.s(12)
                font.weight: tab.selected ? Font.DemiBold : Font.Normal
                elide: Text.ElideRight
            }
        }
        background: Rectangle { color: tab.down ? Theme.pressed : "transparent" }
    }
    Rectangle {
        id: tabBar
        objectName: "tabBar"
        visible: pages.tabBarShown
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: visible ? Theme.s(64) : 0
        color: Theme.panel
        Rectangle { anchors { left: parent.left; right: parent.right; top: parent.top } height: 1; color: Theme.divider }
        Row {
            anchors.fill: parent
            TabEntry { objectName: "tabHome"; text: "Home"; iconName: "home"; selected: pages.shownPage === "home"; onClicked: pages.goTop("home") }
            TabEntry { objectName: "tabDiscover"; text: "Discover"; iconName: "discover"; selected: pages.shownPage === "discover"; onClicked: pages.openDiscover() }
            TabEntry { objectName: "tabLibrary"; text: "Library"; iconName: "library"; selected: pages.shownPage === "library"; onClicked: pages.goTop("library") }
            TabEntry {
                objectName: "tabDownloads"
                text: downloads.activeCount > 0 ? "Downloads (" + downloads.activeCount + ")" : "Downloads"
                iconName: "downloads"
                selected: pages.shownPage === "downloads"
                onClicked: pages.goTop("downloads")
            }
            TabEntry {
                objectName: "tabMore"
                text: "More"
                iconName: "more"
                selected: ["more", "addons", "folders", "settings"].indexOf(pages.shownPage) >= 0
                onClicked: pages.goTop("more")
            }
        }
    }
}
