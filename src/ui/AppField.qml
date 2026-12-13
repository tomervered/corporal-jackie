import QtQuick
import QtQuick.Controls.Basic

// The app's text field. `search` puts a magnifier at its start.
TextField {
    id: control
    property bool search: false
    font.pixelSize: Theme.bodySize
    implicitHeight: Theme.controlHeight + Theme.s(2)
    leftPadding: search ? Theme.s(38) : Theme.s(14)
    rightPadding: Theme.s(14)
    color: Theme.text
    placeholderTextColor: Theme.muted
    selectionColor: Theme.accent
    selectedTextColor: Theme.accentText
    Accessible.name: placeholderText
    background: Rectangle {
        implicitWidth: Theme.s(200)
        radius: height / 2
        color: Theme.fill
        border.width: control.activeFocus ? Theme.s(2) : 0
        border.color: Theme.accent
        opacity: control.enabled ? 1 : 0.6
        Icon {
            visible: control.search
            anchors { left: parent.left; leftMargin: Theme.s(12); verticalCenter: parent.verticalCenter }
            name: "search"
            size: Theme.s(17)
            color: Theme.muted
        }
    }
}
