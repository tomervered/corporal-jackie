import QtQuick
import QtQuick.Window
import CorporalJackie.Player   // KeyedList
import "Format.js" as Format

// Home: the film to go on with, large; the rest of Continue Watching; and a
// row from each list of every add-on and folder, each with See all. With
// nothing to go on with, the ways to open something instead.
Item {
    id: homePage
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    // The keyboard starts on Resume (or the first row), so Enter and the
    // arrows work at once, and B (and the other letters) still reach the pages.
    function takeFocus() {
        // A TV starts on the first Up Next card: it is the film the words
        // above are about (TV mock-up, 2026-12-13).
        if (hero.visible && !nav.tv) (hero.card ? cardResume : resumeButton).forceActiveFocus()
        else if (homeContinue.count > 0) homeContinue.forceActiveFocus()
        else if (hero.visible) resumeButton.forceActiveFocus()
        else if (homeRows.count > 0) homeRows.itemAt(0).takeFocus()
        else openVideoButton.forceActiveFocus()
    }
    // Under the page header and the TV's tabs (Pages.qml): the art at the
    // top runs up behind them and out to the page's sides.
    z: -1

    readonly property var latest: library.continueWatching.length > 0 ? library.continueWatching[0] : null
    function resumeLatest() {
        if (!homePage.latest) return
        if (homePage.latest.upNext) { library.openNext(homePage.latest.itemKey, homePage.latest.videoId); return }
        library.resume(homePage.latest.key)
        nav.closeRequested()
    }
    // A TV and a phone held upright: the rows run on to the screen's sides
    // (Gallery mock-ups).
    readonly property bool bleed: nav.tv || nav.tabBarShown
    readonly property real columnsWidth: width - (nav.tabBarShown ? 0 : Theme.s(14))
    // Posters per row: about 3 across a phone held upright, 8 sideways.
    readonly property real minTileWidth: !nav.phone ? Theme.s(140) : nav.tabBarShown ? Theme.s(108) : Theme.s(96)
    // Wide cards of Up Next: about 4 across a desktop, 2 on a phone.
    // Upright on a phone: one and a half across, so the row shows it scrolls.
    readonly property real wideTileWidth: nav.tabBarShown ? Math.floor(columnsWidth * 0.6)
        : Math.floor((columnsWidth - Theme.posterGlowGutter * 2 - Theme.posterGap * (wideColumns - 1)) / wideColumns - Theme.s(30))
    readonly property int wideColumns: Math.max(2, Math.floor(columnsWidth / Theme.s(nav.phone ? 230 : 300)))

    // --- The art at the top (Gallery look, 2026-12-13) ---------------------------
    // The episode's still or the title's wide art (the first that loads),
    // else its poster, blurred, behind the words; it fades into the page at
    // the left and at the foot, and scrolls away with the page.
    readonly property var arts: homePage.latest ? [homePage.latest.backdrop, homePage.latest.still].filter(u => !!u) : []
    property int artIndex: 0
    onArtsChanged: artIndex = 0
    Item {
        id: backdrop
        objectName: "homeBackdrop"
        visible: hero.visible && !hero.card
        x: -nav.bleedSide
        y: -nav.bleedTop - flick.contentY
        width: homePage.width + nav.bleedSide * 2
        // A TV: the art fills the screen behind the rows (TV mock-up).
        height: nav.tv ? nav.bleedTop + homePage.height : nav.bleedTop + hero.height + Theme.s(70)
        clip: true
        Image {
            id: heroBlur
            objectName: "heroBlur"
            anchors.fill: parent
            visible: heroArt.status !== Image.Ready
            source: homePage.latest ? homePage.latest.poster : ""
            // Decoded tiny and drawn large: the smooth scaling blurs it.
            sourceSize.width: 24
            fillMode: Image.PreserveAspectCrop
            smooth: true
            asynchronous: true
            opacity: 0.55
        }
        Image {
            id: heroArt
            objectName: "heroArt"
            anchors { top: parent.top; bottom: parent.bottom; right: parent.right }
            width: parent.width * 0.78
            source: homePage.artIndex < homePage.arts.length ? homePage.arts[homePage.artIndex] : ""
            fillMode: Image.PreserveAspectCrop
            sourceSize.width: 1280
            asynchronous: true
            onStatusChanged: if (status === Image.Error) homePage.artIndex++
        }
        Rectangle {
            anchors.fill: parent
            visible: !nav.tv
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: Theme.fade(Theme.canvas, 0.94) }
                GradientStop { position: 0.3; color: Theme.fade(Theme.canvas, 0.78) }
                GradientStop { position: 0.6; color: Theme.fade(Theme.canvas, 0.25) }
                GradientStop { position: 1.0; color: Theme.fade(Theme.canvas, 0.05) }
            }
        }
        // A TV: the page's colour from the foot up to a third of the way
        // down, the art clearer near the top (TV mock-up).
        Rectangle {
            anchors.fill: parent
            visible: nav.tv
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.fade(Theme.canvas, 0.55) }
                GradientStop { position: 0.35; color: Theme.fade(Theme.canvas, 0.35) }
                GradientStop { position: 0.7; color: Theme.canvas }
                GradientStop { position: 1.0; color: Theme.canvas }
            }
        }
        Rectangle {
            anchors.fill: parent
            visible: !nav.tv
            gradient: Gradient {
                GradientStop { position: 0.0; color: Theme.fade(Theme.canvas, 0.35) }
                GradientStop { position: 0.2; color: Theme.fade(Theme.canvas, 0) }
                GradientStop { position: 0.62; color: Theme.fade(Theme.canvas, 0.15) }
                GradientStop { position: 1.0; color: Theme.canvas }
            }
        }
    }

    // Rows within half a screen of the view hold tiles, the others none
    // (about 2.5 MB of posters a row). Asked once the rows have their
    // places: as a binding, every row was near while all of them still stood
    // at the top, and the app made 80 tiles at start to show 16.
    function placeRows() {
        for (let i = 0; i < homeRows.count; ++i) homeRows.itemAt(i)?.forceLayout()
        homeColumn.forceLayout()
        for (let i = 0; i < homeRows.count; ++i) {
            const row = homeRows.itemAt(i)
            if (row) row.near = row.items.length > 0
                && row.y + row.height >= flick.contentY - homePage.height / 2
                && row.y <= flick.contentY + homePage.height * 1.5
        }
    }
    onHeightChanged: Qt.callLater(placeRows)
    // Just after a scroll, not in it: the press of a key is drawn first,
    // then the row half a screen ahead makes its tiles.
    Timer { id: rowsAfterScroll; interval: 40; onTriggered: homePage.placeRows() }

    Flickable {
    id: flick
    onContentYChanged: if (!rowsAfterScroll.running) rowsAfterScroll.start()
    // A TV: the rows run on to the screen's right side (TV mock-up).
    // and the focused card's growth and shadow are not cut at the left.
    anchors { fill: parent; rightMargin: homePage.bleed ? -nav.bleedSide : 0; leftMargin: homePage.bleed ? -nav.bleedSide : 0 }
    contentHeight: homeColumn.implicitHeight + Theme.s(24)
    clip: true
    boundsBehavior: Flickable.StopAtBounds
    ScrollBar.vertical: ScrollBar {}
    Column {
        id: homeColumn
        x: Theme.rtl ? parent.width - width - (homePage.bleed ? nav.bleedSide : 0) : homePage.bleed ? nav.bleedSide : 0
        width: homePage.columnsWidth
        spacing: nav.phone ? Theme.s(14) : Theme.s(26)
        onImplicitHeightChanged: Qt.callLater(homePage.placeRows)

        // --- Go on watching ----------------------------------------------------
        Item {
            id: hero
            objectName: "homeHero"
            // A phone sideways leaves it out: the rows of posters get the
            // screen (Tomer, 2026-12-07: more titles on screen).
            visible: homePage.latest !== null && !(nav.phone && !nav.tabBarShown)
            // Upright on a phone: a card with the art, the name, what is
            // left and a bar of how far in; a tap goes on (Gallery mock-up).
            readonly property bool card: nav.tabBarShown
            width: parent.width
            // A TV: the words at the top, Continue Watching right under
            // them (TV mock-up: the row starts 200 below the tabs).
            height: card ? Math.round(width * 0.62) : nav.tv ? Theme.s(174)
                  : Math.min(Theme.s(300), Math.max(Theme.s(200), Math.round(homePage.height * 0.42)))

            // The whole poster, never cropped, when there is no wide art.
            RoundedArtwork {
                id: heroPoster
                objectName: "heroPoster"
                anchors { left: parent.left; bottom: parent.bottom; bottomMargin: Theme.s(10) }
                height: Math.min(parent.height - Theme.s(30), Theme.s(240))
                width: Math.round(height / 1.5)
                visible: status === Image.Ready && heroArt.status !== Image.Ready && !hero.card && !nav.tv
                source: homePage.latest ? homePage.latest.poster : ""
                fillMode: Image.PreserveAspectFit
                progress: homePage.latest ? homePage.latest.progress : -1
            }
            Column {
                id: heroText
                visible: !hero.card
                anchors { left: heroPoster.visible ? heroPoster.right : parent.left; leftMargin: heroPoster.visible ? Theme.s(28) : 0 }
                y: nav.tv ? Theme.s(33) : parent.height - height - Theme.s(10)
                width: nav.tv ? Theme.s(547) : Math.min(parent.width * 0.62, Theme.s(640))
                spacing: nav.tv ? Theme.s(10) : Theme.s(6)
                PlainText {
                    width: parent.width
                    text: homePage.latest ? homePage.latest.name : ""
                    color: Theme.text
                    font.pixelSize: nav.tv ? Theme.s(56) : Theme.s(50)
                    font.weight: nav.tv ? Font.ExtraBold : Font.Bold
                    font.letterSpacing: nav.tv ? -Theme.s(1.3) : -1.2
                    wrapMode: Text.WordWrap
                    maximumLineCount: nav.tv ? 1 : 2
                    elide: Text.ElideRight
                    lineHeight: nav.tv ? 1 : 0.95
                }
                PlainText {
                    width: parent.width
                    text: !homePage.latest ? ""
                        : homePage.latest.upNext ? homePage.latest.subtitle
                        : (homePage.latest.subtitle !== "" ? homePage.latest.subtitle + " · " : qsTr("Paused at %1").arg(Format.time(homePage.latest.position)) + " · ")
                          + Format.remaining(homePage.latest)
                    color: Theme.muted
                    font.pixelSize: nav.tv ? Theme.s(15) : Theme.s(16)
                    elide: Text.ElideRight
                }
                PlainText {
                    width: parent.width
                    visible: text !== ""
                    text: homePage.latest && homePage.latest.description ? homePage.latest.description : ""
                    color: Theme.text
                    opacity: 0.85
                    font.pixelSize: nav.tv ? Theme.s(16) : Theme.s(15)
                    lineHeight: nav.tv ? 1.3 : 1
                    wrapMode: Text.WordWrap
                    maximumLineCount: 2
                    elide: Text.ElideRight
                }
                // A TV has no buttons here: OK on the first Up Next card,
                // which is this one, goes on (TV mock-up).
                Item { width: 1; height: Theme.s(8); visible: !nav.tv }
                Row {
                    anchors.left: parent.left
                    visible: !nav.tv
                    spacing: Theme.s(10)
                    AppButton {
                        id: resumeButton
                        objectName: "resumeButton"
                        primary: true
                        iconName: "play"
                        implicitHeight: Theme.s(44)
                        text: homePage.latest && homePage.latest.upNext ? qsTr("Next episode") : qsTr("Resume")
                        onClicked: homePage.resumeLatest()
                    }
                    AppButton {
                        visible: homePage.latest !== null && homePage.latest.canOpen === true && !homePage.latest.upNext
                        implicitHeight: Theme.s(44)
                        text: qsTr("Details")
                        onClicked: { const k = homePage.latest.itemKey; library.open(k) }
                    }
                }
            }

            // A phone held upright: the card.
            Item {
                id: heroCard
                objectName: "heroCard"
                visible: hero.card
                anchors.fill: parent
                RoundedArtwork {
                    id: cardArt
                    anchors.fill: parent
                    radius: Theme.s(20)
                    color: Theme.raised
                    backdrop: Theme.canvas
                    readonly property var arts: homePage.latest ? [homePage.latest.backdrop, homePage.latest.still, homePage.latest.poster].filter(u => !!u) : []
                    property int artIndex: 0
                    onArtsChanged: artIndex = 0
                    source: hero.card && artIndex < arts.length ? arts[artIndex] : ""
                    onStatusChanged: if (status === Image.Error) artIndex++
                }
                Rectangle {
                    anchors.fill: parent
                    radius: cardArt.radius
                    gradient: Gradient {
                        GradientStop { position: 0.35; color: "#00000000" }
                        GradientStop { position: 1.0; color: "#d0000000" }
                    }
                }
                TapHandler { onTapped: homePage.resumeLatest() }
                Column {
                    anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: Theme.s(21); bottomMargin: Theme.s(19) }
                    spacing: Theme.s(3)
                    PlainText {
                        anchors.left: parent.left
                        width: parent.width - cardResume.width - Theme.s(10)
                        text: homePage.latest ? homePage.latest.name : ""
                        color: "white"
                        font.pixelSize: Theme.s(28)
                        font.weight: Font.Bold
                        wrapMode: Text.WordWrap
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        lineHeight: 0.95
                    }
                    PlainText {
                        anchors.left: parent.left
                        width: parent.width - cardResume.width - Theme.s(10)
                        text: !homePage.latest ? ""
                            : (homePage.latest.subtitle !== "" ? homePage.latest.subtitle + " · " : "") + Format.remaining(homePage.latest)
                        color: "#e6ffffff"
                        font.pixelSize: Theme.s(16)
                        elide: Text.ElideRight
                        bottomPadding: Theme.s(10)
                    }
                    Rectangle {
                        width: parent.width
                        height: Theme.s(4)
                        radius: height / 2
                        color: Qt.rgba(1, 1, 1, 0.3)
                        Rectangle {
                            width: parent.width * Math.min(1, Math.max(0, homePage.latest ? homePage.latest.progress : 0))
                            height: parent.height
                            radius: height / 2
                            color: "white"
                        }
                    }
                }
                // Go on (also with Enter, and a TV remote's OK).
                IconButton {
                    id: cardResume
                    objectName: "cardResumeButton"
                    // The mock-up's card has no button: a tap on the card goes
                    // on. It shows only while it has the keyboard's focus.
                    opacity: visualFocus ? 1 : 0
                    anchors { right: parent.right; bottom: parent.bottom; margins: Theme.s(18); bottomMargin: Theme.s(30) }
                    width: Theme.s(48); height: Theme.s(48)
                    iconName: "play"
                    iconColor: Theme.accentText
                    takesFocus: true
                    touch: true
                    tip: qsTr("Resume")
                    background: Rectangle { radius: width / 2; color: Theme.accent; border.width: cardResume.visualFocus ? Theme.s(2) : 0; border.color: Theme.text }
                    onClicked: homePage.resumeLatest()
                }
            }
        }

        // --- Nothing to go on with: how to open something ---------------------
        // A phone held sideways keeps its few lines for posters: the header's
        // link and file buttons open things there.
        Rectangle {
            visible: homePage.latest === null && !(nav.phone && !nav.tabBarShown)
            width: parent.width
            height: openColumn.implicitHeight + Theme.s(48)
            radius: Theme.s(10)
            color: Theme.panel
            Column {
                id: openColumn
                anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: Theme.s(30) }
                spacing: Theme.s(6)
                PlainText { anchors.left: parent.left; text: qsTr("Watch Something"); color: Theme.text; font.pixelSize: Theme.s(26); font.weight: Font.Bold }
                Muted {
                    width: parent.width
                    // Phones and TVs have no drag and drop.
                    text: qsTr("Open a file, paste a magnet link, search or browse the catalogs below.")
                        + (Qt.platform.os === "android" ? "" : qsTr(" Drag and drop video files, subtitles or magnet links anywhere in the window."))
                    bottomPadding: Theme.s(12)
                }
                Row {
                    anchors.left: parent.left
                    spacing: Theme.s(8)
                    AppButton { id: openVideoButton; primary: true; iconName: "file"; text: qsTr("Open a video…"); onClicked: nav.openFileRequested() }
                    AppButton { iconName: "link"; text: qsTr("Open a link…"); onClicked: nav.openLinkRequested() }
                }
            }
        }

        Column {
            width: parent.width
            visible: homeContinue.count > 0
            // A TV: the cards close under the heading (their glow's room
            // is above them).
            spacing: nav.tv ? Theme.s(8) - Theme.posterGlowGutter : nav.tabBarShown ? Theme.s(12) - Theme.posterGlowGutter : Theme.s(12)
            Heading { anchors.left: parent.left; text: qsTr("Continue Watching"); font.pixelSize: nav.tv ? Theme.s(17) : nav.tabBarShown ? Theme.s(23) : Theme.headingSize }   // Tomer, 2026-12-14: not "Up Next"
            ContinueWatching {
                id: homeContinue
                skip: hero.visible && !nav.tv ? 1 : 0
                // A TV: cards lined up with the words, the row running on
                // to the screen's side, 293 wide (TV mock-up).
                x: homePage.bleed ? -nav.bleedSide - (Theme.rtl ? Theme.s(14) : 0) : 0
                width: homePage.bleed ? parent.width + nav.bleedSide * 2 + Theme.s(14) : parent.width
                leftMargin: homePage.bleed ? nav.bleedSide : Theme.posterGlowGutter
                spacing: nav.tv ? Theme.s(27) : nav.tabBarShown ? Theme.s(14) : Theme.posterGap
                tileWidth: nav.tv ? Theme.s(293) : nav.tabBarShown ? Theme.s(235) : homePage.wideTileWidth
                height: implicitHeight
                activeFocusOnTab: true
                onResumed: nav.closeRequested()
            }
        }

        Muted {
            width: parent.width
            visible: browser.catalogs.length === 0
            text: qsTr("Nothing to browse yet. Install an add-on under Add-ons, or add a folder with videos under Local.")
        }
        // Updated in place: a row that finishes loading leaves the others be.
        KeyedList { id: homeRowsModel; keyRole: "catalog"; values: browser.homeRows }
        Repeater {
            id: homeRows
            model: homeRowsModel
            PosterRow {
                id: homeRow
                required property var entry
                required property int index
                title: entry.name
                items: entry.items
                loading: entry.loading
                error: entry.error
                canSeeAll: true
                minTileWidth: homePage.minTileWidth
                fixedTileWidth: nav.tv ? Theme.s(140) : nav.tabBarShown ? Theme.s(141) : 0
                gap: nav.tv ? Theme.s(27) : nav.tabBarShown ? Theme.s(14) : Theme.posterGap
                bleed: homePage.bleed
                bleedSide: nav.bleedSide
                artOnly: homePage.bleed
                titleSize: nav.tv ? Theme.s(17) : nav.tabBarShown ? Theme.s(23) : Theme.headingSize
                near: false   // placeRows
                onItemsChanged: Qt.callLater(homePage.placeRows)
                onOpened: i => nav.openItem(() => browser.openRowItem(false, index, i))
                onSeeAll: { browser.openCatalog(entry.catalog); nav.discoverType = ""; nav.go("discover") }
                onFocusedIn: nav.reveal(flick, homeRow)
            }
        }
    }
}
}
