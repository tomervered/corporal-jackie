import QtQuick

// An item's details and, for a series, its episodes. For a movie, the ways
// to play it are listed here once the person presses Find streams: opening
// a movie asks the add-ons nothing, unless "Automatically search for streams" is
// on in Settings. The button shows at once, while the details still load:
// a movie's streams need only its id, which the poster already had.
Item {
    id: detailPage
    objectName: "detailPage"
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    readonly property bool isMovie: !browser.detail.isSeries && browser.detail.type !== "series"
    function takeFocus() {
        if (browser.detail.isSeries) episodes.forceActiveFocus()
        else if (isMovie && streamsAsked) movieStreams.takeFocus()
        else if (isMovie) playBestButton.forceActiveFocus()
        else libraryButton.forceActiveFocus()
    }

    // The movie the person asked streams for. The key keeps the list on a
    // return to the page (after playing), and hides another movie's list.
    property string streamsAskedFor: ""
    readonly property bool streamsAsked: !!browser.detail.key
                                         && streamsAskedFor === browser.detail.key
                                         && browser.streamsTitle !== ""
    // The browser forgets the list when the item is opened again (back from
    // the player, or from a download): ask again for the movie that was
    // asked for, rather than show an empty list.
    function askAgain() {
        if (isMovie && !!browser.detail.key
                && streamsAskedFor === browser.detail.key && browser.streamsTitle === "")
            askForStreams()
        else if (isMovie && !!browser.detail.key && streamsAskedFor !== browser.detail.key
                 && preferences.findStreamsAutomatically && visible)
            askForStreams()
    }
    // Play (Tomer, 2026-12-14): asks the add-ons, as Find Streams does, and
    // once they have all answered plays the first stream in the list's
    // order (the sort and add-on filter picked under the list).
    property string playBestFor: ""
    function playBest() {
        if (!browser.detail.key || !isMovie) return
        playBestFor = browser.detail.key
        if (!streamsAsked) askForStreams()
        Qt.callLater(playBestIfReady)
    }
    function playBestIfReady() {
        if (playBestFor === "" || playBestFor !== browser.detail.key || !streamsAsked || browser.streamsLoading) return
        playBestFor = ""
        const list = movieStreams.shown
        if (list.length > 0) browser.play(list[0].index)
        else nav.message(qsTr("None of your add-ons listed a way to play this."), true)
    }
    Connections {
        target: browser
        function onStreamsChanged() { detailPage.askAgain(); detailPage.playBestIfReady() }
        function onDetailChanged() { detailPage.askAgain() }
    }
    function askForStreams() {
        if (!browser.detail.key || !isMovie)
            return
        streamsAskedFor = browser.detail.key
        browser.openVideo(-1)
        movieStreams.takeFocus()
    }
    onVisibleChanged: if (visible) askAgain()
    // Leaving for another page ends the ask. Without this, opening the same
    // movie later would search again, even with the setting off. The player
    // hides the pages without changing the page, so a return keeps the list.
    Connections {
        target: detailPage.nav
        function onPageChanged() { if (detailPage.nav.page !== "detail") { detailPage.streamsAskedFor = ""; detailPage.playBestFor = "" } }
    }


    // Where a movie's streams go (Tomer, 2026-12-21; before, a small list of
    // their own under the details, "stuck"). With room, in a panel at the
    // side, the full height of the page, the details at its left: a TV, a
    // PC, a phone held sideways. On a narrow page, a phone held upright, all
    // of it is one long page. A series keeps its episodes under the details.
    readonly property bool sideBySide: isMovie && width >= Theme.s(700)
    readonly property bool longPage: isMovie && !sideBySide
    readonly property real wordsWidth: sideBySide ? Math.round(width * 0.4) : width
    readonly property string shownKey: browser.detail.key || ""
    onShownKeyChanged: movieStreams.scrollTo(0)   // another movie starts at its top
    readonly property real scrolled: longPage ? movieStreams.scroll : 0

    // The item's backdrop, with no edges: it runs up behind the page header
    // and out to the window's side, and fades into the page at the left and
    // at the foot (Gallery look, 2026-12-13; before, Tomer's 2026-12-01 pick
    // of an edgeless backdrop at 35 %).
    // The wide-art layout is chosen up front, not when the art arrives: the
    // page opened with the poster on top and then jumped to the art (Tomer,
    // 2026-12-14: "looks cheap"). While the details load, the art's room is
    // kept; the art fades in once it is here. A phone with no wide art uses
    // the poster as the art (after loading, never swapped).
    readonly property string artSource: browser.detail.background ? browser.detail.background
        : narrow && !browser.detailLoading && browser.detail.poster ? browser.detail.poster : ""
    readonly property bool hasBackdrop: (browser.detailLoading || artSource !== "") && backdrop.status !== Image.Error
    Item {
        id: backdropBox
        objectName: "detailBackdrop"
        x: -nav.bleedSide
        y: -nav.bleedTop - detailPage.scrolled
        width: parent.width + nav.bleedSide * 2
        height: nav.bleedTop + Math.max(detailHeader.height + Theme.s(40), Math.min(detailPage.height * 0.62, width * 9 / 16))
        clip: true
        Image {
            id: backdrop
            anchors { top: parent.top; bottom: parent.bottom; right: parent.right }
            width: parent.width
            source: detailPage.artSource
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            opacity: status === Image.Ready ? 0.75 : 0
            Behavior on opacity { enabled: Theme.animations; NumberAnimation { duration: 220 } }
            sourceSize.width: 1280
        }
        Rectangle {
            anchors.fill: parent
            visible: detailPage.hasBackdrop && !detailPage.narrow
            rotation: Theme.rtl ? 180 : 0   // darkest under the words
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Theme.background }
                GradientStop { position: 0.22; color: Qt.rgba(Theme.canvas.r, Theme.canvas.g, Theme.canvas.b, 0.85) }
                GradientStop { position: 0.55; color: Qt.rgba(Theme.canvas.r, Theme.canvas.g, Theme.canvas.b, 0.3) }
                GradientStop { position: 1.0; color: Qt.rgba(Theme.canvas.r, Theme.canvas.g, Theme.canvas.b, 0.1) }
            }
        }
        Rectangle {
            anchors.fill: parent
            visible: detailPage.hasBackdrop
            gradient: Gradient {
                GradientStop { position: 0.0; color: Qt.rgba(Theme.canvas.r, Theme.canvas.g, Theme.canvas.b, 0.4) }
                GradientStop { position: 0.25; color: "transparent" }
                // A phone's words sit on the art's lower half: darker there.
                GradientStop { position: detailPage.narrow ? 0.4 : 0.7; color: Qt.rgba(Theme.canvas.r, Theme.canvas.g, Theme.canvas.b, detailPage.narrow ? 0.6 : 0.35) }
                GradientStop { position: 1.0; color: Theme.background }
            }
        }
    }

    // A phone held upright: the wide art on top, then the name, the words
    // and the buttons in one row under it (phone mock-up 05, 2026-12-13);
    // with no wide art, the poster centred over the name.
    readonly property bool narrow: nav.phone === true && nav.tabBarShown === true
    // A phone and a TV show Watched as a round icon button beside Find
    // Streams, as the mock-ups; Library keeps its words (Tomer, 2026-12-15).
    readonly property bool roundButtons: narrow || nav.tv === true
    readonly property bool posterOnTop: narrow && !hasBackdrop
    // Beside the streams the details scroll by themselves when they are
    // taller than the page (a phone sideways, a long description).
    Flickable {
        id: wordsArea
        anchors.left: parent.left
        objectName: "detailWords"
        width: detailPage.wordsWidth
        height: parent.height
        visible: detailPage.sideBySide
        contentHeight: detailHeader.height + Theme.s(16)
        interactive: contentHeight > height
        clip: interactive
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}
    }
    Grid {
        id: detailHeader
        objectName: "detailHeader"
        parent: detailPage.sideBySide ? wordsArea.contentItem
              : detailPage.longPage && movieStreams.headSlot ? movieStreams.headSlot : detailPage
        readonly property real start: parent === movieStreams.headSlot ? Theme.rowLiftRoom : 0
        x: Theme.rtl ? parent.width - width - start : start
        width: detailPage.wordsWidth
        topPadding: detailPage.narrow && detailPage.hasBackdrop ? Math.round(width * 0.38) : 0
        columns: detailPage.narrow ? 1 : 2
        columnSpacing: Theme.s(24)
        rowSpacing: Theme.s(14)
        horizontalItemAlignment: Grid.AlignHCenter
        RoundedArtwork {
            id: detailPoster
            width: detailPage.narrow ? Math.round(detailHeader.width * 0.36) : Theme.s(detailPage.sideBySide ? 120 : 170)
            height: Math.round(width * 1.5)
            // With wide art behind the page, the words have the room
            // (Gallery mock-up); a phone keeps its poster on top.
            visible: status === Image.Ready && !detailPage.hasBackdrop
            source: browser.detail.poster || ""
        }
        Column {
            width: detailPage.narrow || !detailPoster.visible ? parent.width : parent.width - detailPoster.width - Theme.s(24)
            spacing: nav.tv ? Theme.s(10) : Theme.s(8)
            PageTitle {
                width: parent.width
                text: browser.detail.name || ""
                wrapMode: Text.Wrap
                maximumLineCount: 2
                horizontalAlignment: detailPage.posterOnTop ? Text.AlignHCenter : Text.AlignLeft
                font.pixelSize: detailPage.narrow ? Theme.s(50) : nav.tv ? Theme.s(52) : Theme.s(46)
                font.weight: nav.tv ? Font.ExtraBold : Font.Bold
                font.letterSpacing: detailPage.narrow ? -0.6 : -1.1
                lineHeight: 0.95
            }
            Muted {
                width: parent.width
                visible: text !== ""
                horizontalAlignment: detailPage.posterOnTop ? Text.AlignHCenter : Text.AlignLeft
                text: [browser.detail.releaseInfo, browser.detail.runtime, browser.detail.genres,
                       browser.detail.rating ? "★ " + browser.detail.rating + " IMDb" : ""].filter(s => s).join(detailPage.roundButtons ? " · " : "  ·  ")
                font.pixelSize: Theme.big ? Theme.s(16) : Theme.s(15)
            }
            Muted {
                width: parent.width
                visible: text !== ""
                text: browser.detail.description || ""
                color: Theme.text
                font.pixelSize: Theme.big ? Theme.s(17) : Theme.smallSize + 1
                lineHeight: nav.tv ? 1.35 : 1.1
                maximumLineCount: detailPage.narrow ? 4 : 6
                elide: Text.ElideRight
            }
            Muted {
                objectName: "detailPeople"
                width: parent.width
                visible: text !== ""
                horizontalAlignment: detailPage.posterOnTop ? Text.AlignHCenter : Text.AlignLeft
                // A TV and a phone: one line, cast first (mock-ups 05).
                text: detailPage.roundButtons
                      ? [browser.detail.cast || "", browser.detail.directors ? qsTr("Directed by %1").arg(browser.detail.directors) : ""].filter(s => s).join(" · ")
                      : [browser.detail.directors ? qsTr("Director: %1").arg(browser.detail.directors) : "",
                         browser.detail.cast ? qsTr("Cast: %1").arg(browser.detail.cast) : ""].filter(s => s).join("\n")
                font.pixelSize: Theme.big ? Theme.s(16) : Theme.smallSize + 1
                wrapMode: Text.Wrap
                maximumLineCount: detailPage.roundButtons ? 2 : 3
                elide: Text.ElideRight
            }
            // Wraps on a narrow page: up to five buttons.
            Item { width: 1; height: Theme.s(4) }
            Flow {
                width: parent.width
                spacing: Theme.s(10)
                AppButton {
                    id: playBestButton
                    objectName: "playBest"
                    implicitHeight: Theme.s(Theme.big ? 46 : 44)
                    visible: detailPage.isMovie
                    primary: true
                    iconName: "play"
                    text: detailPage.playBestFor !== "" ? qsTr("Finding the best…") : qsTr("Play")
                    onClicked: detailPage.playBest()
                    Keys.onReturnPressed: detailPage.playBest()
                    Keys.onEnterPressed: detailPage.playBest()
                }
                AppButton {
                    id: findStreamsButton
                    objectName: "findStreams"
                    implicitHeight: Theme.s(Theme.big ? 46 : 44)
                    visible: detailPage.isMovie && !detailPage.streamsAsked
                    iconName: "search"
                    text: qsTr("Find Streams")
                    onClicked: detailPage.askForStreams()
                    Keys.onReturnPressed: detailPage.askForStreams()
                    Keys.onEnterPressed: detailPage.askForStreams()
                }
                AppButton {
                    id: watchedButton
                    objectName: "movieWatched"
                    implicitHeight: Theme.s(Theme.big ? 46 : 44)
                    // Reads historyCount so it updates when the history changes.
                    readonly property bool watched: library.historyCount >= 0 && detailPage.isMovie
                        && library.progress(browser.detail.adapter + ":" + browser.detail.id + ":" + browser.detail.id) >= 1
                    visible: detailPage.isMovie && library.keepHistory && (browser.detail.id || "") !== ""
                    // Round (a phone, a TV): the eye, filled once watched (Tomer,
                    // 2026-12-15: a bare tick said nothing).
                    iconName: detailPage.roundButtons ? "eye" : watched ? "check" : "eye"
                    text: detailPage.roundButtons ? "" : watched ? qsTr("Watched") : qsTr("Mark watched")
                    checked: detailPage.roundButtons && watched
                    width: detailPage.roundButtons ? implicitHeight : implicitWidth
                    readonly property real roundPadding: (implicitHeight - Theme.s(Theme.big ? 19 : 16)) / 2
                    leftPadding: detailPage.roundButtons ? roundPadding : mirrored ? Theme.s(18) : iconSidePadding
                    rightPadding: detailPage.roundButtons ? roundPadding : mirrored ? iconSidePadding : Theme.s(18)
                    Accessible.name: watched ? qsTr("Watched") : qsTr("Mark watched")
                    onClicked: library.setWatched("", !watched)
                }
                AppButton {
                    objectName: "trailerButton"
                    implicitHeight: Theme.s(Theme.big ? 46 : 44)
                    visible: (browser.detail.trailer || "") !== ""
                    iconName: "film"
                    text: qsTr("Trailer")
                    Tip { shown: parent.hovered && browser.detail.trailer === "youtube"; text: qsTr("Opens on YouTube") }
                    onClicked: browser.playTrailer()
                }
                // IMDb's page for the title, in the browser (only IMDb's own
                // title pages: CatalogBrowser checks the link).
                AppButton {
                    objectName: "imdbButton"
                    implicitHeight: Theme.s(Theme.big ? 46 : 44)
                    visible: (browser.detail.imdbPage || "") !== ""
                    iconName: "link"
                    text: qsTr("IMDb")
                    onClicked: Qt.openUrlExternally(browser.detail.imdbPage)
                }
                AppButton {
                    id: libraryButton
                    objectName: "libraryButton"
                    implicitHeight: Theme.s(Theme.big ? 46 : 44)
                    // Reads library.items so it updates when the library changes.
                    readonly property bool saved: library.items.length >= 0 && library.contains(browser.detail.key || "")
                    visible: (browser.detail.id || "") !== ""
                    iconName: saved ? "check" : "plus"
                    // Its words everywhere, a phone and a TV too: a bare "+"
                    // said nothing (Tomer, 2026-12-15).
                    text: saved ? qsTr("In your library") : qsTr("Add to library")
                    Accessible.name: saved ? qsTr("In your library") : qsTr("Add to library")
                    onClicked: saved ? library.remove(browser.detail.key) : library.add(browser.detail)
                }
            }
            Muted {
                width: parent.width
                visible: findStreamsButton.visible
                text: qsTr("Play and Find Streams ask the add-ons you installed. Play only what you have the right to watch.")
            }
            Muted {
                width: parent.width
                visible: text !== ""
                text: browser.detailLoading ? qsTr("Loading details…") : browser.detailError !== "" ? qsTr("Details could not be loaded: %1").arg(browser.detailError) : ""
            }
        }
    }
    // The panel behind the streams at the side.
    Rectangle {
        objectName: "streamPanel"
        visible: detailPage.sideBySide && detailPage.streamsAsked
        x: movieStreams.x - Theme.s(18)
        y: -Theme.s(16)
        width: movieStreams.width + Theme.s(36)
        height: parent.height + Theme.s(60)   // its foot is under the window's
        radius: Theme.s(26)
        color: Qt.rgba(Theme.canvas.r, Theme.canvas.g, Theme.canvas.b, 0.72)
        border.color: Theme.divider
    }
    StreamList {
        id: movieStreams
        objectName: "movieStreams"
        nav: detailPage.nav
        asked: detailPage.streamsAsked
        pageScroll: detailPage.longPage
        topRoom: detailPage.longPage ? detailHeader.height + Theme.s(16) : 0
        footRoom: detailPage.longPage ? Math.max(nav.bleedFoot, Theme.s(16)) : Theme.s(16)
        readonly property real start: detailPage.sideBySide ? Math.round(parent.width * 0.44) : 0
        x: Theme.rtl ? 0 : start
        width: parent.width - start
        height: parent.height + (detailPage.longPage ? nav.bleedFoot : 0)
        visible: detailPage.isMovie && (detailPage.streamsAsked || detailPage.longPage)
    }
    // A long page goes under the header and the tab bar: the header's strip
    // fills in as the page goes up, with the movie's name once its own has
    // gone, and the foot fades out behind the tab bar.
    Rectangle {
        objectName: "detailTopStrip"
        visible: detailPage.longPage && detailPage.scrolled > 0
        x: -nav.bleedSide
        y: -nav.bleedTop
        width: parent.width + nav.bleedSide * 2
        height: nav.bleedTop
        color: Theme.background
        opacity: Math.min(1, detailPage.scrolled / Math.max(Theme.s(60), detailHeader.topPadding * 0.8))
        // Its lower edge is soft until the streams' bar comes up to it.
        Rectangle {
            anchors { left: parent.left; right: parent.right; top: parent.bottom }
            height: Theme.s(48)
            opacity: Math.max(0, Math.min(1, (movieStreams.topRoom - detailPage.scrolled) / height - 1))
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.background }
                GradientStop { position: 1.0; color: "transparent" }
            }
        }
        PlainText {
            x: nav.bleedSide + Theme.s(52)
            y: nav.headerMiddle - height / 2
            width: parent.width - x * 2
            text: browser.detail.name || ""
            color: Theme.text
            font.pixelSize: Theme.s(21)
            font.weight: Font.Bold
            elide: Text.ElideRight
            opacity: detailPage.scrolled > detailHeader.topPadding + Theme.s(60) ? 1 : 0
            Behavior on opacity { enabled: Theme.animations; NumberAnimation { duration: 150 } }
        }
    }
    Rectangle {
        visible: detailPage.longPage && nav.bleedFoot > 0
        x: -nav.bleedSide
        y: parent.height + nav.bleedFoot - height
        width: parent.width + nav.bleedSide * 2
        height: nav.bleedFoot * 1.4
        gradient: Gradient {
            GradientStop { position: 0.0; color: "transparent" }
            GradientStop { position: 0.6; color: Qt.rgba(Theme.canvas.r, Theme.canvas.g, Theme.canvas.b, 0.92) }
            GradientStop { position: 1.0; color: Theme.background }
        }
    }
    // The keys went back up to the details of a long page: its top shows.
    Connections {
        target: detailPage.Window.window
        enabled: detailPage.longPage && detailPage.visible && !Theme.quietFocus
        function onActiveFocusItemChanged() {
            for (let i = detailPage.Window.activeFocusItem; i; i = i.parent)
                if (i === detailHeader) { movieStreams.scrollTo(0); return }
        }
    }
    ListView {
        id: episodes
        objectName: "episodeList"
        anchors { left: parent.left; right: parent.right; top: parent.top; bottom: parent.bottom; topMargin: detailHeader.height + Theme.s(16)
                  leftMargin: -Theme.rowLiftRoom; rightMargin: -Theme.rowLiftRoom }   // room for a TV's grown row
        visible: browser.detail.isSeries === true
        clip: true
        activeFocusOnTab: true
        keyNavigationEnabled: true
        model: browser.videos
        ScrollBar.vertical: ScrollBar {}
        // Opened from Continue Watching's next episode: that episode is
        // selected and in view once the list is here.
        function selectFocusVideo() {
            const id = browser.focusVideoId
            if (id === "") return
            const list = browser.videos
            for (let i = 0; i < list.length; ++i) {
                if (list[i].id !== id) continue
                currentIndex = i
                positionViewAtIndex(i, ListView.Center)
                if (detailPage.visible) forceActiveFocus()
                return
            }
        }
        Connections {
            target: browser
            function onDetailChanged() { Qt.callLater(episodes.selectFocusVideo) }
        }
        section.property: "season"
        // The season's name, and a button that marks all of it watched or not.
        section.delegate: Item {
            id: seasonHeading
            required property string section
            // Reads historyCount so it updates when the history changes.
            readonly property bool allWatched: library.historyCount >= 0 && library.seasonWatched(section)
            width: ListView.view ? ListView.view.width : 0
            height: Math.max(seasonLabel.height, seasonButton.visible ? seasonButton.height + Theme.s(10) : 0)
            SectionLabel { id: seasonLabel; anchors.bottom: parent.bottom; leftPadding: Theme.rowLiftRoom; rightPadding: leftPadding; anchors.left: parent.left; section: seasonHeading.section }
            AppButton {
                id: seasonButton
                objectName: "seasonWatched"
                visible: library.keepHistory
                anchors { right: parent.right; rightMargin: Theme.s(8) + Theme.rowLiftRoom; bottom: parent.bottom; bottomMargin: Theme.s(2) }
                iconName: seasonHeading.allWatched ? "check" : "eye"
                text: seasonHeading.allWatched ? qsTr("Season watched") : qsTr("Mark season watched")
                onClicked: library.setSeasonWatched(seasonHeading.section, !seasonHeading.allWatched)
            }
        }
        delegate: RowItem {
            id: episodeRow
            required property var modelData
            required property int index
            readonly property bool watched: progress >= 1
            primary: modelData.label
            secondary: modelData.released
            progress: library.historyCount >= 0 ? library.progress(browser.detail.adapter + ":" + browser.detail.id + ":" + modelData.id) : -1
            onClicked: { episodes.currentIndex = index; browser.openVideo(index); nav.go("streams") }
            trailing: library.keepHistory ? watchedToggle : null
            Component {
                id: watchedToggle
                IconButton {
                    objectName: "episodeWatched"
                    iconName: "check"
                    active: episodeRow.watched
                    iconColor: episodeRow.watched ? Theme.accent : Theme.muted
                    opacity: episodeRow.watched || hovered ? 1 : 0.5
                    tip: episodeRow.watched ? qsTr("Mark unwatched (W)") : qsTr("Mark watched (W)")
                    onClicked: library.setWatched(episodeRow.modelData.id, !episodeRow.watched)
                }
            }
        }
        Keys.onReturnPressed: { browser.openVideo(currentIndex); nav.go("streams") }
        Keys.onEnterPressed: { browser.openVideo(currentIndex); nav.go("streams") }
        // W marks the selected episode watched, or not (the keyboard and TV
        // remote way to the check button on each row).
        Keys.onPressed: event => {
            if (event.key !== Qt.Key_W || !library.keepHistory || currentIndex < 0) return
            const video = browser.videos[currentIndex]
            if (!video) return
            const key = browser.detail.adapter + ":" + browser.detail.id + ":" + video.id
            library.setWatched(video.id, library.progress(key) < 1)
            event.accepted = true
        }
    }
}
