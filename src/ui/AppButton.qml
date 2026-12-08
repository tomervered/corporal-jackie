import QtQuick
import QtQuick.Controls.Basic

// The app's button: an outlined panel button, or with `primary` the one
// filled accent button of a screen (Resume, Install). `iconName` puts an
// Icon before the words.
Button {
    id: control
    property bool primary: false
    property string iconName: ""
    // Centre the icon and words, for a button stretched wider than its words
    // (the full-width buttons of a phone's details page).
    property bool centered: false
    // Android: a light buzz on touch (the phone's own touch-vibration
    // setting decides; Tomer, 2026-12-08).
    onPressed: if (Qt.platform.os === "android" && typeof deviceScreen !== "undefined") deviceScreen.haptic("press")
    font.pixelSize: Theme.bodySize
    implicitHeight: Theme.controlHeight
    leftPadding: iconName !== "" && text !== "" ? Theme.s(12) : Theme.s(14)
    rightPadding: Theme.s(14)
    Accessible.name: text
    // The words get cut short (…) when the button is narrower than they are.
    contentItem: Item {
        readonly property real iconRoom: control.iconName !== "" ? Theme.s(16) + (label.visible ? Theme.s(8) : 0) : 0
        readonly property real start: control.centered ? Math.max(0, (width - implicitWidth) / 2) : 0
        implicitWidth: iconRoom + (label.visible ? label.implicitWidth : 0)
        implicitHeight: Math.max(Theme.s(16), label.implicitHeight)
        Icon {
            id: buttonIcon
            visible: control.iconName !== ""
            x: parent.start
            anchors.verticalCenter: parent.verticalCenter
            name: control.iconName
            size: Theme.s(16)
            color: label.color
        }
        Text {
            id: label
            textFormat: Text.PlainText
            x: parent.start + parent.iconRoom
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, parent.width - parent.iconRoom)
            visible: text !== ""
            text: control.text
            font: control.font
            color: control.primary ? Theme.accentText : Theme.text
            opacity: control.enabled ? 1 : 0.45
            elide: Text.ElideRight
        }
    }
    background: Rectangle {
        implicitWidth: Theme.s(40)
        radius: Theme.radius
        color: control.primary ? (control.down ? Qt.darker(Theme.accent, 1.15) : control.hovered ? Qt.lighter(Theme.accent, 1.08) : Theme.accent)
             : control.down ? Theme.pressed : control.hovered || control.checked ? Theme.raised : Theme.panel
        border.width: control.visualFocus ? Theme.s(2) : 1
        border.color: control.visualFocus ? Theme.accent : control.primary ? "transparent" : control.checked ? Theme.accent : Theme.line
        opacity: control.enabled ? 1 : 0.6
    }
}
