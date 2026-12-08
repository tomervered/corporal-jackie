import QtQuick
import QtQuick.Controls.Basic

// A choice in a row of choices, such as Movies or Series: a rounded pill,
// outlined in the accent when picked.
Button {
    id: chip
    property bool selected: false
    checkable: true
    checked: selected
    // A click flips `checked` and drops the binding; put it back so the
    // chip always shows `selected`.
    onToggled: checked = Qt.binding(() => chip.selected)
    // Android: a light buzz on touch (the phone's own touch-vibration
    // setting decides; Tomer, 2026-12-08).
    onPressed: if (Qt.platform.os === "android" && typeof deviceScreen !== "undefined") deviceScreen.haptic("press")
    focusPolicy: Qt.StrongFocus
    font.pixelSize: Theme.bodySize - 1
    implicitHeight: Theme.s(34)
    leftPadding: Theme.s(14)
    rightPadding: Theme.s(14)
    Accessible.name: text
    Accessible.checkable: true
    Accessible.checked: selected
    // Our own label, as plain text: chips show add-on names (see README).
    contentItem: Text {
        textFormat: Text.PlainText
        text: chip.text
        font: chip.font
        color: Theme.text
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    background: Rectangle {
        radius: height / 2
        color: chip.checked ? Theme.raised : chip.down ? Theme.pressed : chip.hovered ? Theme.hover : Theme.panel
        border.width: chip.visualFocus ? Theme.s(2) : 1
        border.color: chip.checked || chip.visualFocus ? Theme.accent : Theme.line
    }
}
