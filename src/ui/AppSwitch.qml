import QtQuick
import QtQuick.Templates as T

// The app's on/off switch: a pill that fills with the accent when on.
T.Switch {
    id: control
    implicitWidth: Theme.s(50)
    implicitHeight: Theme.s(30)
    padding: 0
    // A light buzz on touch (Android; Tomer, 2026-12-14).
    // Only on a real tap, not on finger-down (scrolling).
    onClicked: Theme.buzz("press")
    indicator: Rectangle {
        implicitWidth: Theme.s(50)
        implicitHeight: Theme.s(28)
        x: control.leftPadding
        y: (control.height - height) / 2
        radius: height / 2
        color: control.checked ? Theme.accent : Theme.fill
        border.width: control.visualFocus ? Theme.s(2) : 0
        border.color: Theme.text
        opacity: control.enabled ? 1 : 0.5
        Rectangle {
            x: control.checked !== control.mirrored ? parent.width - width - Theme.s(4) : Theme.s(4)
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.s(20); height: Theme.s(20); radius: Theme.s(10)
            color: control.checked ? Theme.accentText : Theme.faint
            Behavior on x { enabled: Theme.animations; NumberAnimation { duration: 120 } }
        }
    }
    contentItem: Item {}
}
