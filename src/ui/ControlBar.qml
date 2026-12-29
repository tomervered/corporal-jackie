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
    onShownChanged: if (!shown) { closePanel(); ring.clear() }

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
        return qsTr("Chapter %1").arg(c + 1) + (chapterList[c].title ? " · " + chapterList[c].title : "")
    }
    // The time shown: while the knob is dragged, where it would go.
    readonly property real shownTime: seek.pressed ? seek.value : session.position
    readonly property string playedTime: Format.time(shownTime)
    readonly property string remainingText: "−" + Format.time(Math.max(0, session.duration - shownTime))

    // --- Parts the bar uses more than once ---------------------------------------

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
            tip: stopped ? qsTr("Play (Space)") : qsTr("Pause (Space)")
            Accessible.name: stopped ? qsTr("Play") : qsTr("Pause")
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
            tip: episodeNext ? qsTr("Next Episode") : qsTr("Next Chapter")
            onClicked: episodeNext ? controlBar.openNextEpisode() : session.nextChapter()
        }
        IconButton {
            onPlayer: true
            id: chaptersButton
            objectName: "trackList"
            visible: controlBar.hasChapters
            iconName: "chapters"
            tip: controlBar.openPanel === "chapters" ? "" : qsTr("Chapters")
            Accessible.name: qsTr("Chapters")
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
                Accessible.name: qsTr("Played %1 of %2").arg(Format.time(session.position)).arg(Format.time(session.duration))
                PlainText {
                    id: playedText
                    text: controlBar.playedTime
                    color: Theme.pText
                    font.pixelSize: Theme.smallSize + 1
                }
                PlainText {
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
        PlainText {
            objectName: "tvPlayerTitle"
            width: parent.width
            text: controlBar.heading
            color: Theme.pText
            font.pixelSize: Theme.s(30)
            font.weight: Font.Bold
            elide: Text.ElideRight
        }
        PlainText {
            width: parent.width
            visible: text !== ""
            text: controlBar.subheading
            color: Theme.mix(Theme.pText, Theme.pPanel, 0.8)
            font.pixelSize: Theme.s(15)
            elide: Text.ElideRight
        }
    }

    // --- Seek ------------------------------------------------------------------------

    SeekBar {
        id: seek
        bar: controlBar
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
    }

    // A TV: the time left, under the right end of the seek bar.
    PlainText {
        id: tvRemaining
        visible: controlBar.tv
        anchors { right: seek.right; bottom: tvButtons.top; bottomMargin: Theme.s(14) }
        text: controlBar.remainingText
        color: Theme.mix(Theme.pText, Theme.pPanel, 0.8)
        font.pixelSize: Theme.s(15)
    }

    // --- A phone's times, at either end of the seek bar ----------------------------

    PlainText {
        id: phonePlayed
        objectName: "phonePlayed"
        visible: controlBar.phone
        anchors { left: parent.left; leftMargin: Theme.s(34); bottom: phoneButtons.top; bottomMargin: Theme.s(16) + controlBar.middleRoom }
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
    PlainText {
        id: phoneRemaining
        objectName: "phoneRemaining"
        visible: controlBar.phone
        anchors { right: parent.right; rightMargin: Theme.s(34); verticalCenter: phonePlayed.verticalCenter }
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
            PlainText {
                anchors.verticalCenter: parent.verticalCenter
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
                tip: qsTr("Episodes")
                active: controlBar.openPanel === "episodes"
                onClicked: controlBar.togglePanel("episodes")
            }
            // The film's or episode's own chapters (Tomer, 2026-12-15).
            DiscButton {
                id: phoneChaptersButton
                objectName: "phoneChapters"
                visible: controlBar.hasChapters
                iconName: "chapters"
                tip: qsTr("Chapters")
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
                tip: chapterNext ? qsTr("Next chapter") : qsTr("Next episode")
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
            tip: qsTr("Volume %1%").arg(controlBar.shownVolume)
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
            tip: qsTr("Back 10 seconds")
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
            tip: session.paused || session.state === Playback.Ended ? qsTr("Play") : qsTr("Pause")
            onClicked: session.togglePause()
        }
        DiscButton {
            id: tvForward
            objectName: "tvForward10"
            anchors.verticalCenter: parent.verticalCenter
            iconName: "forward10"
            tip: qsTr("Forward 10 seconds")
            onClicked: session.seekRelative(10)
        }
        LabelButton {
            id: tvTracks
            objectName: "tvTracksButton"
            anchors.verticalCenter: parent.verticalCenter
            iconName: "captions"
            text: qsTr("Audio & subtitles")
            active: controlBar.openPanel === "tracks"
            onClicked: controlBar.togglePanel("tracks")
        }
        LabelButton {
            id: tvChapters
            objectName: "tvChaptersButton"
            anchors.verticalCenter: parent.verticalCenter
            visible: controlBar.hasChapters
            iconName: "chapters"
            text: qsTr("Chapters")
            active: controlBar.openPanel === "chapters"
            onClicked: controlBar.togglePanel("chapters")
        }
        LabelButton {
            id: tvEpisodes
            objectName: "tvEpisodesButton"
            anchors.verticalCenter: parent.verticalCenter
            visible: controlBar.isSeries
            iconName: "episodes"
            text: qsTr("Episodes")
            active: controlBar.openPanel === "episodes"
            onClicked: controlBar.togglePanel("episodes")
        }
        DiscButton {
            id: tvGear
            objectName: "tvSettingsButton"
            anchors.verticalCenter: parent.verticalCenter
            iconName: "gear"
            tip: qsTr("Player settings")
            active: controlBar.openPanel === "settings" || controlBar.openPanel === "picture"
            onClicked: active ? controlBar.closePanel() : controlBar.togglePanel("settings")
        }
        DiscButton {
            id: tvVolume
            objectName: "tvVolume"
            anchors.verticalCenter: parent.verticalCenter
            iconName: controlBar.volumeIcon
            lit: controlBar.volumeBoosted
            tip: qsTr("Volume %1%").arg(controlBar.shownVolume)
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
            tip: controlBar.openPanel === "episodes" ? "" : qsTr("Episodes")
            Accessible.name: qsTr("Episodes")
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
            Accessible.name: (session.muted ? qsTr("Volume %1%, muted") : qsTr("Volume %1%")).arg(Math.round(session.volume))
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
            tip: controlBar.openPanel === "tracks" ? "" : qsTr("Audio and subtitles")
            Accessible.name: qsTr("Audio and Subtitles")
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
            tip: open ? "" : qsTr("Playback settings")
            Accessible.name: qsTr("Playback Settings")
            active: open
            onClicked: open ? controlBar.closePanel() : controlBar.togglePanel("settings")
        }
        IconButton {
            id: fullScreenButton
            onPlayer: true
            iconName: controlBar.fullScreen ? "windowed" : "fullscreen"
            tip: controlBar.fullScreen ? qsTr("Exit full screen (F)") : qsTr("Full screen (F)")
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

    // Cast: the Chromecast devices on this network (CastDevices.qml).
    PlayerCard {
        id: castPanel
        bar: controlBar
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
    PlayerCard {
        id: chaptersPanel
        bar: controlBar
        objectName: "chaptersPanel"
        visible: controlBar.openPanel === "chapters"
        title: qsTr("Chapters")
        button: controlBar.tv ? tvChapters : controlBar.phone ? phoneChaptersButton : chaptersButton
        Repeater {
            model: chaptersPanel.visible ? controlBar.chapterList : []
            PanelRow {
                required property var modelData
                required property int index
                label: (index + 1) + ". " + (modelData.title || qsTr("Chapter %1").arg(index + 1))
                value: Format.time(modelData.start)
                selected: index === session.currentChapter
                onClicked: { session.goToChapter(index); controlBar.closePanel() }
            }
        }
    }

    VolumeCard {
        bar: controlBar
        x: Math.min(controlBar.width - width - Theme.s(4), rightGroup.x + speaker.x + speaker.width / 2 - width / 2)
        y: controlBar.panelBottom - height
    }

    TracksCard {
        id: tracksPanel
        bar: controlBar
        button: controlBar.tv ? tvTracks : tracksButton
    }

    PlaybackSettingsCard {
        id: settingsPanel
        bar: controlBar
        button: controlBar.tv ? tvGear : gearButton
    }

    // Anything in More picture settings differs from the video's own.
    readonly property bool pictureChanged: session.brightness !== 0 || session.contrast !== 0
                                           || session.saturation !== 0 || session.gamma !== 0 || session.hue !== 0
                                           || session.aspectRatio !== "" || session.crop !== ""
    PictureCard {
        id: picturePanel
        bar: controlBar
        button: controlBar.tv ? tvGear : gearButton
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
    // `ring` (PlayerRing, in C++) is the pad's own cursor over what is listed
    // here; a TV's buttons turn white under it, elsewhere it is drawn below.
    readonly property Item padItem: ring.item
    // Buttons outside the bar the ring also reaches: the desktop's Back and
    // Close in the top corner and a phone's top row (Main.qml; Tomer,
    // 2026-12-14: the pad could not get to them).
    property var cornerButtons: []
    readonly property PlayerRing ring: PlayerRing {
        bar: controlBar
        cornerButtons: controlBar.cornerButtons
        buttons: controlBar.tv ? [tvBack, tvPlay, tvForward, tvTracks, tvChapters, tvEpisodes, tvGear, tvVolume]
               : controlBar.phone ? [phoneEpisodesButton, phoneChaptersButton, phoneNextButton, phoneVolumeButton]
               : [playButton, nextChapterButton, chaptersButton, episodesButton, speaker, tracksButton, gearButton, fullScreenButton]
        panel: [chaptersPanel, tracksPanel, settingsPanel, picturePanel, episodes].find(p => p.visible) || null
        openPanel: controlBar.openPanel
        seekBar: seek
        stopsOnSeekBar: controlBar.tv && preferences.upToSeekBar
        onJumpWanted: seconds => session.seekRelative(seconds)
    }
    // A TV: the ringed control lights up white instead (Theme.playerFocus).
    Binding { target: Theme; property: "playerFocus"; value: controlBar.tv && controlBar.shown ? controlBar.padItem : null }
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
