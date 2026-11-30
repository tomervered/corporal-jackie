import QtQuick
import QtQuick.Controls.Basic

// A button on the control bar. Never takes keyboard focus: Space must pause,
// not press the button again.
ToolButton {
    id: barButton
    focusPolicy: Qt.NoFocus
    palette.buttonText: Theme.pText
    font.pixelSize: Theme.s(13)
    implicitWidth: Math.max(Theme.s(36), implicitContentWidth + Theme.s(16))
    implicitHeight: Theme.s(36)
    background: Rectangle {
        radius: Theme.s(6)
        color: barButton.down ? "#40ffffff" : barButton.hovered ? "#26ffffff" : "transparent"
    }
}
