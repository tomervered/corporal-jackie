import QtQuick

// A card in a list (add-ons, downloads, videos in your folders). A TV: the
// card with the focus turns white and grows (mock-ups 08 to 10); its words
// take `ink`, and `dim` for the quieter ones.
Rectangle {
    id: card
    property bool lit: false
    property bool ringed: false   // focused with no white look: the accent ring
    readonly property color ink: lit ? Theme.canvas : Theme.text
    readonly property color dim: lit ? Theme.mix(Theme.canvas, Theme.text, 0.65) : Theme.muted
    scale: lit ? 1.02 : 1
    z: lit ? 1 : 0
    radius: Theme.big ? Theme.s(15) : Theme.cardRadius
    color: lit ? Theme.text : Theme.card
    border.width: ringed && !lit && !Theme.quietFocus ? Theme.s(2) : 0
    border.color: Theme.accent
}
