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
    // A light buzz on touch (Android).
    onPressed: Theme.buzz("press")
    font.pixelSize: Theme.bodySize
    font.weight: Font.DemiBold
    implicitHeight: Theme.controlHeight
    leftPadding: iconName !== "" && text !== "" ? Theme.s(16) : Theme.s(18)
    rightPadding: Theme.s(18)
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
        // A pill, filled, no outline (Gallery look); the keyboard ring stays.
        radius: height / 2
        color: control.primary ? (control.down ? Qt.darker(Theme.accent, 1.15) : control.hovered ? Qt.lighter(Theme.accent, 1.08) : Theme.accent)
             : control.down ? Theme.fillPressed : control.hovered || control.checked ? Theme.fillHover : Theme.fill
        border.width: control.visualFocus ? Theme.s(2) : control.checked ? 1 : 0
        border.color: control.visualFocus ? (control.primary ? Theme.text : Theme.accent) : Theme.accent
        opacity: control.enabled ? 1 : 0.6
    }
}
