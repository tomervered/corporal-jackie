import QtQuick
import CorporalJackie.Player   // VideoSurface, Session and the Playback enums, from C++
import "Format.js" as Format

// The player's controls under the video, and the cards that open over it
// (Gallery mock-ups 13 to 17, 2026-12-13). Three layouts of the same parts:
//
// - A computer: Tomer's bar, one row on a fade: play, next chapter,
//   chapters, the time, seek (with chapter breaks and the A-B range), then
//   episodes (for a series), the speaker, audio and subtitles, playback
//   settings and full screen. Back and Close sit at the top right (Main.qml).
// - A phone (`phone`): the times at either end of the seek bar; under it
//   Episodes and Next for a series on the left and the volume button on the
//   right. The top row and the big buttons are in PhonePlayer.qml.
// - A TV (`tv`): the title over the seek bar, the time in a bubble on it,
//   and one centred row of big buttons: 10 s back, play, 10 s on, Audio &
//   subtitles, Chapters and Episodes, settings, the volume button.
//
// Each button opens its card above the bar (a phone: a sheet at the side).
// One is open at a time: a click on the same button closes it, a click on
// another switches. Every icon has a tooltip and a screen-reader name.
Item {
    id: controlBar
    property bool shown: true
    // How far the last jump in the video went ("+0:05"); set by Main.
    property string jumpCue: ""
    property bool fullScreen: false
    property bool statsShown: false
    property bool phone: false
    property bool tv: false
    // A phone held upright: room between the seek bar and the volume
    // button for the big buttons (PhonePlayer.qml, mock-up 13d).
    property real middleRoom: 0
    readonly property real middleTop: phonePlayed.y + phonePlayed.height + Theme.s(12)
    readonly property bool desktop: !phone && !tv
    // The video goes to the screen untouched (AndroidVideo).
    readonly property bool pictureFixed: typeof androidVideo !== "undefined" && androidVideo.pictureFixed
    // "", "chapters", "volume", "tracks", "settings", "picture",
    // "episodes" or "shortcuts".
    property string openPanel: ""
    // The playback setting showing its choices, or "".
    property string openChoice: ""
    property string tracksTab: "subtitles"
    // The pointer is on the bar or a card is open: keep it showing.
    readonly property bool inUse: barHover.hovered || seek.pressed || openPanel !== ""
    signal subtitleFileRequested()
    signal audioFileRequested()
    signal settingsRequested()
    signal statsRequested()
    // A key press changed the volume with the slider closed, or the video jumped:
    // the window shows the bar for a moment so the cue can be seen.
    signal cueShown()
    signal fullScreenRequested()

    function togglePanel(name) {
        if (name === "episodes" && !isSeries) return
        openPanel = openPanel === name ? "" : name
        openChoice = ""
        if (openPanel === "episodes") episodes.reset()
    }
    function closePanel() { openPanel = ""; openChoice = "" }
    // The app's Cast devices (Casting.h); null where there are none to use.
    readonly property var castApi: typeof cast !== "undefined" ? cast : null
    onShownChanged: if (!shown) { closePanel(); padClear() }

    // --- What is playing ----------------------------------------------------

    // Read once per change: session.chapters builds the whole list on each read.
    readonly property var chapterList: session.chapters
    readonly property bool hasChapters: chapterList.length > 1
    // Where each chapter after the first starts, as a share of the video:
    // the seek bar's gaps.
    readonly property var chapterGaps: {
        const d = session.duration
        if (!hasChapters || !(d > 0)) return []
        const out = []
        for (let i = 0; i < chapterList.length; ++i) {
            const f = chapterList[i].start / d
            if (f > 0 && f < 1 && (out.length === 0 || f > out[out.length - 1])) out.push(f)
        }
        return out
    }
    readonly property var episodeList: browser.playingEpisodes
    readonly property bool isSeries: episodeList.length > 0
    readonly property int episodeIndex: isSeries ? browser.playingEpisodeIndex : -1
    readonly property var playingEpisode: episodeIndex >= 0 ? episodeList[episodeIndex] : null
    readonly property bool hasNextEpisode: episodeIndex >= 0 && episodeIndex < episodeList.length - 1
    // The title over the video (a phone's top row, a TV's bar) and the line
    // under it: "S2 · E4 · The Logbook" for an episode, "Chapter 3 · The
    // Pier" for a film with chapters.
    readonly property string heading: playingEpisode ? browser.playingShowName : session.title
    readonly property string subheading: {
        if (playingEpisode) {
            const e = playingEpisode
            const parts = []
            if (e.seasonNumber > 0) parts.push("S" + e.seasonNumber)
            if (e.episode > 0) parts.push("E" + e.episode)
            if (e.title) parts.push(e.title)
            return parts.join(" · ")
        }
        const c = session.currentChapter
        if (!hasChapters || c < 0 || c >= chapterList.length) return ""
        return "Chapter " + (c + 1) + (chapterList[c].title ? " · " + chapterList[c].title : "")
    }
    // The time shown: while the knob is dragged, where it would go.
    readonly property real shownTime: seek.pressed ? seek.value : session.position
    readonly property string playedTime: Format.time(shownTime)
    readonly property string remainingText: "−" + Format.time(Math.max(0, session.duration - shownTime))

    // --- Parts the bar and its cards share --------------------------------------

    // The dot of a slider: seek, volume, a picture setting.
    component Knob: Rectangle {
        height: width
        radius: width / 2
        color: Theme.accent
        border.color: "#80000000"
    }
    // The thin line between two groups of a card's rows.
    component CardLine: Rectangle {
        x: Theme.s(4)
        width: parent.width - Theme.s(8)
        height: 1
        color: Theme.pDivider
    }
    // What a jump or a volume step came to, over its place on the bar.
    component Cue: Toast {
        anchors { bottom: parent.top; horizontalCenter: parent.horizontalCenter }
        fontSize: Theme.s(15)
        bold: true
    }
    component VolumeCue: Cue {
        visible: volumeCueTimer.running
        text: controlBar.shownVolume + "%"
    }
    // A row that opens its choices; one is open at a time.
    component BarChoices: PanelChoices {
        open: controlBar.openChoice === key
        onToggled: controlBar.openChoice = open ? "" : key
    }

    // --- Volume ---------------------------------------------------------------

    // One wheel notch over the speaker or its slider: 5%.
    function nudgeVolume(delta) {
        if (delta === 0) return
        session.volume = Math.max(0, Math.min(session.maxVolume, Math.round(session.volume + (delta > 0 ? 5 : -5))))
        if (session.muted) session.muted = false
    }
    // A phone's and a TV's volume button: off, 100%, 150% and round again
    // (Tomer, 2026-12-13: no slider there). A level in between goes up to
    // the next stop.
    readonly property real shownVolume: session.muted ? 0 : Math.round(session.volume)
    function cycleVolume() {
        const v = shownVolume
        if (v >= session.maxVolume) { session.muted = true; return }
        session.volume = v < 100 ? 100 : session.maxVolume
        session.muted = false
    }
    readonly property string volumeIcon: shownVolume <= 0 ? "muted" : "volume"
    readonly property bool volumeBoosted: shownVolume > 100

    // The volume above the speaker, for a second after it changes while the
    // slider is closed (the Up and Down keys, the wheel, the buttons).
    property real lastVolume: -1
    Connections {
        target: session
        function onVolumeChanged() {
            const v = controlBar.shownVolume
            if (controlBar.lastVolume >= 0 && v !== controlBar.lastVolume && controlBar.openPanel !== "volume") {
                volumeCueTimer.restart()
                controlBar.cueShown()
            }
            controlBar.lastVolume = v
        }
    }
    Timer { id: volumeCueTimer; interval: 1200 }

    height: phone ? Theme.s(112) + middleRoom : tv ? Theme.s(212) : Theme.s(84)
    opacity: shown ? 1 : 0
    Behavior on opacity { enabled: Theme.animations; NumberAnimation { duration: 200 } }
    HoverHandler { id: barHover }

    // How far the fade reaches past the bar's sides: a phone keeps its
    // buttons clear of the camera cut-out, but the fade runs to the edges.
    property real bleedLeft: 0
    property real bleedRight: 0
    property real bleedBottom: 0
    // A phone held upright: the highest a sheet goes, in the window (the foot of the picture).
    property real sheetTop: 0
    // The fade that keeps the icons readable over a bright picture. It runs
    // 1 px past the bottom: at 175 % a 1440 px screen is 822.86 logical px,
    // the window's 822 leave the last pixel row undrawn, and with the video
    // in its own window below (docs/NATIVE_VIDEO.md) that row showed the
    // plain picture under the bar.
    Rectangle {
        visible: !controlBar.phone   // a phone dims the whole picture instead (Main.qml)
        anchors { fill: parent; leftMargin: -controlBar.bleedLeft; rightMargin: -controlBar.bleedRight; bottomMargin: -1
                  topMargin: controlBar.tv ? -Theme.s(40) : 0 }
        gradient: Gradient {
            GradientStop { position: 0; color: Theme.fade(Theme.pCanvas, 0) }
            GradientStop { position: 0.7; color: Theme.fade(Theme.pCanvas, Theme.haloStrength * 0.92) }
            GradientStop { position: 1; color: Theme.fade(Theme.pCanvas, Theme.haloStrength) }
        }
    }
    // Clicks on the bar stay here (they would pause the video below).
    MouseArea { anchors.fill: parent; enabled: controlBar.shown; acceptedButtons: Qt.AllButtons }

    // --- A computer's bar, left -------------------------------------------------

    Row {
        id: leftGroup
        visible: controlBar.desktop
        anchors { left: parent.left; leftMargin: Theme.s(14); bottom: parent.bottom; bottomMargin: Theme.s(10) }
        height: Theme.s(40)
        spacing: Theme.s(2)
        IconButton {
            id: playButton
            onPlayer: true
            objectName: "playPause"
            readonly property bool stopped: session.paused || session.state === Playback.Ended
            iconName: stopped ? "play" : "pause"
            tip: stopped ? "Play (Space)" : "Pause (Space)"
            Accessible.name: stopped ? "Play" : "Pause"
            onClicked: session.togglePause()
        }
        // The video's next chapter (a song in a concert, a scene in a film);
        // an episode with no chapters: the next episode's streams.
        IconButton {
            id: nextChapterButton
            onPlayer: true
            objectName: "nextTrack"
            readonly property bool episodeNext: !controlBar.hasChapters && controlBar.hasNextEpisode
            visible: controlBar.hasChapters || episodeNext
            enabled: episodeNext || session.currentChapter < controlBar.chapterList.length - 1
            iconName: "next"
            iconSize: Theme.s(18)
            tip: episodeNext ? "Next Episode" : "Next Chapter"
            onClicked: episodeNext ? controlBar.openNextEpisode() : session.nextChapter()
        }
        IconButton {
            onPlayer: true
            id: chaptersButton
            objectName: "trackList"
            visible: controlBar.hasChapters
            iconName: "chapters"
            tip: controlBar.openPanel === "chapters" ? "" : "Chapters"
            Accessible.name: "Chapters"
            active: controlBar.openPanel === "chapters"
            onClicked: controlBar.togglePanel("chapters")
        }
        // Where it is, bright; how long it is, muted. A jump shows its size
        // above it ("+0:05"), the way a key press on the volume shows above the speaker.
        Item {
            anchors.verticalCenter: parent.verticalCenter
            width: timeRow.width
            height: timeRow.height
            Row {
                id: timeRow
                leftPadding: Theme.s(8)
                Accessible.role: Accessible.StaticText
                Accessible.name: "Played " + Format.time(session.position) + " of " + Format.time(session.duration)
                Text {
                    id: playedText
                    textFormat: Text.PlainText
                    text: controlBar.playedTime
                    color: Theme.pText
                    font.pixelSize: Theme.smallSize + 1
                }
                Text {
                    textFormat: Text.PlainText
                    visible: controlBar.width > Theme.s(640)
                    text: " / " + Format.time(session.duration)
                    color: Theme.pMuted
                    font.pixelSize: Theme.smallSize + 1
                }
            }
            Cue {
                objectName: "jumpCue"
                visible: controlBar.jumpCue !== "" && controlBar.desktop
                // Centered over the time played.
                anchors { bottomMargin: Theme.s(2); horizontalCenter: undefined }
                x: timeRow.leftPadding + playedText.width / 2 - width / 2
                text: controlBar.jumpCue
            }
        }
    }

    // --- A TV's title, over the seek bar ------------------------------------------

    Column {
        id: tvTitle
        visible: controlBar.tv
        anchors { left: seek.left; right: seek.right; bottom: seek.top; bottomMargin: Theme.s(30) }
        spacing: Theme.s(2)
        Text {
            objectName: "tvPlayerTitle"
            width: parent.width
            textFormat: Text.PlainText
            text: controlBar.heading
            color: Theme.pText
            font.pixelSize: Theme.s(30)
            font.weight: Font.Bold
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            visible: text !== ""
            textFormat: Text.PlainText
            text: controlBar.subheading
            color: Theme.mix(Theme.pText, Theme.pPanel, 0.8)
            font.pixelSize: Theme.s(15)
            elide: Text.ElideRight
        }
    }

    // --- Seek ------------------------------------------------------------------------

    Slider {
        id: seek
        objectName: "seekBar"
        anchors {
            left: controlBar.phone ? phonePlayed.right : controlBar.tv ? parent.left : leftGroup.right
            right: controlBar.phone ? phoneRemaining.left : controlBar.tv ? parent.right : rightGroup.left
            leftMargin: controlBar.phone ? Theme.s(12) : controlBar.tv ? Theme.s(73) : Theme.s(14)
            rightMargin: controlBar.phone ? Theme.s(12) : controlBar.tv ? Theme.s(73) : Theme.s(8)
        }
        y: controlBar.phone ? phonePlayed.y + phonePlayed.height / 2 - height / 2
         : controlBar.tv ? tvRemaining.y - height + Theme.s(2)
         : leftGroup.y + leftGroup.height / 2 - height / 2
        height: Theme.s(30)
        from: 0
        to: Math.max(1, session.duration)
        value: pressed ? value : session.position
        focusPolicy: Qt.NoFocus
        onMoved: session.seek(value)
        Accessible.name: "Playback Position"
        Accessible.description: Format.time(session.position) + " of " + Format.time(session.duration)
        HoverHandler { id: seekHover }

        // The chapter a time falls in, or -1.
        function chapterAt(t) {
            const list = controlBar.chapterList
            let found = -1
            for (let i = 0; i < list.length; ++i)
                if (list[i].start <= t) found = i
            return found
        }
        readonly property real hoverTime: seekHover.hovered
            ? Math.max(0, Math.min(1, (seekHover.point.position.x - leftPadding) / availableWidth)) * to : 0
        // A TV: how far the torrent has fetched ahead, lighter than the
        // played part (mock-up 13).
        readonly property real bufferedTo: session.duration > 0 && session.streamBufferedSeconds > 0
            ? Math.min(1, (session.position + session.streamBufferedSeconds) / session.duration) : 0

        background: Item {
            x: seek.leftPadding
            y: seek.topPadding + seek.availableHeight / 2 - height / 2
            width: seek.availableWidth
            height: controlBar.tv ? Theme.s(6) : controlBar.phone ? Theme.s(5)
                  : seekHover.hovered || seek.pressed ? Theme.s(5) : Theme.s(4)
            Behavior on height { enabled: Theme.animations; NumberAnimation { duration: 100 } }
            // The track in pieces, one per chapter, with a thin gap where
            // each chapter starts (Tomer, 2026-12-15: every chapter, as gaps,
            // not ticks over the bar). No chapters: one piece.
            Repeater {
                id: pieces
                // Crowded (pieces under 16 px on average): a hairline gap, so a
                // hundred chapters still read as a bar, not a dotted line.
                readonly property real gap: controlBar.chapterGaps.length === 0 ? 0
                    : parent.width / (controlBar.chapterGaps.length + 1) < Theme.s(16) ? 1 : Math.max(1, Theme.s(2))
                model: controlBar.chapterGaps.length + 1
                Item {
                    id: piece
                    required property int index
                    readonly property real from: index === 0 ? 0 : controlBar.chapterGaps[index - 1]
                    readonly property real to: index === controlBar.chapterGaps.length ? 1 : controlBar.chapterGaps[index]
                    readonly property real startX: from * parent.width + (index === 0 ? 0 : pieces.gap / 2)
                    readonly property real endX: to * parent.width - (index === controlBar.chapterGaps.length ? 0 : pieces.gap / 2)
                    // Square-ish cuts: rounded pieces would read as a dotted line.
                    readonly property real round: pieces.gap > 0 ? Math.min(Theme.s(1), height / 2) : height / 2
                    function filled(fraction) { return Math.max(0, Math.min(width, fraction * parent.width - x)) }
                    x: startX
                    width: Math.max(1, endX - startX)
                    height: parent.height
                    Rectangle {
                        anchors.fill: parent
                        radius: piece.round
                        color: controlBar.tv ? Theme.fade(Theme.pText, 0.22) : Theme.pLine
                    }
                    Rectangle {
                        visible: controlBar.tv && seek.bufferedTo > seek.visualPosition && width > 0
                        width: piece.filled(seek.bufferedTo)
                        height: parent.height
                        radius: piece.round
                        color: Theme.fade(Theme.pText, 0.45)
                    }
                    Rectangle {
                        visible: width > 0
                        width: piece.filled(seek.visualPosition)
                        height: parent.height
                        radius: piece.round
                        color: controlBar.tv ? Theme.pText : Theme.accent
                    }
                }
            }
            // A-B repeat range
            Rectangle {
                visible: session.abLoopA >= 0 && session.duration > 0
                x: (session.abLoopA / Math.max(1, session.duration)) * parent.width
                width: session.abLoopB >= 0 ? ((session.abLoopB - session.abLoopA) / Math.max(1, session.duration)) * parent.width : Theme.s(2)
                y: parent.height + Theme.s(3)
                height: Theme.s(3)
                color: Theme.pText
                opacity: 0.8
            }
        }
        handle: Knob {
            visible: !controlBar.tv   // a TV shows the time in a bubble instead
            x: seek.leftPadding + seek.visualPosition * seek.availableWidth - width / 2
            y: seek.topPadding + seek.availableHeight / 2 - height / 2
            width: controlBar.phone ? Theme.s(18) : seekHover.hovered || seek.pressed ? Theme.s(15) : Theme.s(13)
            Behavior on width { enabled: Theme.animations; NumberAnimation { duration: 100 } }
        }
        // A TV: the time played, in a white bubble over where it is.
        Rectangle {
            objectName: "tvTimeBubble"
            visible: controlBar.tv && session.duration > 0
            x: Math.max(0, Math.min(seek.width - width, seek.leftPadding + seek.visualPosition * seek.availableWidth - width / 2))
            y: seek.background.y - height - Theme.s(12)
            width: bubbleText.implicitWidth + Theme.s(28)
            height: bubbleText.implicitHeight + Theme.s(8)
            radius: Theme.s(6)
            color: Theme.pText
            Text {
                id: bubbleText
                anchors.centerIn: parent
                textFormat: Text.PlainText
                text: controlBar.playedTime
                color: Theme.pCanvas
                font.pixelSize: Theme.s(16)
                font.weight: Font.Bold
            }
        }
        // The time (and chapter) under the pointer.
        Rectangle {
            visible: seekHover.hovered && session.duration > 0 && !controlBar.tv
            x: Math.max(0, Math.min(seek.width - width, seekHover.point.position.x - width / 2))
            y: -height - Theme.s(4)
            width: hoverText.implicitWidth + Theme.s(14)
            height: hoverText.implicitHeight + Theme.s(8)
            radius: Theme.s(4)
            color: Theme.pPanel
            border.color: Theme.pLine
            Text {
                id: hoverText
                textFormat: Text.PlainText
                anchors.centerIn: parent
                text: {
                    const i = seek.chapterAt(seek.hoverTime)
                    const c = i >= 0 ? controlBar.chapterList[i] : null
                    return Format.time(seek.hoverTime) + (c ? "  ·  " + (c.title || "Chapter " + (i + 1)) : "")
                }
                color: Theme.pText
                font.pixelSize: Theme.s(12)
            }
        }
    }

    // A TV: the time left, under the right end of the seek bar.
    Text {
        id: tvRemaining
        visible: controlBar.tv
        anchors { right: seek.right; bottom: tvButtons.top; bottomMargin: Theme.s(14) }
        textFormat: Text.PlainText
        text: controlBar.remainingText
        color: Theme.mix(Theme.pText, Theme.pPanel, 0.8)
        font.pixelSize: Theme.s(15)
    }

    // --- A phone's times, at either end of the seek bar ----------------------------

    Text {
        id: phonePlayed
        objectName: "phonePlayed"
        visible: controlBar.phone
        anchors { left: parent.left; leftMargin: Theme.s(34); bottom: phoneButtons.top; bottomMargin: Theme.s(16) + controlBar.middleRoom }
        textFormat: Text.PlainText
        text: controlBar.playedTime
        color: Theme.pText
        font.pixelSize: Theme.s(15)
        Cue {
            objectName: "phoneJumpCue"
            visible: controlBar.jumpCue !== "" && controlBar.phone
            anchors.bottomMargin: Theme.s(6)
            text: controlBar.jumpCue
        }
    }
    Text {
        id: phoneRemaining
        objectName: "phoneRemaining"
        visible: controlBar.phone
        anchors { right: parent.right; rightMargin: Theme.s(34); verticalCenter: phonePlayed.verticalCenter }
        textFormat: Text.PlainText
        text: controlBar.remainingText
        color: Theme.pText
        font.pixelSize: Theme.s(15)
    }

    // --- Round buttons of a phone and a TV ------------------------------------------

    // What they stand on. A TV's labelled buttons show no pressed colour.
    component Disc: Rectangle {
        required property Item button
        property bool lit: false
        radius: height / 2
        color: button.ringed ? Theme.pText
             : lit ? Theme.accent
             : button.down && button instanceof DiscButton ? Theme.pDiscPressed
             : button.hovered ? Theme.pDiscHover
             : Theme.pDisc
    }
    // A disc with an icon. A TV's ring is the button itself: it turns white
    // with a dark icon and grows a little (mock-up 13, as PR B's pages).
    component DiscButton: IconButton {
        id: disc
        onPlayer: true
        touch: controlBar.phone
        readonly property bool tvButton: true
        readonly property bool ringed: controlBar.padItem === disc && controlBar.shown
        // The volume at 150%: the accent, with a dark icon.
        property bool lit: false
        width: controlBar.tv ? Theme.s(50) : Theme.s(42)
        height: width
        iconSize: Theme.s(22)
        iconColor: ringed ? Theme.pCanvas : lit ? Theme.accentText : Theme.pText
        scale: ringed ? 1.08 : touch && down ? 0.9 : 1
        Behavior on scale { enabled: Theme.animations; NumberAnimation { duration: 110 } }
        background: Disc { button: disc; lit: disc.lit }
    }
    // A TV's labelled button: an icon and its words in a pill.
    component LabelButton: AbstractButton {
        id: labelled
        property string iconName
        readonly property bool tvButton: true
        readonly property bool ringed: controlBar.padItem === labelled && controlBar.shown
        property bool active: false
        focusPolicy: Qt.NoFocus
        hoverEnabled: Theme.tips
        height: Theme.s(50)
        leftPadding: Theme.s(18)
        rightPadding: Theme.s(18)
        scale: ringed ? 1.06 : 1
        Behavior on scale { enabled: Theme.animations; NumberAnimation { duration: 110 } }
        Accessible.name: text
        contentItem: Row {
            spacing: Theme.s(10)
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: labelled.iconName
                size: Theme.s(19)
                color: labelled.ringed ? Theme.pCanvas : labelled.active ? Theme.accent : Theme.pText
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText
                text: labelled.text
                color: labelled.ringed ? Theme.pCanvas : Theme.pText
                font.pixelSize: Theme.s(15)
                font.weight: Font.DemiBold
            }
        }
        background: Disc { button: labelled }
    }

    // A phone: Episodes and Next (a series) on the left, the volume on the right.
    Item {
        id: phoneButtons
        visible: controlBar.phone
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom
                  leftMargin: Theme.s(26); rightMargin: Theme.s(26); bottomMargin: Theme.s(8) }
        height: Theme.s(42)
        Row {
            spacing: Theme.s(8)
            DiscButton {
                id: phoneEpisodesButton
                objectName: "phoneEpisodes"
                visible: controlBar.isSeries
                iconName: "episodes"
                tip: "Episodes"
                active: controlBar.openPanel === "episodes"
                onClicked: controlBar.togglePanel("episodes")
            }
            // The film's or episode's own chapters (Tomer, 2026-12-15).
            DiscButton {
                id: phoneChaptersButton
                objectName: "phoneChapters"
                visible: controlBar.hasChapters
                iconName: "chapters"
                tip: "Chapters"
                active: controlBar.openPanel === "chapters"
                onClicked: controlBar.togglePanel("chapters")
            }
            // Next, last of the left group (Tomer, 2026-12-15): the next
            // chapter, or with no chapters the next episode's ways to play.
            DiscButton {
                id: phoneNextButton
                objectName: "phoneNext"
                readonly property bool chapterNext: controlBar.hasChapters
                visible: chapterNext || controlBar.isSeries
                enabled: chapterNext ? session.currentChapter < controlBar.chapterList.length - 1 : controlBar.hasNextEpisode
                iconName: "next"
                iconSize: Theme.s(20)
                tip: chapterNext ? "Next chapter" : "Next episode"
                onClicked: chapterNext ? session.nextChapter() : controlBar.openNextEpisode()
            }
        }
        DiscButton {
            id: phoneCastButton
            objectName: "phoneCast"
            visible: !!controlBar.castApi
            anchors { right: phoneVolumeButton.left; rightMargin: Theme.s(8) }
            iconName: "cast"
            lit: !!controlBar.castApi && controlBar.castApi.active
            tip: qsTr("Cast")
            active: controlBar.openPanel === "cast"
            onClicked: controlBar.togglePanel("cast")
        }
        DiscButton {
            id: phoneVolumeButton
            objectName: "phoneVolume"
            anchors.right: parent.right
            iconName: controlBar.volumeIcon
            lit: controlBar.volumeBoosted
            tip: "Volume " + controlBar.shownVolume + "%"
            onClicked: controlBar.cycleVolume()
            VolumeCue { anchors.bottomMargin: Theme.s(6); fontSize: Theme.s(14) }
        }
    }
    // The Next button: the next episode's ways to play, in the Episodes sheet.
    function openNextEpisode() {
        if (!hasNextEpisode) return
        openPanel = "episodes"
        openChoice = ""
        episodes.reset()
        episodes.pick(episodeIndex + 1)
    }

    // A TV's row of buttons, centred at the foot.
    Row {
        id: tvButtons
        visible: controlBar.tv
        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: Theme.s(26) }
        spacing: Theme.s(16)
        DiscButton {
            id: tvBack
            objectName: "tvBack10"
            anchors.verticalCenter: parent.verticalCenter
            iconName: "back10"
            tip: "Back 10 seconds"
            onClicked: session.seekRelative(-10)
        }
        DiscButton {
            id: tvPlay
            objectName: "tvPlayPause"
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.s(56)
            iconSize: Theme.s(24)
            // Dark like every other disc: white only under the ring
            // (Tomer, 2026-12-15).
            iconName: session.paused || session.state === Playback.Ended ? "play" : "pause"
            tip: session.paused || session.state === Playback.Ended ? "Play" : "Pause"
            onClicked: session.togglePause()
        }
        DiscButton {
            id: tvForward
            objectName: "tvForward10"
            anchors.verticalCenter: parent.verticalCenter
            iconName: "forward10"
            tip: "Forward 10 seconds"
            onClicked: session.seekRelative(10)
        }
        LabelButton {
            id: tvTracks
            objectName: "tvTracksButton"
            anchors.verticalCenter: parent.verticalCenter
            iconName: "captions"
            text: "Audio & subtitles"
            active: controlBar.openPanel === "tracks"
            onClicked: controlBar.togglePanel("tracks")
        }
        LabelButton {
            id: tvChapters
            objectName: "tvChaptersButton"
            anchors.verticalCenter: parent.verticalCenter
            visible: controlBar.hasChapters
            iconName: "chapters"
            text: "Chapters"
            active: controlBar.openPanel === "chapters"
            onClicked: controlBar.togglePanel("chapters")
        }
        LabelButton {
            id: tvEpisodes
            objectName: "tvEpisodesButton"
            anchors.verticalCenter: parent.verticalCenter
            visible: controlBar.isSeries
            iconName: "episodes"
            text: "Episodes"
            active: controlBar.openPanel === "episodes"
            onClicked: controlBar.togglePanel("episodes")
        }
        DiscButton {
            id: tvGear
            objectName: "tvSettingsButton"
            anchors.verticalCenter: parent.verticalCenter
            iconName: "gear"
            tip: "Player settings"
            active: controlBar.openPanel === "settings" || controlBar.openPanel === "picture"
            onClicked: active ? controlBar.closePanel() : controlBar.togglePanel("settings")
        }
        DiscButton {
            id: tvVolume
            objectName: "tvVolume"
            anchors.verticalCenter: parent.verticalCenter
            iconName: controlBar.volumeIcon
            lit: controlBar.volumeBoosted
            tip: "Volume " + controlBar.shownVolume + "%"
            onClicked: controlBar.cycleVolume()
            VolumeCue { anchors.bottomMargin: Theme.s(10) }
        }
    }

    // --- A computer's bar, right -------------------------------------------------------

    Row {
        id: rightGroup
        visible: controlBar.desktop
        anchors { right: parent.right; rightMargin: Theme.s(12); verticalCenter: leftGroup.verticalCenter }
        spacing: Theme.s(4)

        // Episodes, just left of the speaker (Tomer, 2026-12-13).
        IconButton {
            id: episodesButton
            onPlayer: true
            objectName: "episodesButton"
            visible: controlBar.isSeries
            iconName: "episodes"
            tip: controlBar.openPanel === "episodes" ? "" : "Episodes"
            Accessible.name: "Episodes"
            active: controlBar.openPanel === "episodes"
            onClicked: controlBar.togglePanel("episodes")
        }
        // The speaker: 0 to 3 waves for the level, the accent colour above
        // 100%. A click opens the volume slider above it, the next closes it.
        IconButton {
            onPlayer: true
            id: speaker
            objectName: "volumeButton"
            readonly property real level: session.muted ? 0 : session.volume
            iconName: session.muted ? "muted"
                    : level <= 0 ? "volume0" : level <= 33 ? "volume1" : level <= 66 ? "volume2" : "volume3"
            iconColor: level > 100 ? Theme.accent : Theme.pText
            tip: ""
            active: controlBar.openPanel === "volume"
            Accessible.name: "Volume " + Math.round(session.volume) + "%" + (session.muted ? ", muted" : "")
            onClicked: controlBar.togglePanel("volume")
            WheelHandler { onWheel: event => controlBar.nudgeVolume(event.angleDelta.y) }
            VolumeCue {
                objectName: "volumeCue"
                visible: volumeCueTimer.running && controlBar.openPanel !== "volume" && controlBar.desktop
                anchors.bottomMargin: -Theme.s(4)
            }
        }
        IconButton {
            id: castButton
            onPlayer: true
            objectName: "castButton"
            visible: !!controlBar.castApi
            iconName: "cast"
            iconColor: controlBar.castApi && controlBar.castApi.active ? Theme.accent : Theme.pText
            tip: controlBar.openPanel === "cast" ? "" : qsTr("Cast")
            Accessible.name: qsTr("Cast")
            active: controlBar.openPanel === "cast"
            onClicked: controlBar.togglePanel("cast")
        }
        IconButton {
            onPlayer: true
            id: tracksButton
            objectName: "captionsButton"
            iconName: "captions"
            tip: controlBar.openPanel === "tracks" ? "" : "Audio and subtitles"
            Accessible.name: "Audio and Subtitles"
            active: controlBar.openPanel === "tracks"
            onClicked: controlBar.togglePanel("tracks")
        }
        IconButton {
            onPlayer: true
            id: gearButton
            objectName: "optionsButton"
            iconName: "gear"
            // More picture settings opens from the playback settings, in their place.
            readonly property bool open: controlBar.openPanel === "settings" || controlBar.openPanel === "picture"
            tip: open ? "" : "Playback settings"
            Accessible.name: "Playback Settings"
            active: open
            onClicked: open ? controlBar.closePanel() : controlBar.togglePanel("settings")
        }
        IconButton {
            id: fullScreenButton
            onPlayer: true
            iconName: controlBar.fullScreen ? "windowed" : "fullscreen"
            tip: controlBar.fullScreen ? "Exit full screen (F)" : "Full screen (F)"
            onClicked: controlBar.fullScreenRequested()
        }
    }

    // --- Cards, above the bar -----------------------------------------------------------

    // A phone's cards are sheets: down the right side, the full height,
    // when held sideways; up from the bottom, the full width, when upright.
    // The episodes come in from the left (mock-up 16).
    readonly property bool sheetUpright: phone && !!parent && parent.height > parent.width
    readonly property real sheetWidth: !parent ? Theme.s(365)
                                     : sheetUpright ? parent.width : Math.min(Theme.s(400), parent.width * 0.4)
    readonly property real sheetMaxHeight: !parent ? Theme.s(535)
                                         : sheetUpright ? parent.height - Math.max(sheetTop, parent.height * 0.25) : parent.height
    function sheetX(w, fromLeft) { return sheetUpright || fromLeft ? -bleedLeft : width + bleedRight - w }
    function sheetY(h) { return sheetUpright ? height + bleedBottom - h : -y }
    readonly property real panelBottom: (phone ? seek.y : tv ? tvButtons.y - Theme.s(10) : rightGroup.y) - Theme.s(8)
    readonly property real panelMaxHeight: phone ? Math.max(Theme.s(160), y + panelBottom - Theme.s(12))
                                                 : Math.max(Theme.s(160), (parent ? parent.height : 700) - height - Theme.s(70)
                                                            + (tv ? Theme.s(110) : 0))
    // The width of a computer's or a TV's card, and where it goes: over its
    // button on a computer (kept inside the window), at the right on a TV.
    readonly property real cardWidth: tv ? Theme.s(372) : Theme.s(342)
    function cardX(button, w) {
        if (tv) return width - w - Theme.s(28)
        const centre = button.mapToItem(controlBar, button.width / 2, 0).x
        return Math.max(Theme.s(12), Math.min(width - w - Theme.s(12), centre - w / 2))
    }
    // Every card but the volume's: a sheet on a phone, a card elsewhere.
    component Card: PlayerPanel {
        property Item button: null
        property bool fromLeft: false
        sheet: controlBar.phone
        closable: !controlBar.desktop
        onCloseRequested: controlBar.closePanel()
        width: controlBar.phone ? controlBar.sheetWidth : Math.min(controlBar.cardWidth, controlBar.width - Theme.s(24))
        maxHeight: controlBar.phone ? controlBar.sheetMaxHeight : controlBar.panelMaxHeight
        fillHeight: controlBar.phone && !controlBar.sheetUpright
        // (The button's place and the bar's width are read here so the card
        // follows them: cardX maps the button, which a binding cannot see.)
        x: controlBar.phone ? controlBar.sheetX(width, fromLeft)
         : button ? (button.x, button.parent ? button.parent.x : 0, controlBar.width, controlBar.cardX(button, width)) : Theme.s(12)
        y: controlBar.phone ? controlBar.sheetY(height) : controlBar.panelBottom - height
    }

    // Cast: the Chromecast devices on this network (CastDevices.qml).
    Card {
        id: castPanel
        objectName: "castPanel"
        visible: controlBar.openPanel === "cast"
        title: qsTr("Cast to")
        button: controlBar.phone ? phoneCastButton : castButton
        CastDevices {
            api: controlBar.castApi
            visible: castPanel.visible
            onDone: controlBar.closePanel()
        }
    }

    // Chapters: the file's names (or "Chapter N") with where each starts,
    // the one playing filled. A click goes there.
    Card {
        id: chaptersPanel
        objectName: "chaptersPanel"
        visible: controlBar.openPanel === "chapters"
        title: "Chapters"
        button: controlBar.tv ? tvChapters : controlBar.phone ? phoneChaptersButton : chaptersButton
        Repeater {
            model: chaptersPanel.visible ? controlBar.chapterList : []
            PanelRow {
                required property var modelData
                required property int index
                label: (index + 1) + ". " + (modelData.title || "Chapter " + (index + 1))
                value: Format.time(modelData.start)
                selected: index === session.currentChapter
                onClicked: { session.goToChapter(index); controlBar.closePanel() }
            }
        }
    }

    // Volume (a computer): a narrow card with the level and a slider to
    // 150%, the knob a dot in the accent; it catches at 100% (mock-up 13).
    Rectangle {
        id: volumePanel
        objectName: "volumePanel"
        visible: controlBar.openPanel === "volume" && controlBar.desktop
        width: Theme.s(54)
        height: Theme.s(186)
        x: Math.min(controlBar.width - width - Theme.s(4), rightGroup.x + speaker.x + speaker.width / 2 - width / 2)
        y: controlBar.panelBottom - height
        radius: Theme.s(14)
        color: Theme.pPanel
        border.color: Theme.fade(Theme.pText, 0.12)
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }
        WheelHandler { onWheel: event => controlBar.nudgeVolume(event.angleDelta.y) }

        Text {
            id: volumeValue
            textFormat: Text.PlainText
            anchors { top: parent.top; topMargin: Theme.s(11); horizontalCenter: parent.horizontalCenter }
            text: Math.round(volumeSlider.pressed ? volumeSlider.value : controlBar.shownVolume) + "%"
            color: Theme.pText
            font.pixelSize: Theme.s(12)
            font.weight: Font.DemiBold
        }
        Slider {
            id: volumeSlider
            objectName: "volumeSlider"
            orientation: Qt.Vertical
            anchors { top: volumeValue.bottom; topMargin: Theme.s(8); bottom: parent.bottom; bottomMargin: Theme.s(10); horizontalCenter: parent.horizontalCenter }
            width: Theme.s(30)
            // No padding of its own: the knob can go to either end, and the
            // line runs from the knob's middle at the top to its middle at
            // the bottom, so the knob is on the line's end at 0 and at 150%.
            padding: 0
            readonly property real knobSize: Theme.s(15)
            from: 0; to: session.maxVolume
            stepSize: 1
            value: session.muted ? 0 : session.volume
            focusPolicy: Qt.NoFocus
            onMoved: {
                session.volume = Math.abs(value - 100) < 3 ? 100 : value
                if (session.muted) session.muted = false
            }
            Accessible.name: "Player Volume"
            Accessible.description: Math.round(session.volume) + "%"
            background: Item {
                x: volumeSlider.leftPadding + volumeSlider.availableWidth / 2 - width / 2
                y: volumeSlider.topPadding + volumeSlider.knobSize / 2
                width: Theme.s(4)
                height: volumeSlider.availableHeight - volumeSlider.knobSize
                Rectangle { anchors.fill: parent; radius: Theme.s(2); color: Theme.pLine }
                Rectangle {
                    anchors.bottom: parent.bottom
                    width: parent.width
                    height: (1 - volumeSlider.visualPosition) * parent.height
                    radius: Theme.s(2)
                    color: Theme.accent
                }
            }
            handle: Knob {
                x: volumeSlider.leftPadding + volumeSlider.availableWidth / 2 - width / 2
                y: volumeSlider.topPadding + volumeSlider.visualPosition * (volumeSlider.availableHeight - height)
                width: volumeSlider.knobSize
                scale: volumeSlider.pressed ? 1.15 : 1
            }
        }
    }

    // Audio & subtitles: three tabs (Subtitles, Style, Audio). A track's
    // format is on its right ("SRT", "5.1 · E-AC-3"); the Timing row under
    // the list moves the subtitles, or on the Audio tab the sound, a tenth
    // of a second a click (Tomer, 2026-12-13: audio delay lives only here).
    Card {
        id: tracksPanel
        objectName: "tracksPanel"
        visible: controlBar.openPanel === "tracks"
        readonly property bool subtitles: controlBar.tracksTab === "subtitles"
        readonly property bool style: controlBar.tracksTab === "style"
        readonly property bool audio: controlBar.tracksTab === "audio"
        function setStyle(key, value) {
            const st = session.subtitleStyle
            st[key] = value
            session.subtitleStyle = st
        }
        title: "Audio & subtitles"
        button: controlBar.tv ? tvTracks : tracksButton

        Row {
            spacing: Theme.s(7)
            bottomPadding: Theme.s(8)
            leftPadding: Theme.s(4)
            // How subtitles look, between the subtitle and audio tracks.
            Repeater {
                model: ["subtitles", "style", "audio"]
                PlayerPill {
                    required property string modelData
                    objectName: modelData + "Tab"
                    text: modelData[0].toUpperCase() + modelData.slice(1)
                    selected: controlBar.tracksTab === modelData
                    onClicked: controlBar.tracksTab = modelData
                }
            }
        }
        Text {
            objectName: "pictureSubtitleTooBig"
            visible: controlBar.tracksTab === "subtitles" && session.pictureSubtitle
                     && typeof androidVideo !== "undefined" && androidVideo.pictureSubtitleHidden
            textFormat: Text.PlainText
            width: parent ? parent.width : implicitWidth
            leftPadding: Theme.s(10)
            rightPadding: Theme.s(10)
            bottomPadding: Theme.s(6)
            text: "This subtitle is a picture, which this device cannot draw on a 4K video. Pick a text one."
            color: Theme.pText
            opacity: 0.75
            font.pixelSize: Theme.smallSize
            wrapMode: Text.WordWrap
        }
        Text {
            objectName: "pictureSubtitleNote"
            visible: tracksPanel.style && session.pictureSubtitle
            textFormat: Text.PlainText
            width: parent ? parent.width : implicitWidth
            leftPadding: Theme.s(10)
            rightPadding: Theme.s(10)
            bottomPadding: Theme.s(6)
            text: "This subtitle is a picture: only its size, and White, change it."
            color: Theme.pText
            opacity: 0.75
            font.pixelSize: Theme.smallSize
            wrapMode: Text.WordWrap
        }
        BarChoices {
            key: "subSize"
            visible: tracksPanel.style
            label: "Size"
            options: Format.subtitleSizes
            current: Math.round(session.subtitleScale * 100) / 100
            onPicked: v => session.subtitleScale = v
        }
        BarChoices {
            key: "subColor"
            visible: tracksPanel.style
            label: "Color"
            options: Format.subtitleColors
            current: session.subtitleStyle.color.toUpperCase()
            onPicked: v => tracksPanel.setStyle("color", v)
        }
        BarChoices {
            key: "subOutline"
            visible: tracksPanel.style
            label: "Outline"
            enabled: !session.pictureSubtitle
            options: Format.subtitleOutlines
            current: session.subtitleStyle.outline
            onPicked: v => tracksPanel.setStyle("outline", v)
        }
        BarChoices {
            key: "subBackground"
            visible: tracksPanel.style
            label: "Background"
            enabled: !session.pictureSubtitle
            options: Format.subtitleBackgrounds
            current: session.subtitleStyle.background
            onPicked: v => tracksPanel.setStyle("background", v)
        }
        BarChoices {
            key: "subFont"
            visible: tracksPanel.style
            label: "Font"
            enabled: !session.pictureSubtitle
            options: [["", "Default"]].concat(Qt.fontFamilies().map(f => [f, f]))
            current: session.subtitleStyle.font
            onPicked: v => tracksPanel.setStyle("font", v)
        }
        PanelRow {
            visible: tracksPanel.subtitles
            label: "Off"
            selected: session.subtitleTrack < 0
            onClicked: session.setSubtitleTrack(-1)
        }
        Repeater {
            model: tracksPanel.visible && !tracksPanel.style ? (tracksPanel.subtitles ? session.subtitleTracks : session.audioTracks) : []
            PanelRow {
                required property var modelData
                label: modelData.name || modelData.label
                value: modelData.format || ""
                selected: modelData.selected
                onClicked: tracksPanel.subtitles ? session.setSubtitleTrack(modelData.id) : session.setAudioTrack(modelData.id)
            }
        }
        Muted {
            visible: tracksPanel.audio && session.audioTracks.length === 0
            leftPadding: Theme.s(10)
            text: "No audio tracks."
        }
        PanelRow {
            visible: !tracksPanel.style
            objectName: tracksPanel.subtitles ? "loadSubtitle" : "loadAudio"
            label: tracksPanel.subtitles ? "Load subtitle file…" : "Load audio track…"
            onClicked: {
                controlBar.closePanel()
                if (tracksPanel.subtitles) controlBar.subtitleFileRequested()
                else controlBar.audioFileRequested()
            }
        }

        footer: Item {
            id: timing
            readonly property bool forAudio: tracksPanel.audio
            visible: (tracksPanel.subtitles && session.capabilities.includes("SubtitleDelay"))
                     || (tracksPanel.audio && session.capabilities.includes("AudioDelay"))
            width: tracksPanel.width
            height: visible ? timingColumn.y + timingColumn.height : 0
            Rectangle { x: Theme.s(12); width: parent.width - Theme.s(24); height: 1; color: Theme.pDivider }
            Column {
            id: timingColumn
            x: Theme.s(16)
            y: Theme.s(9)
            spacing: Theme.s(8)
            Text {
                textFormat: Text.PlainText
                text: timing.forAudio ? "Audio Timing" : "Subtitle Timing"
                color: Theme.pText
                font.pixelSize: Theme.big ? Theme.s(15) : Theme.s(13)
                font.weight: Font.DemiBold
            }
            Row {
                id: timingRow
                spacing: Theme.s(8)
                readonly property real delay: timing.forAudio ? session.audioDelay : session.subtitleDelay
                function shift(by) {
                    const v = by === 0 ? 0 : Math.round((delay + by) * 10) / 10
                    if (timing.forAudio) session.audioDelay = v
                    else session.subtitleDelay = v
                }
                PlayerPill { objectName: "timingEarlier"; text: "Earlier"; onClicked: timingRow.shift(-0.1) }
                Text {
                    textFormat: Text.PlainText
                    objectName: timing.forAudio ? "audioDelayValue" : "subtitleDelayValue"
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.s(58)
                    horizontalAlignment: Text.AlignHCenter
                    text: (timingRow.delay > 0 ? "+" : timingRow.delay < 0 ? "−" : "")
                          + Math.abs(timingRow.delay).toFixed(1) + " s"
                    color: Theme.pText
                    font.pixelSize: Theme.big ? Theme.s(16) : Theme.s(14)
                    font.weight: Font.Bold
                }
                PlayerPill { objectName: "timingLater"; text: "Later"; onClicked: timingRow.shift(0.1) }
                PlayerPill { objectName: "timingReset"; text: "Reset"; enabled: timingRow.delay !== 0; onClicked: timingRow.shift(0) }
            }
            }
        }
    }

    // Playback settings (a phone and a TV: Player settings): Speed and
    // Picture each on one line at every size, then More picture settings,
    // the upscaler and the stats (mock-up 15). A computer adds a few rows
    // under them: the screenshot, the keyboard shortcuts and all settings.
    component CardLabel: Text {
        textFormat: Text.PlainText
        leftPadding: Theme.s(4)
        topPadding: Theme.s(4)
        bottomPadding: Theme.s(7)
        color: Theme.mix(Theme.pText, Theme.pPanel, 0.62)
        font.pixelSize: Theme.big ? Theme.s(14) : Theme.s(12)
    }
    // Choices side by side in equal shares of the card's width.
    component ChoiceLine: Row {
        id: line
        property var options: []    // [[value, label], ...]
        property var current
        property string itemName
        signal picked(var value)
        width: parent ? parent.width : Theme.s(300)
        spacing: Theme.s(6)
        Repeater {
            model: line.options
            PlayerPill {
                required property var modelData
                objectName: line.itemName
                width: (line.width - line.spacing * (line.options.length - 1)) / line.options.length
                leftPadding: Theme.s(4)
                rightPadding: Theme.s(4)
                fitText: true
                text: modelData[1]
                selected: line.current === modelData[0]
                onClicked: line.picked(modelData[0])
            }
        }
    }
    Card {
        id: settingsPanel
        objectName: "settingsPopup"
        visible: controlBar.openPanel === "settings"
        title: controlBar.desktop ? "Playback Settings" : "Player settings"
        button: controlBar.tv ? tvGear : gearButton

        CardLabel { text: "Speed" }
        ChoiceLine {
            itemName: "speedChip"
            options: [0.5, 0.75, 1, 1.25, 1.5, 2].map(v => [v, v + "×"])
            current: Math.round(session.speed * 100) / 100
            onPicked: v => session.speed = v
        }
        CardLabel { text: "Picture"; topPadding: Theme.s(10) }
        ChoiceLine {
            itemName: "fitChip"
            options: [["", "Original"], ["crop", "Crop to screen"], ["stretch", "Fit to screen"]]
            current: session.screenFit
            enabled: session.capabilities.includes("Crop")
            onPicked: v => session.setScreenFit(v)
        }
        Item { width: 1; height: Theme.s(8) }
        PanelRow {
            objectName: "pictureItem"
            label: "More picture settings"
            value: controlBar.pictureChanged ? "Changed  ›" : "›"
            onClicked: controlBar.togglePanel("picture")
        }
        BarChoices {
            key: "upscaler"
            label: "Upscaler"
            chevron: false
            visible: Theme.upscaling && session.upscalers.length > 1
            options: session.upscalers.map(name => [name, Format.upscalerLabel(name)])
            current: session.upscaler
            onPicked: v => session.upscaler = v
        }
        PanelRow {
            objectName: "diagnosticsItem"
            label: "Stats for nerds"
            value: controlBar.desktop ? "I" : ""   // no pad hints anywhere (Tomer, 2026-12-13)
            selected: controlBar.statsShown
            onClicked: controlBar.statsRequested()
        }
        // The video elsewhere: its link (a magnet for a torrent), or VLC
        // (Android: the apps that open videos). A TV has no clipboard to use.
        PanelRow {
            objectName: "copyLinkItem"
            visible: externalPlayer.link !== "" && !controlBar.tv
            label: controlBar.desktop ? "Copy Link" : "Copy link"
            onClicked: { controlBar.closePanel(); externalPlayer.copyLink() }
        }
        PanelRow {
            objectName: "openElsewhereItem"
            visible: externalPlayer.canOpen
            label: externalPlayer.openLabel
            value: controlBar.desktop ? "↗" : ""
            onClicked: { controlBar.closePanel(); externalPlayer.open() }
        }
        CardLine { visible: controlBar.desktop }
        PanelRow {
            visible: preferences.screenshots && controlBar.desktop
            label: "Take Screenshot"
            value: "S"
            enabled: session.capabilities.includes("Screenshot")
            onClicked: session.screenshot()
        }
        PanelRow {
            objectName: "shortcutsItem"
            visible: controlBar.desktop
            label: "Keyboard Shortcuts"
            onClicked: controlBar.togglePanel("shortcuts")
        }
        PanelRow {
            visible: controlBar.desktop
            label: "All Settings"
            value: "↗"
            onClicked: { controlBar.closePanel(); controlBar.settingsRequested() }
        }
    }

    // More picture settings: the shape (aspect ratio, crop), the upscaler's
    // aim, and brightness, contrast, saturation, gamma and hue, each -100 to
    // 100 with 0 as the video's own (mpv gets 40% of it: its 40 is the app's
    // 100, see MpvPlayer::kEqualizerScale). Keys 1 to 8 move the same values
    // (the sliders follow them). A double click on a slider puts it back to 0.
    readonly property bool pictureChanged: session.brightness !== 0 || session.contrast !== 0
                                           || session.saturation !== 0 || session.gamma !== 0 || session.hue !== 0
                                           || session.aspectRatio !== "" || session.crop !== ""
    component PictureSlider: Item {
        id: pictureRow
        required property string name
        required property string label
        required property int amount
        width: parent ? parent.width : Theme.s(300)
        height: Theme.big ? Theme.s(62) : Theme.s(56)
        // A TV: the ringed slider's row turns white (Theme.playerFocus).
        readonly property bool lit: Theme.playerFocus === pictureSlider
        Rectangle { anchors.fill: parent; radius: Theme.s(7); color: Theme.pText; visible: pictureRow.lit }
        Text {
            textFormat: Text.PlainText
            anchors { left: parent.left; leftMargin: Theme.s(10); top: parent.top; topMargin: Theme.s(6) }
            text: pictureRow.label
            color: pictureRow.lit ? Theme.pCanvas : Theme.pText
            font.pixelSize: Theme.big ? Theme.s(16) : Theme.s(14)
        }
        Text {
            textFormat: Text.PlainText
            anchors { right: parent.right; rightMargin: Theme.s(10); top: parent.top; topMargin: Theme.s(6) }
            text: (pictureRow.amount > 0 ? "+" : "") + pictureRow.amount
            color: pictureRow.lit ? Theme.pCanvas : pictureRow.amount !== 0 ? Theme.accent : Theme.pMuted
            font.pixelSize: Theme.big ? Theme.s(16) : Theme.s(14)
        }
        Slider {
            id: pictureSlider
            readonly property bool tvLook: Theme.tenFoot
            objectName: pictureRow.name + "Slider"
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: Theme.s(4); rightMargin: Theme.s(4) }
            height: Theme.s(28)
            from: -100; to: 100; stepSize: 1
            value: pictureRow.amount
            focusPolicy: Qt.NoFocus
            Accessible.name: pictureRow.label
            onMoved: session.setEqualizer(pictureRow.name, Math.round(value))
            // No padding, and the line runs from the knob's centre at -100
            // to its centre at +100: the line and the knob end together.
            padding: 0
            readonly property real knobSize: Theme.s(14)
            background: Item {
                x: pictureSlider.knobSize / 2
                y: pictureSlider.height / 2 - height / 2
                width: pictureSlider.width - pictureSlider.knobSize
                height: Theme.s(4)
                Rectangle { anchors.fill: parent; radius: Theme.s(2); color: pictureRow.lit ? Theme.mix(Theme.pCanvas, Theme.pText, 0.3) : Theme.pLine }
                // Filled from the middle (0) to the value, either way.
                Rectangle {
                    x: Math.min(parent.width / 2, pictureSlider.visualPosition * parent.width)
                    width: Math.abs(pictureSlider.visualPosition - 0.5) * parent.width
                    height: parent.height
                    radius: Theme.s(2)
                    color: Theme.accent
                }
                Rectangle { x: parent.width / 2 - width / 2; y: -Theme.s(4); width: Theme.s(2); height: Theme.s(12); color: pictureRow.lit ? Theme.pCanvas : Theme.pText; opacity: 0.6 }
            }
            handle: Knob {
                x: pictureSlider.visualPosition * (pictureSlider.width - pictureSlider.knobSize)
                y: pictureSlider.height / 2 - height / 2
                width: pictureSlider.knobSize
                scale: pictureSlider.pressed ? 1.15 : 1
            }
            TapHandler {
                acceptedButtons: Qt.LeftButton
                onDoubleTapped: session.setEqualizer(pictureRow.name, 0)
            }
        }
    }
    Card {
        id: picturePanel
        objectName: "picturePanel"
        visible: controlBar.openPanel === "picture"
        title: "More picture settings"
        canGoBack: true
        onBackRequested: controlBar.togglePanel("settings")
        button: controlBar.tv ? tvGear : gearButton

        BarChoices {
            key: "aspect"
            label: "Aspect Ratio"
            enabled: session.capabilities.includes("AspectRatio")
            options: session.aspectRatios.map(r => [r, r === "" ? "Automatic" : r])
                     .concat(session.aspectRatios.indexOf(session.aspectRatio) < 0 ? [[session.aspectRatio, session.aspectRatio]] : [])
            current: session.aspectRatio
            onPicked: v => session.setAspectRatio(v)
        }
        BarChoices {
            key: "crop"
            label: "Crop"
            enabled: session.capabilities.includes("Crop") && !controlBar.pictureFixed
            options: session.crops.map(r => [r, r === "" ? "None" : r])
            current: session.crop
            onPicked: v => session.setCrop(v)
        }
        BarChoices {
            key: "upscaleTo"
            label: "Upscale Resolution"
            visible: Theme.upscaling && session.upscalers.length > 1
            enabled: session.upscaler !== "off"
            options: Format.upscaleTargets
            current: session.upscaleHeight
            onPicked: v => session.upscaleHeight = v
        }
        CardLine {}
        Text {
            objectName: "pictureFixedNote"
            visible: controlBar.pictureFixed
            textFormat: Text.PlainText
            width: parent ? parent.width : implicitWidth
            leftPadding: Theme.s(10)
            rightPadding: Theme.s(10)
            bottomPadding: Theme.s(6)
            text: "This device shows a 4K video as it is. Crop and colours work up to 1080p."
            color: Theme.pText
            opacity: 0.75
            font.pixelSize: Theme.smallSize
            wrapMode: Text.WordWrap
        }
        Column {
            width: parent.width
            enabled: session.capabilities.includes("VideoEqualizer") && !controlBar.pictureFixed
            opacity: enabled ? 1 : 0.45
            PictureSlider { name: "brightness"; label: "Brightness"; amount: session.brightness }
            PictureSlider { name: "contrast"; label: "Contrast"; amount: session.contrast }
            PictureSlider { name: "saturation"; label: "Saturation"; amount: session.saturation }
            PictureSlider { name: "gamma"; label: "Gamma"; amount: session.gamma }
            PictureSlider { name: "hue"; label: "Hue"; amount: session.hue }
        }
        CardLine {}
        PanelRow {
            objectName: "resetPictureAdjustments"
            label: "Reset Picture"
            enabled: controlBar.pictureChanged
            onClicked: {
                if (session.capabilities.includes("AspectRatio")) session.setAspectRatio("")
                if (session.capabilities.includes("Crop")) session.setCrop("")
                if (session.capabilities.includes("VideoEqualizer")) session.resetEqualizer()
            }
        }
    }

    // The series' episodes (mock-up 16): a card over the Episodes button on
    // a computer, a sheet from the left on a phone and a TV.
    EpisodesPanel {
        id: episodes
        objectName: "episodesPanel"
        bar: controlBar
        closable: !controlBar.desktop
        onCloseRequested: controlBar.closePanel()
        visible: controlBar.openPanel === "episodes"
        sheet: !controlBar.desktop
        width: controlBar.desktop ? Math.min(controlBar.cardWidth + Theme.s(20), controlBar.width - Theme.s(24))
             : controlBar.phone ? controlBar.sheetWidth
             : Math.min(Theme.s(427), (controlBar.parent ? controlBar.parent.width : 1280) * 0.4)
        maxHeight: controlBar.desktop ? controlBar.panelMaxHeight
                 : controlBar.phone ? controlBar.sheetMaxHeight : (controlBar.parent ? controlBar.parent.height : 720)
        fillHeight: !controlBar.desktop && !controlBar.sheetUpright
        x: controlBar.desktop ? (episodesButton.x, rightGroup.x, controlBar.cardX(episodesButton, width))
         : controlBar.phone ? controlBar.sheetX(width, true) : -controlBar.bleedLeft
        y: controlBar.desktop ? controlBar.panelBottom - height
         : controlBar.phone ? controlBar.sheetY(height) : -controlBar.y
        onStreamPicked: controlBar.closePanel()
    }

    // --- A gamepad on the bar (InputRouter, docs/CONTROLLERS.md) -----------------
    // The player's controls never take the keyboard focus (Space must pause),
    // so the pad has its own cursor: `padItem`, drawn as a ring (a TV's
    // buttons turn white instead). D-pad left and right walk the bar's
    // buttons; with a card open, the D-pad walks the card's rows and A
    // presses the one with the ring.
    property Item padItem: null
    property QtObject router: null   // InputRouter (Main.qml sets it)
    // Buttons outside the bar the ring also reaches: the desktop's Back and
    // Close in the top corner and a phone's top row (Main.qml; Tomer,
    // 2026-12-14: the pad could not get to them). They come after the bar's
    // last button.
    property var cornerButtons: []
    readonly property Item padPanel: [chaptersPanel, tracksPanel, settingsPanel, picturePanel, episodes]
        .find(p => p.visible) || null
    // A card the ring opened gives the ring back to its button when it
    // closes, so B goes: card, ring, bar, video (as on a TV).
    property Item padReturn: null
    onOpenPanelChanged: {
        const back = openPanel === "" && padReturn && padReturn.visible ? padReturn : null
        padClear()
        padReturn = null
        if (back) padItem = back
    }
    // Where the ring is among a card's rows. A card's rows can be made
    // again under it (its list changed): the ring then comes back to the
    // same place instead of going away.
    property int padSlot: -1
    function padClear() { padSlot = -1; padItem = null }
    // A TV: the ringed control lights up white instead (Theme.playerFocus).
    Binding { target: Theme; property: "playerFocus"; value: controlBar.tv && controlBar.shown ? controlBar.padItem : null }
    function padSet(item) {
        padItem = item
        padSlot = item && padPanel ? padTargets(padPanel).indexOf(item) : -1
    }
    onPadItemChanged: if (!padItem && padSlot >= 0) Qt.callLater(padRestore)
    function padRestore() {
        if (padItem || padSlot < 0 || !padPanel) return
        const rows = padTargets(padPanel)
        if (rows.length > 0) padItem = rows[Math.min(padSlot, rows.length - 1)]
    }

    // In C++ (InputRouter::pressables): a walk over `children` here came
    // back with holes on CI's QML engine.
    function padTargets(root) {
        return router ? router.pressables(root) : []
    }
    function padRect(item) {
        const p = item.mapToItem(controlBar, 0, 0)
        return { x: p.x, y: p.y, w: item.width, h: item.height }
    }
    // The bar's buttons in their order (named, not found: a walk over a
    // Row's children came back with holes on CI's QML engine).
    readonly property var barButtons: tv ? [tvBack, tvPlay, tvForward, tvTracks, tvChapters, tvEpisodes, tvGear, tvVolume]
        : phone ? [phoneEpisodesButton, phoneChaptersButton, phoneNextButton, phoneVolumeButton]
        : [playButton, nextChapterButton, chaptersButton, episodesButton, speaker, tracksButton, gearButton, fullScreenButton]
    // The nearest target that way, its sideways offset counted three times.
    // Up and down, that offset is the gap between the two: a card's rows are
    // as wide as the card, so all of a row is under a tab above it, wherever
    // its middle is. The middles only choose between equals.
    // A press while the bar is still fading in (it counts as hidden until
    // its opacity leaves 0) lands once it shows.
    property string padPending: ""
    property Item padSeekReturn: null   // the button Up left for the time bar
    onVisibleChanged: if (visible && padPending !== "") { const way = padPending; padPending = ""; padMove(way) }
    function padMove(direction) {
        const root = padPanel
        if (!visible) { padPending = direction; return true }
        const targets = root ? padTargets(root)
                : barButtons.filter(b => b.visible && b.enabled && b.width > 0)
                  .concat(cornerButtons.filter(b => b && b.visible && b.enabled && b.width > 0))
        if (targets.length === 0) return false
        // A TV: Up from the bar's buttons stops on the time bar, where left
        // and right jump (padSlide); Down goes back to the same button
        // (Tomer, 2026-12-25; Settings › Misc can turn it off).
        if (!root && tv && preferences.upToSeekBar && seek.visible) {
            if (direction === "up" && barButtons.indexOf(padItem) >= 0) {
                padSeekReturn = padItem
                padSet(seek)
                return true
            }
            if (padItem === seek) {
                if (direction === "down") {
                    padSet(padSeekReturn && padSeekReturn.visible ? padSeekReturn
                           : targets.find(t => t.objectName === "tvPlayPause") || targets[0])
                    return true
                }
                targets.push(seek)
            }
        }
        if (!padItem || targets.indexOf(padItem) < 0) {
            padSet(root ? targets[0]
                    : targets.find(t => t.objectName === "playPause" || t.objectName === "tvPlayPause") || targets[0])
            padReveal()
            return true
        }
        // The corner's Back and Close sit far above the bar: right past the
        // bar's last button goes to Back, then Close; left from Back comes
        // back to the bar's last button.
        const corner = root ? [] : cornerButtons.filter(b => targets.indexOf(b) >= 0)
        const onCorner = corner.indexOf(padItem)
        if (onCorner >= 0 && (direction === "left" || direction === "right")) {
            const at = onCorner + (direction === "left" ? -1 : 1)
            if (at >= corner.length) return false
            const bar = targets.filter(t => corner.indexOf(t) < 0)
            padSet(at >= 0 ? corner[at] : bar.reduce((r, t) => padRect(t).x > padRect(r).x ? t : r, bar[0]))
            return true
        }
        const a = padRect(padItem), ax = a.x + a.w / 2, ay = a.y + a.h / 2
        let best = null, bestScore = Infinity
        for (let i = 0; i < targets.length; ++i) {
            const t = targets[i]
            if (t === padItem || (corner.indexOf(t) >= 0 && (direction === "left" || direction === "right"))) continue
            const b = padRect(t), bx = b.x + b.w / 2, by = b.y + b.h / 2
            let along, side
            if (direction === "left") { along = ax - bx; side = Math.abs(by - ay) }
            else if (direction === "right") { along = bx - ax; side = Math.abs(by - ay) }
            else {
                along = direction === "up" ? ay - by : by - ay
                side = Math.max(0, b.x - (a.x + a.w), a.x - (b.x + b.w)) + Math.abs(bx - ax) / 100
            }
            if (along <= 1) continue
            const score = along + side * 3
            if (score < bestScore) { bestScore = score; best = t }
        }
        if (!best && direction === "right" && corner.length > 0) best = corner[0]
        if (!best) return false
        padSet(best)
        padReveal()
        return true
    }
    // A row below a card's fold scrolls up into view.
    function padReveal() {
        for (let p = padItem ? padItem.parent : null; p && p !== controlBar; p = p.parent) {
            if (p instanceof Flickable) {
                const y = padItem.mapToItem(p.contentItem, 0, 0).y
                if (y < p.contentY) p.contentY = y
                else if (y + padItem.height > p.contentY + p.height)
                    p.contentY = Math.min(y + padItem.height - p.height, Math.max(0, p.contentHeight - p.height))
                return
            }
        }
    }
    // A on the ring: press the button, or for a slider nothing (left and
    // right move it). False when there is no ring.
    function padPress() {
        if (!padItem) return false
        if (padItem instanceof Slider) return true
        const pressed = padItem
        const before = openPanel
        if (pressed.checkable) pressed.toggle()
        pressed.clicked()
        if (openPanel !== "" && openPanel !== before) padReturn = pressed
        return true
    }
    // D-pad left and right on a slider move it a step.
    function padSlide(direction) {
        if (!(padItem instanceof Slider) || (direction !== "left" && direction !== "right")) return false
        if (padItem.orientation === Qt.Vertical) return false
        // The time bar: 10 seconds a press, as the remote does with the bar hidden.
        if (padItem === seek) {
            session.seekRelative(direction === "left" ? -10 : 10)
            return true
        }
        if (direction === "left") padItem.decrease(); else padItem.increase()
        padItem.moved()
        return true
    }
    // The ring sits on the ringed control itself, so it moves with it when a
    // card grows or slides (a tab switch), and takes its shape: a pill's
    // ring is a pill (Tomer, 2026-12-15).
    Rectangle {
        id: padRing
        objectName: "padRing"
        readonly property bool on: !!controlBar.padItem && controlBar.shown && controlBar.padItem.tvButton !== true
                                   && controlBar.padItem.tvLook !== true
        readonly property real shape: on && controlBar.padItem.background && controlBar.padItem.background.radius !== undefined
                                      ? controlBar.padItem.background.radius : -1
        parent: on ? controlBar.padItem : controlBar
        visible: on
        // Inside the control's own edge: a card's scrolling list clips
        // anything outside its rows (Tomer, 2026-12-15: cut-off rings).
        anchors.fill: parent
        radius: shape >= 0 ? Math.min(height / 2, shape) : Math.min(height / 2, Theme.s(10))
        color: "transparent"
        border.width: Theme.s(2)
        // On a picked (accent) pill the ring is light, so it still shows.
        border.color: on && controlBar.padItem.selected === true ? Theme.pText : Theme.accent
        z: 100
    }
}
