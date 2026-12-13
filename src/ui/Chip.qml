import QtQuick
import QtQuick.Controls.Basic

// A choice in a row of choices, such as Movies or Series: a rounded pill,
// outlined in the accent when picked. `onPlayer`: the player's sheet look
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
    // A light buzz on touch (Android).
    onPressed: Theme.buzz("press")
    focusPolicy: onPlayer ? Qt.NoFocus : Qt.StrongFocus
    font.pixelSize: onPlayer ? Theme.s(14) : Theme.bodySize - 1
    font.weight: onPlayer && selected ? Font.DemiBold : Font.Normal
    implicitHeight: onPlayer ? Theme.s(36) : Theme.s(34)
    leftPadding: onPlayer ? Theme.s(13) : Theme.s(14)
    rightPadding: leftPadding
    scale: onPlayer && down ? 0.94 : 1
    Behavior on scale { NumberAnimation { duration: 90 } }
    Accessible.name: text
    Accessible.checkable: true
    Accessible.checked: selected
    // Our own label, as plain text: chips show add-on names (see README).
    contentItem: Text {
        textFormat: Text.PlainText
        text: chip.text
        font: chip.font
        color: chip.onPlayer ? (chip.selected ? Theme.accentText : Theme.pText) : Theme.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: height / 2
        color: chip.onPlayer ? (chip.selected ? Theme.accent : chip.down ? Qt.rgba(1, 1, 1, 0.12) : "transparent")
             : chip.checked ? Theme.raised : chip.down ? Theme.pressed : chip.hovered ? Theme.hover : Theme.panel
        border.width: chip.onPlayer ? (chip.selected ? 0 : 1) : chip.visualFocus ? Theme.s(2) : 1
        border.color: chip.onPlayer ? Qt.rgba(Theme.pText.r, Theme.pText.g, Theme.pText.b, 0.3)
                    : chip.checked || chip.visualFocus ? Theme.accent : Theme.line
    }
}
