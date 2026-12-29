import QtQuick
import "Format.js" as Format

// Audio & subtitles: three tabs (Subtitles, Style, Audio). A track's
// format is on its right ("SRT", "5.1 · E-AC-3"); the Timing row under
// the list moves the subtitles, or on the Audio tab the sound, a tenth
// of a second a click (Tomer, 2026-12-13: audio delay lives only here).
PlayerCard {
    id: card
    objectName: "tracksPanel"
    visible: bar.openPanel === "tracks"
    readonly property bool subtitles: bar.tracksTab === "subtitles"
    readonly property bool style: bar.tracksTab === "style"
    readonly property bool audio: bar.tracksTab === "audio"
    function setStyle(key, value) {
        const st = session.subtitleStyle
        st[key] = value
        session.subtitleStyle = st
    }
    // A row that opens its choices; one is open at a time.
    component Choices: PanelChoices {
        open: card.bar.openChoice === key
        onToggled: card.bar.openChoice = open ? "" : key
    }
    title: qsTr("Audio & subtitles")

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
                text: ({ subtitles: qsTr("Subtitles"), style: qsTr("Style"), audio: qsTr("Audio") })[modelData]
                selected: bar.tracksTab === modelData
                onClicked: bar.tracksTab = modelData
            }
        }
    }
    CardNote {
        objectName: "pictureSubtitleTooBig"
        visible: card.subtitles && session.pictureSubtitle
                 && typeof androidVideo !== "undefined" && androidVideo.pictureSubtitleHidden
        text: qsTr("This subtitle is a picture, which this device cannot draw on a 4K video. Pick a text one.")
    }
    CardNote {
        objectName: "pictureSubtitleNote"
        visible: card.style && session.pictureSubtitle
        text: qsTr("This subtitle is a picture: only its size, and White, change it.")
    }
    Choices {
        key: "subSize"
        visible: card.style
        label: qsTr("Size")
        options: Format.subtitleSizes()
        current: Math.round(session.subtitleScale * 100) / 100
        onPicked: v => session.subtitleScale = v
    }
    Choices {
        key: "subColor"
        visible: card.style
        label: qsTr("Color")
        options: Format.subtitleColors()
        current: session.subtitleStyle.color.toUpperCase()
        onPicked: v => card.setStyle("color", v)
    }
    Choices {
        key: "subOutline"
        visible: card.style
        label: qsTr("Outline")
        enabled: !session.pictureSubtitle
        options: Format.subtitleOutlines()
        current: session.subtitleStyle.outline
        onPicked: v => card.setStyle("outline", v)
    }
    Choices {
        key: "subBackground"
        visible: card.style
        label: qsTr("Background")
        enabled: !session.pictureSubtitle
        options: Format.subtitleBackgrounds()
        current: session.subtitleStyle.background
        onPicked: v => card.setStyle("background", v)
    }
    Choices {
        key: "subFont"
        visible: card.style
        label: qsTr("Font")
        enabled: !session.pictureSubtitle
        options: [["", qsTr("Default")]].concat(Qt.fontFamilies().map(f => [f, f]))
        current: session.subtitleStyle.font
        onPicked: v => card.setStyle("font", v)
    }
    PanelRow {
        visible: card.subtitles
        label: qsTr("Off")
        selected: session.subtitleTrack < 0
        onClicked: session.setSubtitleTrack(-1)
    }
    Repeater {
        model: card.visible && !card.style ? (card.subtitles ? session.subtitleTracks : session.audioTracks) : []
        PanelRow {
            required property var modelData
            label: modelData.name || modelData.label
            value: modelData.format || ""
            selected: modelData.selected
            onClicked: card.subtitles ? session.setSubtitleTrack(modelData.id) : session.setAudioTrack(modelData.id)
        }
    }
    Muted {
        visible: card.audio && session.audioTracks.length === 0
        leftPadding: Theme.s(10)
        text: qsTr("No audio tracks.")
    }
    PanelRow {
        visible: !card.style
        objectName: card.subtitles ? "loadSubtitle" : "loadAudio"
        label: card.subtitles ? qsTr("Load subtitle file…") : qsTr("Load audio track…")
        onClicked: {
            bar.closePanel()
            if (card.subtitles) bar.subtitleFileRequested()
            else bar.audioFileRequested()
        }
    }

    footer: Item {
        id: timing
        readonly property bool forAudio: card.audio
        visible: (card.subtitles && session.capabilities.includes("SubtitleDelay"))
                 || (card.audio && session.capabilities.includes("AudioDelay"))
        width: card.width
        height: visible ? timingColumn.y + timingColumn.height : 0
        Rectangle { x: Theme.s(12); width: parent.width - Theme.s(24); height: 1; color: Theme.pDivider }
        Column {
        id: timingColumn
        x: Theme.s(16)
        y: Theme.s(9)
        spacing: Theme.s(8)
        PlainText {
            text: timing.forAudio ? qsTr("Audio Timing") : qsTr("Subtitle Timing")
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
            PlayerPill { objectName: "timingEarlier"; text: qsTr("Earlier"); onClicked: timingRow.shift(-0.1) }
            PlainText {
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
            PlayerPill { objectName: "timingLater"; text: qsTr("Later"); onClicked: timingRow.shift(0.1) }
            PlayerPill { objectName: "timingReset"; text: qsTr("Reset"); enabled: timingRow.delay !== 0; onClicked: timingRow.shift(0) }
        }
        }
    }
}
