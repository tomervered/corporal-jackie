import QtQuick

// A card of the player bar, all but the volume's: a sheet on a phone, a
// card over its button elsewhere.
PlayerPanel {
    required property Item bar    // the ControlBar
    property Item button: null    // the bar's button it opens over
    property bool fromLeft: false
    sheet: bar.phone
    closable: !bar.desktop
    onCloseRequested: bar.closePanel()
    width: bar.phone ? bar.sheetWidth : Math.min(bar.cardWidth, bar.width - Theme.s(24))
    maxHeight: bar.phone ? bar.sheetMaxHeight : bar.panelMaxHeight
    fillHeight: bar.phone && !bar.sheetUpright
    // (The button's place and the bar's width are read here so the card
    // follows them: cardX maps the button, which a binding cannot see.)
    x: bar.phone ? bar.sheetX(width, fromLeft)
     : button ? (button.x, button.parent ? button.parent.x : 0, bar.width, bar.cardX(button, width)) : Theme.s(12)
    y: bar.phone ? bar.sheetY(height) : bar.panelBottom - height
}
