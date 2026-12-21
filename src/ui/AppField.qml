import QtQuick
import QtQuick.Controls.Basic

// The app's text field. `search` puts a magnifier at its start; `iconName`
// another icon.
TextField {
    id: control
    property bool search: false
    property string iconName: search ? "search" : ""
    // A TV (Tomer, 2026-12-14): landing on a field does not open the
    // on-screen keyboard; OK on it (or a click) does. A physical keyboard
    // types into the focused field all the same.
    property bool keyboardAsked: false
    onActiveFocusChanged: {
        if (!Theme.tenFoot) return
        if (!activeFocus) { keyboardAsked = false; return }
        Qt.callLater(() => { if (control.activeFocus && !control.keyboardAsked) Qt.inputMethod.hide() })
    }
    onPressed: keyboardAsked = true
    // Typing on a physical keyboard: Enter then sends, as everywhere.
    Keys.onPressed: event => { if (event.text !== "" && event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter) keyboardAsked = true; event.accepted = false }
    Keys.onReturnPressed: event => {
        if (Theme.tenFoot && !keyboardAsked && !Qt.inputMethod.visible) {
            keyboardAsked = true
            Qt.inputMethod.show()
            event.accepted = true
        } else {
            event.accepted = false
        }
    }
    font.pixelSize: Theme.big ? Theme.s(16) : Theme.bodySize
    implicitHeight: Theme.big ? Theme.s(45) : Theme.controlHeight + Theme.s(2)
    leftPadding: iconName !== "" ? Theme.s(Theme.big ? 44 : 38) : Theme.s(Theme.big ? 18 : 14)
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
        // A TV: a ring in the text colour (TV mock-up).
        border.width: control.activeFocus ? Theme.s(2) : 0
        border.color: Theme.tenFoot ? Theme.text : Theme.accent
        opacity: control.enabled ? 1 : 0.6
        Icon {
            visible: control.iconName !== ""
            anchors { left: parent.left; leftMargin: Theme.s(Theme.big ? 17 : 12); verticalCenter: parent.verticalCenter }
            name: control.iconName
            size: Theme.s(Theme.big ? 19 : 17)
            color: control.activeFocus && Theme.tenFoot ? Theme.text : Theme.muted
        }
    }
}
