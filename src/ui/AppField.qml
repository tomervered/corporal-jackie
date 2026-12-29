import QtQuick
import QtQuick.Templates as T

// The app's text field. `search` puts a magnifier at its start; `iconName`
// another icon.
T.TextField {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth, contentWidth + leftPadding + rightPadding)
    topPadding: 6
    bottomPadding: 6
    verticalAlignment: TextInput.AlignVCenter
    property bool search: false
    property string iconName: search ? "search" : ""
    // A TV (Tomer, 2026-12-14 and 2026-12-25): landing on a field opens no
    // keyboard; only OK on it (or a click) does. A physical keyboard types
    // into the focused field all the same.
    // On Android TV the system keyboard walks its keys with the remote only
    // for a real Android text box, so OK hands the typing to one over the
    // field (DeviceScreen.editText); the field shows what is typed.
    readonly property bool androidTv: Theme.tenFoot && Theme.device !== null
    // Read-only to Qt there, so Qt never hands the field to Android's
    // keyboard on its own: landing on it with the D-pad opened the keyboard
    // (Tomer, 2026-12-25). The text box and a physical keyboard still type
    // into it (below).
    readOnly: androidTv
    Binding on cursorVisible { when: control.androidTv; value: control.activeFocus || control.editing }
    property bool keyboardAsked: false
    property bool editing: false
    property bool typed: false   // on a physical keyboard: Enter then sends
    onActiveFocusChanged: {
        if (!Theme.tenFoot) return
        if (!activeFocus) { keyboardAsked = false; typed = false; return }
        Qt.callLater(() => { if (control.activeFocus && !control.keyboardAsked && !control.editing) Qt.inputMethod.hide() })
    }
    onPressed: { keyboardAsked = true; if (androidTv) Qt.callLater(editOnTv) }
    // Android brought its keyboard up by itself when the D-pad landed on a
    // field (Tomer, 2026-12-25: only OK may open it). Close it again then.
    Connections {
        target: Qt.inputMethod
        // Never while the Android box types: Qt's hide closes any keyboard
        // in the window, Gboard over the box too (Tomer, 2026-12-25: it
        // opened with "q" lit and closed at once).
        enabled: Theme.tenFoot && control.activeFocus && !control.editing && (control.androidTv || !control.keyboardAsked)
        function onVisibleChanged() { if (Qt.inputMethod.visible) Qt.inputMethod.hide() }
    }
    Connections {
        target: control.editing ? Theme.device : null
        function onTextEdited(text, cursor) {
            control.text = text
            control.cursorPosition = Math.min(cursor, control.length)
        }
        function onTextDone(text, accepted) {
            control.editing = false
            control.text = text
            control.forceActiveFocus()
            if (accepted) control.accepted()
        }
    }
    function editOnTv() {
        if (editing) return
        editing = true
        const at = control.mapToItem(null, 0, 0)
        Theme.device.editText(control.text, control.placeholderText, at.x + control.leftPadding, at.y,
                              control.width - control.leftPadding - control.rightPadding, control.height,
                              control.font.pixelSize, control.search)
    }
    // Typing on a physical keyboard: Enter then sends, as everywhere.
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Select) { okPressed(event); return }
        if (androidTv && !editing && typeIn(event)) { typed = true; event.accepted = true; return }
        if (event.text !== "" && event.key !== Qt.Key_Return && event.key !== Qt.Key_Enter) { keyboardAsked = true; typed = true }
        event.accepted = false
    }
    // A TV remote's OK reaches Qt on Android as Enter (KEYCODE_DPAD_CENTER)
    // or Select, a keyboard's as Return.
    Keys.onReturnPressed: event => okPressed(event)
    Keys.onEnterPressed: event => okPressed(event)
    // A physical keyboard on Android TV, the field being read-only to Qt.
    function typeIn(event) {
        if (event.modifiers & (Qt.ControlModifier | Qt.AltModifier | Qt.MetaModifier)) return false
        const at = cursorPosition
        if (event.key === Qt.Key_Backspace) {
            if (selectedText !== "") { const from = selectionStart; text = text.slice(0, from) + text.slice(selectionEnd); cursorPosition = from }
            else if (at > 0) { text = text.slice(0, at - 1) + text.slice(at); cursorPosition = at - 1 }
            return true
        }
        if (event.text === "" || event.text.charCodeAt(0) < 32 || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) return false
        const from = selectedText !== "" ? selectionStart : at, to = selectedText !== "" ? selectionEnd : at
        text = text.slice(0, from) + event.text + text.slice(to)
        cursorPosition = from + event.text.length
        return true
    }
    function okPressed(event) {
        if (androidTv && !typed) {
            keyboardAsked = true
            editOnTv()
            event.accepted = true
        } else if (Theme.tenFoot && !androidTv && !keyboardAsked && !Qt.inputMethod.visible) {
            keyboardAsked = true
            Qt.inputMethod.show()
            event.accepted = true
        } else {
            event.accepted = false
        }
    }
    font.pixelSize: Theme.big ? Theme.s(16) : Theme.bodySize
    implicitHeight: Theme.big ? Theme.s(45) : Theme.controlHeight + Theme.s(2)
    readonly property real iconSidePadding: iconName !== "" ? Theme.s(Theme.big ? 44 : 38) : Theme.s(Theme.big ? 18 : 14)
    leftPadding: LayoutMirroring.enabled ? Theme.s(14) : iconSidePadding
    rightPadding: LayoutMirroring.enabled ? iconSidePadding : Theme.s(14)
    horizontalAlignment: LayoutMirroring.enabled ? TextInput.AlignLeft : undefined
    color: Theme.text
    placeholderTextColor: Theme.muted
    selectionColor: Theme.accent
    selectedTextColor: Theme.accentText
    Accessible.name: placeholderText
    PlainText {
        x: control.leftPadding
        width: control.width - control.leftPadding - control.rightPadding
        height: control.height
        visible: control.length === 0 && control.preeditText === ""
        text: control.placeholderText
        font: control.font
        color: control.placeholderTextColor
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    // The right-click menu (a touch screen has the system's own).
    TapHandler {
        acceptedButtons: Qt.RightButton
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
        onTapped: point => { control.forceActiveFocus(); editMenu.active = true; editMenu.item.popup(point.position.x, point.position.y) }
    }
    Loader {
        id: editMenu
        active: false
        sourceComponent: AppMenu {
            objectName: "editMenu"
            compact: true
            onClosed: control.forceActiveFocus()
            AppMenuItem { compact: true; text: qsTr("Cut"); enabled: control.selectedText !== "" && !control.readOnly; onTriggered: control.cut() }
            AppMenuItem { compact: true; text: qsTr("Copy"); enabled: control.selectedText !== ""; onTriggered: control.copy() }
            AppMenuItem { compact: true; text: qsTr("Paste"); enabled: control.canPaste; onTriggered: control.paste() }
            AppMenuItem { compact: true; text: qsTr("Select all"); enabled: control.length > 0; onTriggered: control.selectAll() }
        }
    }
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
