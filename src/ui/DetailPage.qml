import QtQuick
import QtQuick.Controls.Basic

// An item's details and, for a series, its episodes. For a movie, the ways
// to play it are listed here once the person presses Find streams: opening
// a movie asks the add-ons nothing, unless "Automatically search for streams" is
// on in Settings. The button shows at once, while the details still load:
// a movie's streams need only its id, which the poster already had.
Item {
    id: detailPage
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    readonly property bool isMovie: !browser.detail.isSeries && browser.detail.type !== "series"
    function takeFocus() {
        if (browser.detail.isSeries) episodes.forceActiveFocus()
        else if (isMovie && streamsAsked) movieStreams.takeFocus()
        else if (isMovie) findStreamsButton.forceActiveFocus()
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
    Connections {
        target: browser
        function onStreamsChanged() { detailPage.askAgain() }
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
        function onPageChanged() { if (detailPage.nav.page !== "detail") detailPage.streamsAskedFor = "" }
    }


    // The item's backdrop. Three looks to choose from (Tomer, 2026-12-01):
    // "card"    a rounded panel like Home's Continue Watching: the poster
    //           inset on the left, the wide art on the right fading in;
    // "rounded" the wide art over the page's width with rounded corners,
    //           the poster and words inside it;
    // "fade"    no edges: the art fades into the page on every side;
    // "soft"    the fade of "fade", inside a rounded panel.
    property string backdropStyle: "card"
    readonly property bool boxed: backdropStyle === "card" || backdropStyle === "rounded" || backdropStyle === "soft"
    readonly property bool fades: backdropStyle === "fade" || backdropStyle === "soft"
    // What the art fades into: the page, or the panel it sits in.
    readonly property color fadeColor: backdropStyle === "soft" ? Theme.panel : Theme.background
    readonly property real pad: boxed ? Theme.s(22) : 0
    Item {
        id: backdropBox
        objectName: "detailBackdrop"
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: detailPage.backdropStyle === "card" || detailPage.backdropStyle === "soft" ? detailHeader.height + 2 * detailPage.pad
              : Math.max(detailHeader.height + 2 * detailPage.pad, Math.min(detailPage.height * 0.5, width * 9 / 16))
        Rectangle {
            anchors.fill: parent
            visible: detailPage.backdropStyle === "card" || detailPage.backdropStyle === "soft"
            color: Theme.panel
        }
        Image {
            id: backdrop
            anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
            width: detailPage.backdropStyle === "card" ? parent.width * 0.68 : parent.width
            source: browser.detail.background || ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            opacity: detailPage.backdropStyle === "card" ? 1 : detailPage.backdropStyle === "rounded" ? 0.45
                   : detailPage.backdropStyle === "soft" ? 0.45 : 0.35
            sourceSize.width: 1280
        }
        // card: the panel fades over the art behind the words.
        Rectangle {
            anchors.fill: parent
            visible: detailPage.backdropStyle === "card"
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Qt.rgba(Theme.panel.r, Theme.panel.g, Theme.panel.b, 0.96) }
                GradientStop { position: 0.42; color: Qt.rgba(Theme.panel.r, Theme.panel.g, Theme.panel.b, 0.88) }
                GradientStop { position: 0.75; color: Qt.rgba(Theme.panel.r, Theme.panel.g, Theme.panel.b, 0.25) }
                GradientStop { position: 1.0; color: Qt.rgba(Theme.panel.r, Theme.panel.g, Theme.panel.b, 0.05) }
            }
        }
        // rounded: darker behind the words, on the left.
        Rectangle {
            anchors.fill: parent
            visible: detailPage.backdropStyle === "rounded"
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Qt.rgba(Theme.background.r, Theme.background.g, Theme.background.b, 0.6) }
                GradientStop { position: 0.6; color: Qt.rgba(Theme.background.r, Theme.background.g, Theme.background.b, 0.15) }
                GradientStop { position: 1.0; color: "transparent" }
            }
        }
        // fade: into the page at the bottom and at both sides.
        Rectangle {
            anchors.fill: parent
            visible: detailPage.fades && backdrop.status === Image.Ready
            gradient: Gradient {
                GradientStop { position: 0.0; color: "transparent" }
                GradientStop { position: 1.0; color: detailPage.fadeColor }
            }
        }
        Rectangle {
            anchors.fill: parent
            visible: detailPage.fades && backdrop.status === Image.Ready
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: detailPage.fadeColor }
                GradientStop { position: 0.15; color: "transparent" }
                GradientStop { position: 0.85; color: "transparent" }
                GradientStop { position: 1.0; color: detailPage.fadeColor }
            }
        }
        CornerMask {
            anchors.fill: parent
            visible: detailPage.boxed
            radius: Theme.s(12)
        }
    }

    Row {
        id: detailHeader
        x: detailPage.pad
        y: detailPage.pad
        width: parent.width - 2 * detailPage.pad
        spacing: Theme.s(24)
        RoundedArtwork {
            id: detailPoster
            width: Theme.s(170); height: Theme.s(255)
            visible: status === Image.Ready
            source: browser.detail.poster || ""
        }
        Column {
            width: parent.width - (detailPoster.visible ? detailPoster.width + Theme.s(24) : 0)
            spacing: Theme.s(8)
            PageTitle { width: parent.width; text: browser.detail.name || ""; wrapMode: Text.Wrap; maximumLineCount: 2 }
            Muted {
                width: parent.width
                visible: text !== ""
                text: [browser.detail.releaseInfo, browser.detail.runtime, browser.detail.genres].filter(s => s).join("  ·  ")
            }
            Muted {
                width: parent.width
                visible: text !== ""
                text: browser.detail.description || ""
                color: Theme.text
                maximumLineCount: 6
                elide: Text.ElideRight
            }
            Row {
                spacing: Theme.s(8)
                AppButton {
                    id: findStreamsButton
                    objectName: "findStreams"
                    visible: detailPage.isMovie && !detailPage.streamsAsked
                    primary: true
                    iconName: "play"
                    text: "Find Streams"
                    onClicked: detailPage.askForStreams()
                    Keys.onReturnPressed: detailPage.askForStreams()
                    Keys.onEnterPressed: detailPage.askForStreams()
                }
                AppButton {
                    id: libraryButton
                    // Reads library.items so it updates when the library changes.
                    readonly property bool saved: library.items.length >= 0 && library.contains(browser.detail.key || "")
                    visible: (browser.detail.id || "") !== ""
                    iconName: saved ? "check" : "plus"
                    text: saved ? "In your library" : "Add to library"
                    onClicked: saved ? library.remove(browser.detail.key) : library.add(browser.detail)
                }
            }
            Muted {
                width: parent.width
                visible: findStreamsButton.visible
                text: "Find Streams asks the add-ons you installed. Play only what you have the right to watch."
            }
            Muted {
                width: parent.width
                visible: detailPage.isMovie && detailPage.streamsAsked && preferences.findStreamsAutomatically
                text: "Streams are found automatically (Settings, Torrents and copyright). Play only what you have the right to watch."
            }
            Muted {
                width: parent.width
                visible: text !== ""
                text: browser.detailLoading ? "Loading details…" : browser.detailError !== "" ? "Details could not be loaded: " + browser.detailError : ""
            }
        }
    }
    StreamList {
        id: movieStreams
        objectName: "movieStreams"
        nav: detailPage.nav
        anchors { left: parent.left; right: parent.right; top: detailPage.backdropStyle === "card" || detailPage.backdropStyle === "soft" ? backdropBox.bottom : detailHeader.bottom; bottom: parent.bottom; topMargin: Theme.s(16) }
        visible: detailPage.isMovie && detailPage.streamsAsked
    }
    ListView {
        id: episodes
        anchors { left: parent.left; right: parent.right; top: detailPage.backdropStyle === "card" || detailPage.backdropStyle === "soft" ? backdropBox.bottom : detailHeader.bottom; bottom: parent.bottom; topMargin: Theme.s(16) }
        visible: browser.detail.isSeries === true
        clip: true
        activeFocusOnTab: true
        keyNavigationEnabled: true
        model: browser.videos
        ScrollBar.vertical: ScrollBar {}
        section.property: "season"
        section.delegate: SectionLabel {}
        delegate: RowItem {
            required property var modelData
            required property int index
            primary: modelData.label
            secondary: modelData.released
            progress: library.historyCount >= 0 ? library.progress(browser.detail.adapter + ":" + browser.detail.id + ":" + modelData.id) : -1
            onClicked: { episodes.currentIndex = index; browser.openVideo(index); nav.go("streams") }
        }
        Keys.onReturnPressed: { browser.openVideo(currentIndex); nav.go("streams") }
        Keys.onEnterPressed: { browser.openVideo(currentIndex); nav.go("streams") }
    }
}
