import QtQuick
import QtQuick.Controls.Basic

// A 2:3 poster with its name (up to two lines) and one line of detail
// under it. Shows the name on a plain tile when there is no poster. A
// poster that fails to download (a busy image server answers some of a
// burst of requests with an error) is asked for again a few times, further
// apart each time. Keyboard focus and the pointer draw a soft accent
// glow around it.
Item {
    id: tile
    property var item: ({})
    property int attempt: 0
    onItemChanged: { attempt = 0; retry.stop(); art.cache = true }
    property bool current: false
    property real posterWidth: Theme.posterWidth
    readonly property real topInset: Theme.posterGlowGutter
    property string detail: tile.item.releaseInfo || ""
    property real progress: -1          // 0-1 draws how far in, under the poster
    // Only the poster, no words under it (Home's rows on a TV and a phone,
    // Gallery mock-ups 2026-12-13); a missing poster still shows the name.
    property bool artOnly: false
    signal activated()
    width: posterWidth
    height: topInset + posterWidth * 1.5 + (artOnly ? 0 : Theme.s(58))
    Accessible.role: Accessible.Button
    Accessible.name: tile.item.name || ""

    // The chosen tile (keyboard or pointer) gets a soft glow and an outline.
    // A TV: it grows and lifts on a dark shadow, no outline (TV mock-up,
    // 2026-12-13: focus = lift and glow).
    readonly property bool lit: (tile.current && !Theme.quietFocus) || tileHover.hovered
    readonly property bool lift: Theme.tenFoot && tile.current
    z: lift ? 2 : 0
    Loader {
        id: glow
        readonly property real spread: Theme.tenFoot ? Theme.s(26) : Theme.posterGlowSpread
        // Even all round: the shader leaves the poster's own rectangle in
        // the middle clear, so a shadow pushed down left a bare strip under
        // the poster, a pale box over the name on light pages (Tomer,
        // 2026-12-15).
        anchors { fill: art; margins: -spread }
        scale: art.scale
        opacity: tile.lit ? 1 : 0
        active: !art.software && (tile.lit || opacity > 0)
        Behavior on opacity { NumberAnimation { duration: 140 } }
        sourceComponent: ShaderEffect {
            property size artSize: Qt.size(art.width, art.height)
            property real cornerRadius: art.radius
            property real spread: glow.spread
            // A light palette: a fainter shadow (Tomer, 2026-12-15: a dark
            // one read as a grey box on light pages).
            property color accent: !Theme.tenFoot ? Theme.accent
                                 : Theme.canvas.hslLightness > 0.5 ? "#50000000" : "#ff000000"
            fragmentShader: "shaders/poster-glow.frag.qsb"
        }
    }
    RoundedArtwork {
        id: art
        y: tile.topInset
        width: parent.width
        height: parent.width * 1.5
        color: Theme.raised
        backdrop: Theme.canvas
        source: tile.item.poster || ""
        progress: tile.progress
        scale: tile.lift ? 1.08 : 1
        Behavior on scale { NumberAnimation { duration: 140 } }
        highlight: tileHover.hovered && !Theme.tenFoot ? 0.08 : 0
        Behavior on highlight { NumberAnimation { duration: 120 } }
        onStatusChanged: if (status === Image.Error && tile.attempt < 4) retry.start()
        Text {
            textFormat: Text.PlainText
            anchors { fill: parent; margins: Theme.s(12) }
            visible: art.status !== Image.Ready
            text: tile.item.name || ""
            color: Theme.text
            font.pixelSize: Theme.bodySize
            font.weight: Font.DemiBold
            wrapMode: Text.Wrap
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            elide: Text.ElideRight
        }
        // The outline shows focus or hover on the same rounded edge.
        Rectangle {
            anchors.fill: parent
            z: 2
            radius: art.radius
            color: "transparent"
            border.width: Theme.s(2)
            border.color: Theme.accent
            opacity: tile.lit && !Theme.tenFoot ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 140 } }
        }
        // A TV: light falls on the lifted poster from the top left.
        Rectangle {
            anchors.fill: parent
            z: 2
            radius: art.radius
            visible: tile.lift
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#38ffffff" }
                GradientStop { position: 0.45; color: "#00ffffff" }
            }
        }
        Timer {
            id: retry
            interval: 2000 * Math.pow(2, tile.attempt) + Math.random() * 1000
            onTriggered: {
                tile.attempt++
                // Not from Qt's image cache, which may keep the failure.
                art.cache = false
                art.source = ""
                art.source = Qt.binding(() => tile.item.poster || "")
            }
        }
        HoverHandler { id: tileHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: tile.activated() }
    }
    Text {
        textFormat: Text.PlainText
        id: tileName
        visible: !tile.artOnly
        // Moves down as the focused poster grows, so the poster never
        // covers its own name (Tomer, 2026-12-15).
        anchors { top: art.bottom; topMargin: Theme.s(8) + (art.scale - 1) * art.height / 2 }
        width: parent.width
        text: tile.item.name || ""
        color: Theme.text
        font.pixelSize: Theme.bodySize - 1
        font.weight: Theme.big ? Font.Normal : Font.DemiBold
        wrapMode: Text.Wrap
        maximumLineCount: 2
        elide: Text.ElideRight
        lineHeight: 0.95
    }
    Text {
        textFormat: Text.PlainText
        anchors { top: tileName.bottom; topMargin: Theme.s(2) }
        visible: !tile.artOnly
        width: parent.width
        text: tile.detail
        color: Theme.muted
        font.pixelSize: Theme.big ? Theme.s(12) : Theme.smallSize
        elide: Text.ElideRight
    }
    ToolTip.visible: Theme.tips && tileHover.hovered && (tile.artOnly || tileName.truncated)
    ToolTip.delay: 600
    ToolTip.text: tile.item.name || ""
}
