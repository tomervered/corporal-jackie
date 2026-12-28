import QtQuick

// The glow (a desktop) or the shadow (a TV) around a tile's picture, there
// only while it shows. Even all round: the shader leaves the picture's own
// rectangle clear, so a shadow pushed down left a bare strip under the
// poster, a pale box over the name on light pages (Tomer, 2026-12-15).
Loader {
    id: glow
    required property Item art     // the RoundedArtwork inside it
    property bool shown: false
    property real spread: Theme.posterGlowSpread
    property color accent: Theme.accent
    anchors { fill: art; margins: -spread }
    scale: art.scale
    opacity: shown ? 1 : 0
    active: !art.software && Theme.posterEffects && (shown || opacity > 0)
    Behavior on opacity { enabled: Theme.animations; NumberAnimation { duration: 140 } }
    sourceComponent: ShaderEffect {
        property size artSize: Qt.size(glow.art.width, glow.art.height)
        property real cornerRadius: glow.art.radius
        property real spread: glow.spread
        property color accent: glow.accent
        fragmentShader: "shaders/poster-glow.frag.qsb"
    }
}
