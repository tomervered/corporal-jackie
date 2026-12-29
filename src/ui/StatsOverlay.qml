import QtQuick
import "Format.js" as Format

// Stats for nerds (press I, or R3 on a gamepad): what the player is doing,
// as a dark card of names and values (mock-up 17). The first rows are the
// mock-up's: the video, the decoder, the upscaler, the sound, dropped
// frames and, for a torrent, the buffer and the peers; the finer timings
// for tracking down a stutter follow under them.
Rectangle {
    id: overlay
    property bool streaming: false
    width: table.implicitWidth + Theme.s(36)
    height: table.implicitHeight + Theme.s(28)
    radius: Theme.s(10)
    color: Qt.rgba(Theme.pCanvas.r * 0.5, Theme.pCanvas.g * 0.5, Theme.pCanvas.b * 0.5, 0.9)

    readonly property real fontSize: Theme.big ? Theme.s(14) : Theme.s(12)
    // The values' column, as wide as its widest value so far (the values
    // line up on the right); starts again each time the card opens.
    property real valueWidth: 0
    onVisibleChanged: valueWidth = 0
    readonly property var rows: {
        if (!visible) return []
        const m = session.stats
        const known = v => v !== undefined && v !== "" && v !== "-"
        const out = []
        const video = []
        if (known(m["Codec"])) video.push(m["Codec"].toUpperCase())
        if (known(m["Resolution"])) video.push(m["Resolution"])
        const fps = known(m["FPS"]) ? qsTr("%1 fps").arg(m["FPS"]) : ""
        if (video.length > 0 || fps !== "") out.push([qsTr("Video"), video.join(" ") + (fps !== "" ? (video.length > 0 ? " · " : "") + fps : "")])
        if (known(m["Decoder"])) out.push([qsTr("Decoder"), m["Decoder"]])
        const upscaler = known(m["Upscaler now"]) ? m["Upscaler now"] : m["Upscaler"]
        if (known(upscaler)) out.push([qsTr("Upscaler"), upscaler])
        const audio = session.audioTracks.find(t => t.selected)
        if (audio) out.push([qsTr("Audio"), audio.format || audio.codec || audio.name])
        if (known(m["Dropped frames"])) out.push([qsTr("Dropped frames"), m["Dropped frames"]])
        if (overlay.streaming) {
            out.push([qsTr("Buffer"), qsTr("%1 s ahead").arg(session.streamBufferedSeconds.toFixed(0)) + " · " + Format.rate(session.streamRate)])
            out.push([qsTr("Peers"), qsTr("%1 connected").arg(session.streamPeers)])
        }
        // The rest, for a stutter hunt.
        if (known(m["Late frames"])) out.push([qsTr("Late frames"), m["Late frames"]])
        if (known(m["Qt presentation gaps"])) out.push([qsTr("Presentation gaps"), m["Qt presentation gaps"]])
        if (known(m["HW decoding"])) out.push([qsTr("HW decoding"), m["HW decoding"]])
        for (const key in m)
            if (["Codec", "Resolution", "FPS", "Decoder", "Upscaler", "Upscaler now", "Dropped frames",
                 "Late frames", "Qt presentation gaps", "HW decoding"].indexOf(key) < 0 && known(m[key]))
                out.push([key, m[key]])
        out.push([qsTr("Playing on"), session.targetName])
        if (Math.abs(session.speed - 1) > 0.001) out.push([qsTr("Speed"), Math.round(session.speed * 100) / 100 + "×"])
        if (session.subtitleDelay !== 0) out.push([qsTr("Subtitle delay"), Format.signedMs(session.subtitleDelay)])
        if (session.audioDelay !== 0) out.push([qsTr("Audio delay"), Format.signedMs(session.audioDelay)])
        return out
    }

    Grid {
        id: table
        anchors.centerIn: parent
        columns: 2
        columnSpacing: Theme.s(28)
        rowSpacing: Theme.s(3)
        Repeater {
            model: overlay.rows.length * 2
            PlainText {
                required property int index
                readonly property var row: overlay.rows[Math.floor(index / 2)] || ["", ""]
                readonly property bool isName: index % 2 === 0
                text: isName ? row[0] : row[1]
                width: isName ? implicitWidth : Math.max(implicitWidth, overlay.valueWidth)
                onImplicitWidthChanged: if (!isName && implicitWidth > overlay.valueWidth) overlay.valueWidth = implicitWidth
                Component.onCompleted: if (!isName && implicitWidth > overlay.valueWidth) overlay.valueWidth = implicitWidth
                horizontalAlignment: isName ? Text.AlignLeft : Text.AlignRight
                color: isName ? Theme.mix(Theme.pText, Theme.pPanel, 0.62) : Theme.pText
                // (A monospace font has no Hebrew letters: another one steps in, spaced badly.)
                font.family: isName && Theme.rtl ? Qt.application.font.family : "monospace"
                font.pixelSize: overlay.fontSize
            }
        }
    }
}
