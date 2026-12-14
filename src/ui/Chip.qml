import QtQuick
import QtQuick.Controls.Basic

// A choice in a row of choices, such as Movies or Series: a filled pill,
// in the text colour when picked (Gallery look). `onPlayer`: the player's sheet look
// (a phone's speed and picture choices), filled in the accent when picked.
Button {
    id: chip
    property bool selected: false
    property bool onPlayer: false
    checkable: true
    checked: selected
    // A click flips `checked` and drops the binding; put it back so the
    // chip always shows `selected`.
    onToggled: checked = Qt.binding(() => chip.selected)
    // A light buzz on a real tap (Android), not on finger-down (scrolling).
    onClicked: Theme.buzz("press")
    focusPolicy: onPlayer ? Qt.NoFocus : Qt.StrongFocus
    // A TV: focused, it turns white and grows a little (TV mock-up).
    readonly property bool tvFocus: Theme.tenFoot && chip.activeFocus && !onPlayer
    scale: onPlayer && down ? 0.94 : tvFocus ? 1.06 : 1
    font.pixelSize: onPlayer ? Theme.s(14) : Theme.big ? Theme.s(15) : Theme.bodySize - 1
    font.weight: onPlayer ? (selected ? Font.DemiBold : Font.Medium) : Font.DemiBold
    implicitHeight: Theme.big && !onPlayer ? Theme.s(39) : Theme.s(36)
    leftPadding: onPlayer ? Theme.s(13) : Theme.s(17)
    rightPadding: leftPadding
    Behavior on scale { NumberAnimation { duration: 90 } }
    Accessible.name: text
    Accessible.checkable: true
    Accessible.checked: selected
    // Our own label, as plain text: chips show add-on names (see README).
    contentItem: Text {
        textFormat: Text.PlainText
        text: chip.text
        font: chip.font
        // Not picked: muted words (Gallery mock-ups).
        color: chip.onPlayer ? (chip.selected ? Theme.accentText : Theme.pText)
             : chip.selected || chip.tvFocus ? Theme.canvas : chip.hovered ? Theme.text : Theme.muted
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: height / 2
        color: chip.onPlayer ? (chip.selected ? Theme.accent : chip.down ? Qt.rgba(1, 1, 1, 0.12) : "transparent")
             : chip.selected || chip.tvFocus ? Theme.text : chip.down ? Theme.fillPressed : chip.hovered ? Theme.fillHover : Theme.fill
        border.width: chip.onPlayer ? (chip.selected ? 0 : 1) : chip.visualFocus && !chip.tvFocus ? Theme.s(2) : 0
        border.color: chip.onPlayer ? Qt.rgba(Theme.pText.r, Theme.pText.g, Theme.pText.b, 0.3) : Theme.accent
    }
}
