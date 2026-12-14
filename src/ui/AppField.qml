import QtQuick
import QtQuick.Controls.Basic

// The app's text field. `search` puts a magnifier at its start.
TextField {
    id: control
    property bool search: false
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
