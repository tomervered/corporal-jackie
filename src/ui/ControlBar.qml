import QtQuick
import QtQuick.Controls.Basic
import CorporalJackie.Player   // VideoSurface, Session and the Playback enums, from C++
import "Format.js" as Format

// The bar under the video, one row on a fade: play, next chapter, the time,
// seek (with chapter breaks and the A-B range), then chapters, the speaker,
// audio and subtitles, episodes (for a series), playback settings and full
// screen. Back and Close sit at the top right (Main.qml).
//
// Chapters, the speaker, CC and the gear each open a panel above the bar.
// One is open at a time: a click on the same button closes it, a click on
// another switches. Every icon has a tooltip and a screen-reader name.
Item {
    id: controlBar
    property bool shown: true
    // How far the last jump in the video went ("+0:05"); set by Main.
    property string jumpCue: ""
    property bool fullScreen: false
    property bool statsShown: false
    // A phone (Main.phoneLayout): the seek bar on a line of its own above
    // the icons, no text, no speaker (phones have volume keys) and no full
    // screen (the player is always full screen); Rotate instead. Play and
    // the 10 s jumps are big in the middle of the picture (Main.qml).
    property bool phone: false
    // "", "chapters", "volume", "tracks", "settings", "picture" or "shortcuts".
    property string openPanel: ""
    // The playback setting showing its choices, or "".
    property string openChoice: ""
    property string tracksTab: "subtitles"
    // The pointer is on the bar or a panel is open: keep it showing.
    readonly property bool inUse: barHover.hovered || seek.pressed || openPanel !== ""
    signal subtitleFileRequested()
    signal audioFileRequested()
    signal settingsRequested()
    signal statsRequested()
    // A key press changed the volume with the slider closed, or the video jumped:
    // the window shows the bar for a moment so the cue can be seen.
    signal cueShown()
    signal fullScreenRequested()
    signal episodesRequested()
    signal rotateRequested()

    function togglePanel(name) {
        openPanel = openPanel === name ? "" : name
        openChoice = ""
    }
    function closePanel() { openPanel = ""; openChoice = "" }
    onShownChanged: if (!shown) { closePanel(); padClear() }

    // One wheel notch over the speaker or its slider: 5%.
    function nudgeVolume(delta) {
        if (delta === 0) return
        session.volume = Math.max(0, Math.min(session.maxVolume, Math.round(session.volume + (delta > 0 ? 5 : -5))))
        if (session.muted) session.muted = false
    }

    // The volume above the speaker, for a second after it changes while the
    // slider is closed (the Up and Down keys, the wheel).
    property real lastVolume: -1
    Connections {
        target: session
        function onVolumeChanged() {
            const v = Math.round(session.muted ? 0 : session.volume)
            if (controlBar.lastVolume >= 0 && v !== controlBar.lastVolume && controlBar.openPanel !== "volume") {
                volumeCueTimer.restart()
                controlBar.cueShown()
            }
            controlBar.lastVolume = v
        }
    }
    Timer { id: volumeCueTimer; interval: 1200 }

    height: phone ? Theme.s(112) : Theme.s(84)
    opacity: shown ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: 200 } }
    HoverHandler { id: barHover }

    // How far the fade reaches past the bar's sides: a phone keeps its
    // buttons clear of the camera cut-out, but the fade runs to the edges.
    property real bleedLeft: 0
    property real bleedRight: 0
    property real bleedBottom: 0
    // The fade that keeps the icons readable over a bright picture. It runs
    // 1 px past the bottom: at 175 % a 1440 px screen is 822.86 logical px,
    // the window's 822 leave the last pixel row undrawn, and with the video
    // in its own window below (docs/NATIVE_VIDEO.md) that row showed the
    // plain picture under the bar.
    Rectangle {
        visible: !controlBar.phone   // a phone dims the whole picture instead (Main.qml)
        anchors { fill: parent; leftMargin: -controlBar.bleedLeft; rightMargin: -controlBar.bleedRight; bottomMargin: -1 }
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(Theme.pPanel.r, Theme.pPanel.g, Theme.pPanel.b, 0) }
            GradientStop { position: 0.7; color: Qt.rgba(Theme.pPanel.r, Theme.pPanel.g, Theme.pPanel.b, Theme.haloStrength) }
            GradientStop { position: 1; color: Qt.rgba(Theme.pPanel.r, Theme.pPanel.g, Theme.pPanel.b, Theme.haloStrength) }
        }
    }
    // Clicks on the bar stay here (they would pause the video below).
    MouseArea { anchors.fill: parent; enabled: controlBar.shown; acceptedButtons: Qt.AllButtons }

    Row {
        id: leftGroup
        anchors { left: parent.left; leftMargin: Theme.s(14); bottom: parent.bottom; bottomMargin: Theme.s(10) }
        height: Theme.s(40)   // also when a phone shows none of its buttons: the right icons line up on it
        spacing: Theme.s(2)
        IconButton {
            id: phoneEpisodesButton
            onPlayer: true
            objectName: "phoneEpisodes"
            visible: controlBar.phone && browser.playingEpisodes.length > 0
            iconName: "episodes"
            tip: "Episodes"
            onClicked: { controlBar.closePanel(); controlBar.episodesRequested() }
        }
        IconButton {
            id: playButton
            onPlayer: true
            objectName: "playPause"
            visible: !controlBar.phone
            iconName: session.paused || session.state === Playback.Ended ? "play" : "pause"
            tip: session.paused || session.state === Playback.Ended ? "Play (Space)" : "Pause (Space)"
            Accessible.name: session.paused || session.state === Playback.Ended ? "Play" : "Pause"
            onClicked: session.togglePause()
        }
        // The video's next chapter (a song in a concert, a scene in a film).
        IconButton {
            id: nextChapterButton
            onPlayer: true
            objectName: "nextTrack"
            visible: session.chapters.length > 1
            enabled: session.currentChapter < session.chapters.length - 1
            iconName: "next"
            iconSize: Theme.s(18)
            tip: "Next Chapter"
            onClicked: session.nextChapter()
        }
        IconButton {
            onPlayer: true
            id: chaptersButton
            objectName: "trackList"
            visible: session.chapters.length > 1
            iconName: "chapters"
            tip: controlBar.openPanel === "chapters" ? "" : "Chapters"
            Accessible.name: "Chapters"
            active: controlBar.openPanel === "chapters"
            onClicked: controlBar.togglePanel("chapters")
        }
        // Where it is, bright; how long it is, muted. A jump shows its size
        // above it ("+0:05"), the way a key press on the volume shows above the speaker.
        Item {
            visible: !controlBar.phone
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
                    text: Format.time(seek.pressed ? seek.value : session.position)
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
            Toast {
                objectName: "jumpCue"
                visible: controlBar.jumpCue !== ""
                // Centered over the time played.
                x: timeRow.leftPadding + playedText.width / 2 - width / 2
                anchors { bottom: parent.top; bottomMargin: Theme.s(2) }
                text: controlBar.jumpCue
                fontSize: Theme.s(15)
                bold: true
            }
        }
    }

    // --- Seek ------------------------------------------------------------------------

    Slider {
        id: seek
        objectName: "seekBar"
        anchors {
            left: controlBar.phone ? phonePlayed.right : leftGroup.right
            right: controlBar.phone ? phoneTotal.left : rightGroup.left
            leftMargin: controlBar.phone ? Theme.s(10) : Theme.s(14)
            rightMargin: controlBar.phone ? Theme.s(10) : Theme.s(8)
            verticalCenter: controlBar.phone ? phonePlayed.verticalCenter : leftGroup.verticalCenter
        }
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
            // session.chapters builds the whole list on every read, so read it once.
            const list = session.chapters
            let found = -1
            for (let i = 0; i < list.length; ++i)
                if (list[i].start <= t) found = i
            return found
        }
        readonly property real hoverTime: seekHover.hovered
            ? Math.max(0, Math.min(1, (seekHover.point.position.x - leftPadding) / availableWidth)) * to : 0

        background: Item {
            x: seek.leftPadding
            y: seek.topPadding + seek.availableHeight / 2 - height / 2
            width: seek.availableWidth
            height: seekHover.hovered || seek.pressed ? Theme.s(5) : Theme.s(4)
            Behavior on height { NumberAnimation { duration: 100 } }
            Rectangle { anchors.fill: parent; radius: height / 2; color: Theme.pLine }
            Rectangle {
                width: seek.visualPosition * parent.width
                height: parent.height
                radius: height / 2
                color: Theme.accent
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
            // Chapter starts: small breaks in the track.
            Repeater {
                model: session.duration > 0 ? session.chapters : []
                Rectangle {
                    required property var modelData
                    visible: modelData.start > 0
                    x: (modelData.start / session.duration) * parent.width - 1
                    y: -1
                    width: Theme.s(2)
                    height: parent.height + Theme.s(2)
                    color: Theme.pCanvas
                }
            }
        }
        handle: Rectangle {
            x: seek.leftPadding + seek.visualPosition * seek.availableWidth - width / 2
            y: seek.topPadding + seek.availableHeight / 2 - height / 2
            width: seekHover.hovered || seek.pressed ? Theme.s(14) : Theme.s(11)
            height: width
            radius: width / 2
            color: Theme.accent
            border.color: "#80000000"
            border.width: 1
            Behavior on width { NumberAnimation { duration: 100 } }
        }
        // The time (and chapter) under the pointer.
        Rectangle {
            visible: seekHover.hovered && session.duration > 0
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
                    const c = i >= 0 ? session.chapters[i] : null
                    return Format.time(seek.hoverTime) + (c ? "  ·  " + (c.title || "Chapter " + (i + 1)) : "")
                }
                color: Theme.pText
                font.pixelSize: Theme.s(12)
            }
        }
    }

    // A phone's times, at either end of the seek bar.
    Text {
        id: phonePlayed
        objectName: "phonePlayed"
        visible: controlBar.phone
        anchors { left: parent.left; leftMargin: Theme.s(18); bottom: leftGroup.top; bottomMargin: Theme.s(10) }
        textFormat: Text.PlainText
        text: Format.time(seek.pressed ? seek.value : session.position)
        color: Theme.pText
        font.pixelSize: Theme.smallSize + 1
    }
    Text {
        id: phoneTotal
        visible: controlBar.phone
        anchors { right: parent.right; rightMargin: Theme.s(18); verticalCenter: phonePlayed.verticalCenter }
        textFormat: Text.PlainText
        text: Format.time(session.duration)
        color: Theme.pMuted
        font.pixelSize: Theme.smallSize + 1
    }

    // --- Right-hand icons ----------------------------------------------------------

    Row {
        id: rightGroup
        anchors { right: parent.right; rightMargin: Theme.s(12); verticalCenter: leftGroup.verticalCenter }
        spacing: 0
        // A phone has subtitles, settings and Rotate in its top row (Main.qml).
        visible: !controlBar.phone

        IconButton {
            id: episodesButton

            onPlayer: true
            objectName: "episodesButton"
            visible: browser.playingEpisodes.length > 0
            iconName: "episodes"
            tip: "Episodes"
            onClicked: { controlBar.closePanel(); controlBar.episodesRequested() }
        }
        // The speaker: 0 to 3 waves for the level, the accent colour above
        // 100%. A click opens the volume slider above it, the next closes it.
        IconButton {
            onPlayer: true
            id: speaker
            objectName: "volumeButton"
            visible: !controlBar.phone
            readonly property real level: session.muted ? 0 : session.volume
            iconName: session.muted ? "muted"
                    : level <= 0 ? "volume0" : level <= 33 ? "volume1" : level <= 66 ? "volume2" : "volume3"
            iconColor: level > 100 ? Theme.accent : Theme.pText
            tip: ""
            Accessible.name: "Volume " + Math.round(session.volume) + "%" + (session.muted ? ", muted" : "")
            onClicked: controlBar.togglePanel("volume")
            WheelHandler { onWheel: event => controlBar.nudgeVolume(event.angleDelta.y) }
            Toast {
                objectName: "volumeCue"
                visible: volumeCueTimer.running && controlBar.openPanel !== "volume"
                anchors { bottom: parent.top; bottomMargin: -Theme.s(4); horizontalCenter: parent.horizontalCenter }
                text: (session.muted ? 0 : Math.round(session.volume)) + "%"
                fontSize: Theme.s(15)
                bold: true
            }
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
            // The picture panel opens from the playback settings, in their place.
            readonly property bool open: controlBar.openPanel === "settings" || controlBar.openPanel === "picture"
            tip: open ? "" : "Playback settings"
            Accessible.name: "Playback Settings"
            active: open
            onClicked: open ? controlBar.closePanel() : controlBar.togglePanel("settings")
        }
        IconButton {
            id: fullScreenButton
            onPlayer: true
            visible: !controlBar.phone
            iconName: controlBar.fullScreen ? "windowed" : "fullscreen"
            tip: controlBar.fullScreen ? "Exit full screen (F)" : "Full screen (F)"
            onClicked: controlBar.fullScreenRequested()
        }
    }

    // --- Panels, above the bar -------------------------------------------------------

    // A phone's panels are sheets: down the right side, the full height,
    // when held sideways; up from the bottom, the full width, when upright.
    readonly property bool sheetUpright: phone && !!parent && parent.height > parent.width
    readonly property real sheetWidth: !parent ? Theme.s(365)
                                     : sheetUpright ? parent.width : Math.min(Theme.s(400), parent.width * 0.55)
    readonly property real sheetMaxHeight: !parent ? Theme.s(535) : sheetUpright ? parent.height * 0.75 : parent.height
    function sheetX(w) { return sheetUpright ? -bleedLeft : width + bleedRight - w }
    function sheetY(h) { return sheetUpright ? height + bleedBottom - h : -y }
    readonly property real panelBottom: (phone ? seek.y : rightGroup.y) - Theme.s(8)
    // A phone: from the top of the screen down to the seek bar (the corner
    // buttons and the big middle buttons hide while a panel is open).
    readonly property real panelMaxHeight: phone ? Math.max(Theme.s(160), y + panelBottom - Theme.s(12))
                                                 : Math.max(Theme.s(160), (parent ? parent.height : 700) - height - Theme.s(70))

    // Chapters: the file's names (or "Chapter N"), where each starts, and
    // the one playing filled. A click goes there.
    PlayerPanel {
        id: chaptersPanel
        objectName: "chaptersPanel"
        visible: controlBar.openPanel === "chapters"
        title: "Chapters"
        width: Math.min(Theme.s(340), controlBar.width - Theme.s(24))
        maxHeight: controlBar.panelMaxHeight
        x: Math.max(Theme.s(12), Math.min(controlBar.width - width - Theme.s(12), leftGroup.x + chaptersButton.x + chaptersButton.width / 2 - width / 2))
        y: controlBar.panelBottom - height
        Repeater {
            model: chaptersPanel.visible ? session.chapters : []
            PanelRow {
                required property var modelData
                required property int index
                label: modelData.title || "Chapter " + (index + 1)
                value: Format.time(modelData.start)
                selected: index === session.currentChapter
                tickSpace: true
                onClicked: { session.goToChapter(index); controlBar.closePanel() }
            }
        }
    }

    // Volume: a vertical slider to 150%, with a mark and a small catch at 100%.
    Rectangle {
        id: volumePanel
        objectName: "volumePanel"
        visible: controlBar.openPanel === "volume"
        width: Theme.s(64)
        height: Theme.s(232)
        x: Math.min(controlBar.width - width - Theme.s(4), rightGroup.x + speaker.x + speaker.width / 2 - width / 2)
        y: controlBar.panelBottom - height
        radius: Theme.s(12)
        color: Theme.pPanel
        border.color: Qt.rgba(Theme.pText.r, Theme.pText.g, Theme.pText.b, 0.17)
        MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }
        WheelHandler { onWheel: event => controlBar.nudgeVolume(event.angleDelta.y) }

        Text {
            id: volumeValue
            textFormat: Text.PlainText
            anchors { top: parent.top; topMargin: Theme.s(12); horizontalCenter: parent.horizontalCenter }
            text: Math.round(volumeSlider.pressed ? volumeSlider.value : session.volume) + "%"
            color: session.volume > 100 ? Theme.accent : Theme.pText
            font.pixelSize: Theme.bodySize
            font.weight: Font.DemiBold
        }
        Slider {
            id: volumeSlider
            objectName: "volumeSlider"
            orientation: Qt.Vertical
            anchors { top: volumeValue.bottom; topMargin: Theme.s(8); bottom: muteToggle.top; bottomMargin: Theme.s(4); horizontalCenter: parent.horizontalCenter }
            width: Theme.s(30)
            // No padding of its own: the slider fills the room between the
            // number and the speaker, and the knob can go to either end of
            // it (the knob sat about 10 px below the number at 150%).
            padding: 0
            // The line runs from the middle of the knob at the top to its
            // middle at the bottom, so the knob is on the line's end at 0
            // and at 150%, and the 100 mark is at 100.
            readonly property real knobSize: Theme.s(14)
            from: 0; to: session.maxVolume
            stepSize: 1
            value: session.volume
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
                    color: session.muted ? Theme.pMuted : Theme.accent
                }
                Rectangle {
                    y: (1 - 100 / volumeSlider.to) * parent.height - height / 2
                    x: -Theme.s(4)
                    width: Theme.s(12)
                    height: Theme.s(2)
                    color: Theme.pText
                    opacity: 0.7
                }
                Text {
                    textFormat: Text.PlainText
                    x: Theme.s(12)
                    y: (1 - 100 / volumeSlider.to) * parent.height - height / 2
                    text: "100"
                    color: Theme.pMuted
                    font.pixelSize: Theme.s(10)
                }
            }
            handle: Rectangle {
                x: volumeSlider.leftPadding + volumeSlider.availableWidth / 2 - width / 2
                y: volumeSlider.topPadding + volumeSlider.visualPosition * (volumeSlider.availableHeight - height)
                width: volumeSlider.knobSize
                height: width
                radius: width / 2
                color: Theme.pText
                border.color: "#80000000"
                scale: volumeSlider.pressed ? 1.15 : 1
            }
        }
        IconButton {
            onPlayer: true
            id: muteToggle
            objectName: "muteButton"
            anchors { bottom: parent.bottom; bottomMargin: Theme.s(6); horizontalCenter: parent.horizontalCenter }
            width: Theme.s(36); height: Theme.s(36)
            iconSize: Theme.s(18)
            iconName: session.muted ? "muted" : "volume0"
            active: session.muted
            tip: session.muted ? "Unmute (M)" : "Mute (M)"
            onClicked: session.muted = !session.muted
        }
    }

    // Audio and subtitles: two tabs of tracks, each with its language and
    // where it comes from, a way to add a file, and the subtitle timing.
    component SmallButton: AbstractButton {
        id: small
        focusPolicy: Qt.NoFocus
        implicitHeight: Theme.s(30)
        leftPadding: Theme.s(10)
        rightPadding: Theme.s(10)
        hoverEnabled: true
        Accessible.name: text
        contentItem: Text {
            textFormat: Text.PlainText
            text: small.text
            color: Theme.pText
            font.pixelSize: Theme.s(13)
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            opacity: small.enabled ? 1 : 0.45
        }
        background: Rectangle {
            radius: Theme.s(7)
            color: small.checked ? Theme.pRaised : small.down ? Theme.pPressed : small.hovered ? Theme.pHover : "transparent"
            border.color: small.checked ? Theme.accent : Theme.pLine
        }
    }
    PlayerPanel {
        id: tracksPanel
        objectName: "tracksPanel"
        visible: controlBar.openPanel === "tracks"
        readonly property bool subtitles: controlBar.tracksTab === "subtitles"
        readonly property bool style: controlBar.tracksTab === "style"
        function setStyle(key, value) {
            const st = session.subtitleStyle
            st[key] = value
            session.subtitleStyle = st
        }
        title: "Audio & subtitles"
        width: controlBar.phone ? controlBar.sheetWidth : Math.min(Theme.s(365), controlBar.width - Theme.s(24))
        maxHeight: controlBar.phone ? controlBar.sheetMaxHeight : controlBar.panelMaxHeight
        fillHeight: controlBar.phone && !controlBar.sheetUpright
        sheet: controlBar.phone
        x: controlBar.phone ? controlBar.sheetX(width) : Math.max(Theme.s(12), Math.min(controlBar.width - width - Theme.s(12), rightGroup.x + tracksButton.x + tracksButton.width / 2 - width / 2))
        y: controlBar.phone ? controlBar.sheetY(height) : controlBar.panelBottom - height

        Row {
            spacing: Theme.s(7)
            bottomPadding: Theme.s(8)
            leftPadding: Theme.s(7)
            SmallButton {
                objectName: "subtitlesTab"
                text: "Subtitles"
                checked: tracksPanel.subtitles
                onClicked: controlBar.tracksTab = "subtitles"
            }
            // How subtitles look, between the subtitle and audio tracks.
            SmallButton {
                objectName: "styleTab"
                text: "Style"
                checked: tracksPanel.style
                onClicked: controlBar.tracksTab = "style"
            }
            SmallButton {
                objectName: "audioTab"
                text: "Audio"
                checked: controlBar.tracksTab === "audio"
                onClicked: controlBar.tracksTab = "audio"
            }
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
        PanelChoices {
            key: "subSize"
            visible: tracksPanel.style
            open: controlBar.openChoice === "subSize"
            onToggled: controlBar.openChoice = open ? "" : "subSize"
            label: "Size"
            options: Format.subtitleSizes
            current: Math.round(session.subtitleScale * 100) / 100
            onPicked: v => session.subtitleScale = v
        }
        PanelChoices {
            key: "subColor"
            visible: tracksPanel.style
            open: controlBar.openChoice === "subColor"
            onToggled: controlBar.openChoice = open ? "" : "subColor"
            label: "Color"
            options: Format.subtitleColors
            current: session.subtitleStyle.color.toUpperCase()
            onPicked: v => tracksPanel.setStyle("color", v)
        }
        PanelChoices {
            key: "subOutline"
            visible: tracksPanel.style
            open: controlBar.openChoice === "subOutline"
            onToggled: controlBar.openChoice = open ? "" : "subOutline"
            label: "Outline"
            enabled: !session.pictureSubtitle
            options: Format.subtitleOutlines
            current: session.subtitleStyle.outline
            onPicked: v => tracksPanel.setStyle("outline", v)
        }
        PanelChoices {
            key: "subBackground"
            visible: tracksPanel.style
            open: controlBar.openChoice === "subBackground"
            onToggled: controlBar.openChoice = open ? "" : "subBackground"
            label: "Background"
            enabled: !session.pictureSubtitle
            options: Format.subtitleBackgrounds
            current: session.subtitleStyle.background
            onPicked: v => tracksPanel.setStyle("background", v)
        }
        PanelChoices {
            key: "subFont"
            visible: tracksPanel.style
            open: controlBar.openChoice === "subFont"
            onToggled: controlBar.openChoice = open ? "" : "subFont"
            label: "Font"
            enabled: !session.pictureSubtitle
            options: [["", "Default"]].concat(Qt.fontFamilies().map(f => [f, f]))
            current: session.subtitleStyle.font
            onPicked: v => tracksPanel.setStyle("font", v)
        }
        PanelRow {
            visible: tracksPanel.subtitles
            label: "Off"
            detail: "Hide Subtitles"
            selected: session.subtitleTrack < 0
            onClicked: session.setSubtitleTrack(-1)
        }
        Repeater {
            model: tracksPanel.visible && !tracksPanel.style ? (tracksPanel.subtitles ? session.subtitleTracks : session.audioTracks) : []
            PanelRow {
                required property var modelData
                label: modelData.name || modelData.label
                detail: modelData.detail || ""
                selected: modelData.selected
                onClicked: tracksPanel.subtitles ? session.setSubtitleTrack(modelData.id) : session.setAudioTrack(modelData.id)
            }
        }
        Muted {
            visible: controlBar.tracksTab === "audio" && session.audioTracks.length === 0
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

        footer: Column {
            visible: tracksPanel.subtitles && session.supports("SubtitleDelay")
            height: visible ? implicitHeight : 0
            width: tracksPanel.width
            spacing: Theme.s(6)
            leftPadding: Theme.s(14)
            Rectangle { width: parent.width - Theme.s(28); height: 1; color: Theme.pDivider }
            Text {
                textFormat: Text.PlainText
                topPadding: Theme.s(4)
                text: "Subtitle Timing"
                color: Theme.pText
                font.pixelSize: Theme.s(13)
                font.weight: Font.DemiBold
            }
            Row {
                spacing: Theme.s(7)
                SmallButton { text: "Earlier"; onClicked: session.subtitleDelay = Math.round((session.subtitleDelay - 0.1) * 10) / 10 }
                Text {
                    textFormat: Text.PlainText
                    objectName: "subtitleDelayValue"
                    anchors.verticalCenter: parent.verticalCenter
                    width: Theme.s(56)
                    horizontalAlignment: Text.AlignHCenter
                    text: (session.subtitleDelay > 0 ? "+" : session.subtitleDelay < 0 ? "−" : "")
                          + Math.abs(session.subtitleDelay).toFixed(1) + " s"
                    color: Theme.pText
                    font.pixelSize: Theme.s(13)
                }
                SmallButton { text: "Later"; onClicked: session.subtitleDelay = Math.round((session.subtitleDelay + 0.1) * 10) / 10 }
                SmallButton { text: "Reset"; enabled: session.subtitleDelay !== 0; onClicked: session.subtitleDelay = 0 }
            }
        }
    }

    // A phone's playback settings: the common choices as big chips, the
    // rest one tap away (More settings is the desktop's list).
    component SheetLabel: Text {
        textFormat: Text.PlainText
        leftPadding: Theme.s(10)
        topPadding: Theme.s(10)
        bottomPadding: Theme.s(6)
        color: Theme.pMuted
        font.pixelSize: Theme.s(12)
        font.letterSpacing: 0.6
        font.capitalization: Font.AllUppercase
    }

    PlayerPanel {
        id: phoneSettings
        objectName: "phoneSettings"
        visible: controlBar.phone && controlBar.openPanel === "settings"
        title: "Playback settings"
        sheet: true
        width: controlBar.sheetWidth
        maxHeight: controlBar.sheetMaxHeight
        fillHeight: !controlBar.sheetUpright
        x: controlBar.sheetX(width)
        y: controlBar.sheetY(height)

        SheetLabel { text: "Speed" }
        Flow {
            width: parent.width
            leftPadding: Theme.s(10)
            spacing: Theme.s(6)
            Repeater {
                model: [0.5, 0.75, 1, 1.25, 1.5, 2]
                Chip {
                    onPlayer: true
                    required property real modelData
                    objectName: "speedChip"
                    text: modelData + "×"
                    selected: Math.abs(session.speed - modelData) < 0.001
                    onClicked: session.speed = modelData
                }
            }
        }
        SheetLabel { text: "Picture" }
        Flow {
            width: parent.width
            leftPadding: Theme.s(10)
            spacing: Theme.s(6)
            Repeater {
                model: [["", "Original"], ["crop", "Crop to screen"], ["stretch", "Fit to screen"]]
                Chip {
                    onPlayer: true
                    required property var modelData
                    objectName: "fitChip"
                    text: modelData[1]
                    selected: session.screenFit === modelData[0]
                    onClicked: session.setScreenFit(modelData[0])
                }
            }
        }
        Item { width: 1; height: Theme.s(10) }
        Rectangle { width: parent.width; height: 1; color: Theme.pDivider }
        PanelRow {
            label: "Picture adjustments"
            value: "›"
            fontSize: Theme.s(15)
            implicitHeight: Theme.s(46)
            onClicked: controlBar.togglePanel("picture")
        }
        PanelRow {
            objectName: "allSettings"
            label: "More settings"
            detail: "Upscaling, every shape, screenshot"
            value: "›"
            fontSize: Theme.s(15)
            onClicked: controlBar.togglePanel("allSettings")
        }
        PanelRow {
            label: "Playback diagnostics"
            value: "›"
            fontSize: Theme.s(15)
            implicitHeight: Theme.s(46)
            onClicked: { controlBar.closePanel(); controlBar.statsRequested() }
        }
    }

    // Playback settings: each choice shows its value and opens its list in
    // place; a second click on it closes the list.
    PlayerPanel {
        id: settingsPanel
        objectName: "settingsPopup"
        visible: controlBar.openPanel === (controlBar.phone ? "allSettings" : "settings")
        title: controlBar.phone ? "More settings" : "Playback Settings"
        canGoBack: controlBar.phone
        onBackRequested: controlBar.togglePanel("settings")
        width: controlBar.phone ? controlBar.sheetWidth : Math.min(Theme.s(365), controlBar.width - Theme.s(24))
        maxHeight: controlBar.phone ? controlBar.sheetMaxHeight : controlBar.panelMaxHeight
        fillHeight: controlBar.phone && !controlBar.sheetUpright
        sheet: controlBar.phone
        x: controlBar.phone ? controlBar.sheetX(width) : Math.max(Theme.s(12), Math.min(controlBar.width - width - Theme.s(12), rightGroup.x + gearButton.x + gearButton.width / 2 - width / 2))
        y: controlBar.phone ? controlBar.sheetY(height) : controlBar.panelBottom - height

        PanelChoices {
            key: "speed"
            open: controlBar.openChoice === "speed"
            onToggled: controlBar.openChoice = open ? "" : key
            label: "Speed"
            options: [0.5, 0.75, 1, 1.25, 1.5, 2].map(v => [v, v + "×"])
                     .concat([0.5, 0.75, 1, 1.25, 1.5, 2].indexOf(session.speed) < 0
                             ? [[session.speed, Math.round(session.speed * 100) / 100 + "×"]] : [])
            current: session.speed
            onPicked: v => session.speed = v
        }
        PanelChoices {
            key: "aspect"
            open: controlBar.openChoice === "aspect"
            onToggled: controlBar.openChoice = open ? "" : key
            label: "Aspect Ratio"
            enabled: session.supports("AspectRatio")
            options: session.aspectRatios.map(r => [r, r === "" ? "Automatic" : r])
                     .concat(session.aspectRatios.indexOf(session.aspectRatio) < 0 ? [[session.aspectRatio, session.aspectRatio]] : [])
            current: session.aspectRatio
            onPicked: v => session.setAspectRatio(v)
        }
        PanelChoices {
            key: "crop"
            open: controlBar.openChoice === "crop"
            onToggled: controlBar.openChoice = open ? "" : key
            label: "Crop"
            enabled: session.supports("Crop")
            options: session.crops.map(r => [r, r === "" ? "None" : r])
            current: session.crop
            onPicked: v => session.setCrop(v)
        }
        PanelChoices {
            key: "upscaler"
            open: controlBar.openChoice === "upscaler"
            onToggled: controlBar.openChoice = open ? "" : key
            label: "Upscaling"
            visible: session.upscalers.length > 1
            options: session.upscalers.map(name => [name, Format.upscalerLabel(name)])
            current: session.upscaler
            onPicked: v => session.upscaler = v
        }
        PanelChoices {
            key: "upscaleTo"
            open: controlBar.openChoice === "upscaleTo"
            onToggled: controlBar.openChoice = open ? "" : key
            label: "Upscale Resolution"
            visible: session.upscalers.length > 1
            enabled: session.upscaler !== "off"
            options: Format.upscaleTargets
            current: session.upscaleHeight
            onPicked: v => session.upscaleHeight = v
        }
        PanelRow {
            objectName: "pictureItem"
            label: "Picture Adjustments"
            value: controlBar.pictureChanged ? "Changed  ›" : "›"
            enabled: session.supports("VideoEqualizer")
            onClicked: controlBar.togglePanel("picture")
        }
        Rectangle { width: parent.width; height: 1; color: Theme.pDivider }
        PanelRow {
            label: "Reset Picture"
            enabled: session.supports("AspectRatio") || session.supports("VideoEqualizer")
            onClicked: {
                if (session.supports("AspectRatio")) session.setAspectRatio("")
                if (session.supports("Crop")) session.setCrop("")
                if (session.supports("VideoEqualizer")) session.resetEqualizer()
            }
        }
        PanelRow {
            objectName: "diagnosticsItem"
            label: "Playback Diagnostics"
            value: "I"
            selected: controlBar.statsShown
            onClicked: controlBar.statsRequested()
        }
        PanelRow {
            visible: preferences.screenshots
            label: "Take Screenshot"
            value: "S"
            enabled: session.supports("Screenshot")
            onClicked: session.screenshot()
        }
        PanelRow {
            objectName: "shortcutsItem"
            visible: !controlBar.phone
            label: "Keyboard Shortcuts"
            onClicked: controlBar.togglePanel("shortcuts")
        }
        PanelRow {
            label: controlBar.phone ? "App settings" : "All Settings"
            value: "↗"
            onClicked: { controlBar.closePanel(); controlBar.settingsRequested() }
        }
    }

    // Picture adjustments: brightness, contrast, saturation, gamma and hue,
    // each -100 to 100 with 0 as the video's own (mpv gets 40% of it: its
    // 40 is the app's 100, see MpvPlayer::kEqualizerScale). Keys 1 to 8 move the same
    // values (the sliders follow them). A double click on a slider puts it
    // back to 0.
    readonly property bool pictureChanged: session.brightness !== 0 || session.contrast !== 0
                                           || session.saturation !== 0 || session.gamma !== 0 || session.hue !== 0
    component PictureSlider: Item {
        id: pictureRow
        required property string name
        required property string label
        required property int amount
        width: parent ? parent.width : Theme.s(300)
        height: Theme.s(56)
        Text {
            textFormat: Text.PlainText
            anchors { left: parent.left; leftMargin: Theme.s(10); top: parent.top; topMargin: Theme.s(6) }
            text: pictureRow.label
            color: Theme.pText
            font.pixelSize: Theme.s(14)
        }
        Text {
            textFormat: Text.PlainText
            anchors { right: parent.right; rightMargin: Theme.s(10); top: parent.top; topMargin: Theme.s(6) }
            text: (pictureRow.amount > 0 ? "+" : "") + pictureRow.amount
            color: pictureRow.amount !== 0 ? Theme.accent : Theme.pMuted
            font.pixelSize: Theme.s(14)
        }
        Slider {
            id: pictureSlider
            objectName: pictureRow.name + "Slider"
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom; leftMargin: Theme.s(4); rightMargin: Theme.s(4) }
            height: Theme.s(28)
            from: -100; to: 100; stepSize: 1
            value: pictureRow.amount
            focusPolicy: Qt.NoFocus
            Accessible.name: pictureRow.label
            onMoved: session.setEqualizer(pictureRow.name, Math.round(value))
            // No padding, and the line runs from the knob's centre at -100
            // to its centre at +100: the line and the knob end together (the
            // line went on past the knob at the ends, as the volume's did).
            padding: 0
            readonly property real knobSize: Theme.s(14)
            background: Item {
                x: pictureSlider.knobSize / 2
                y: pictureSlider.height / 2 - height / 2
                width: pictureSlider.width - pictureSlider.knobSize
                height: Theme.s(4)
                Rectangle { anchors.fill: parent; radius: Theme.s(2); color: Theme.pLine }
                // Filled from the middle (0) to the value, either way.
                Rectangle {
                    x: Math.min(parent.width / 2, pictureSlider.visualPosition * parent.width)
                    width: Math.abs(pictureSlider.visualPosition - 0.5) * parent.width
                    height: parent.height
                    radius: Theme.s(2)
                    color: Theme.accent
                }
                Rectangle { x: parent.width / 2 - width / 2; y: -Theme.s(4); width: Theme.s(2); height: Theme.s(12); color: Theme.pText; opacity: 0.6 }
            }
            handle: Rectangle {
                x: pictureSlider.visualPosition * (pictureSlider.width - pictureSlider.knobSize)
                y: pictureSlider.height / 2 - height / 2
                width: pictureSlider.knobSize
                height: width
                radius: width / 2
                scale: pictureSlider.pressed ? 1.15 : 1
                color: Theme.pText
                border.color: "#80000000"
            }
            TapHandler {
                acceptedButtons: Qt.LeftButton
                onDoubleTapped: session.setEqualizer(pictureRow.name, 0)
            }
        }
    }
    PlayerPanel {
        id: picturePanel
        objectName: "picturePanel"
        visible: controlBar.openPanel === "picture"
        title: "Picture Adjustments"
        width: controlBar.phone ? controlBar.sheetWidth : Math.min(Theme.s(365), controlBar.width - Theme.s(24))
        maxHeight: controlBar.phone ? controlBar.sheetMaxHeight : controlBar.panelMaxHeight
        fillHeight: controlBar.phone && !controlBar.sheetUpright
        sheet: controlBar.phone
        x: controlBar.phone ? controlBar.sheetX(width) : Math.max(Theme.s(12), Math.min(controlBar.width - width - Theme.s(12), rightGroup.x + gearButton.x + gearButton.width / 2 - width / 2))
        y: controlBar.phone ? controlBar.sheetY(height) : controlBar.panelBottom - height

        PictureSlider { name: "brightness"; label: "Brightness"; amount: session.brightness }
        PictureSlider { name: "contrast"; label: "Contrast"; amount: session.contrast }
        PictureSlider { name: "saturation"; label: "Saturation"; amount: session.saturation }
        PictureSlider { name: "gamma"; label: "Gamma"; amount: session.gamma }
        PictureSlider { name: "hue"; label: "Hue"; amount: session.hue }
        Rectangle { width: parent.width; height: 1; color: Theme.pDivider }
        PanelRow {
            objectName: "resetPictureAdjustments"
            label: "Reset all to 0"
            enabled: controlBar.pictureChanged
            onClicked: session.resetEqualizer()
        }
        PanelRow {
            label: "Back to Playback Settings"
            value: "‹"
            onClicked: controlBar.togglePanel("settings")
        }
    }

    // --- A gamepad on the bar (InputRouter, docs/CONTROLLERS.md) -----------------
    // The player's controls never take the keyboard focus (Space must pause),
    // so the pad has its own cursor: `padItem`, drawn as a ring. D-pad left
    // and right walk the bar's buttons; with a panel open, the D-pad walks
    // the panel's rows and A presses the one with the ring.
    property Item padItem: null
    property QtObject router: null   // InputRouter (Main.qml sets it)
    // Buttons outside the bar the ring also reaches: the desktop's Back and
    // Close in the top corner (Main.qml; Tomer, 2026-12-14: the pad could
    // not get to them). They come after the bar's last button.
    property var cornerButtons: []
    readonly property Item padPanel: [chaptersPanel, tracksPanel, phoneSettings, settingsPanel, picturePanel]
        .find(p => p.visible) || null
    // A panel the ring opened gives the ring back to its button when it
    // closes, so B goes: panel, ring, bar, video (as on a TV).
    property Item padReturn: null
    onOpenPanelChanged: {
        const back = openPanel === "" && padReturn && padReturn.visible ? padReturn : null
        padClear()
        padReturn = null
        if (back) padItem = back
    }
    // Where the ring is among a panel's rows. A panel's rows can be made
    // again under it (its list changed): the ring then comes back to the
    // same place instead of going away.
    property int padSlot: -1
    function padClear() { padSlot = -1; padItem = null }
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
    // The nearest target that way, its sideways offset counted three times.
    // A press while the bar is still fading in (it counts as hidden until
    // its opacity leaves 0) lands once it shows.
    property string padPending: ""
    onVisibleChanged: if (visible && padPending !== "") { const way = padPending; padPending = ""; padMove(way) }
    function padMove(direction) {
        const root = padPanel
        if (!visible) { padPending = direction; return true }
        // The bar's buttons in their order (named, not found: a walk over a
        // Row's children came back with holes on CI's QML engine).
        const targets = root ? padTargets(root)
                : [phoneEpisodesButton, playButton, nextChapterButton, chaptersButton, episodesButton,
                   speaker, tracksButton, gearButton, fullScreenButton]
                  .filter(b => b.visible && b.enabled && b.width > 0 && (b.parent === leftGroup || rightGroup.visible))
                  .concat(cornerButtons.filter(b => b && b.visible && b.enabled && b.width > 0))
        if (targets.length === 0) return false
        if (!padItem || targets.indexOf(padItem) < 0) {
            padSet(root ? targets[0]
                    : targets.find(t => t.objectName === "playPause") || targets[0])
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
            else if (direction === "up") { along = ay - by; side = Math.abs(bx - ax) }
            else { along = by - ay; side = Math.abs(bx - ax) }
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
    // A row below a panel's fold scrolls up into view.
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
        if (direction === "left") padItem.decrease(); else padItem.increase()
        padItem.moved()
        return true
    }
    Rectangle {
        objectName: "padRing"
        visible: !!controlBar.padItem && controlBar.shown
        readonly property var r: controlBar.padItem && visible ? controlBar.padRect(controlBar.padItem) : ({ x: 0, y: 0, w: 0, h: 0 })
        x: r.x - Theme.s(3); y: r.y - Theme.s(3)
        width: r.w + Theme.s(6); height: r.h + Theme.s(6)
        radius: Math.min(height / 2, Theme.s(12))
        color: "transparent"
        border.width: Theme.s(2)
        border.color: Theme.accent
        z: 100
    }
}
