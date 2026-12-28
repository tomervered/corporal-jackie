import QtQuick
import QtQuick.Templates as T

// The app's drop-down. Shows its entries as plain text: catalog and genre
// names come from add-ons (see README).
T.ComboBox {
    id: control
    implicitWidth: Math.max(implicitBackgroundWidth, implicitContentWidth + leftPadding + rightPadding)
    // A muted word before the value, as "Add-on  WikiMaze" (Gallery look).
    property string label: ""
    // A TV: focused, it turns white and grows a little (TV mock-up).
    readonly property bool tvFocus: Theme.tenFoot && control.activeFocus
    scale: tvFocus ? 1.06 : 1
    Behavior on scale { enabled: Theme.animations; NumberAnimation { duration: 120 } }
    font.pixelSize: Theme.big ? Theme.s(15) : Theme.bodySize
    implicitHeight: Theme.big ? Theme.s(39) : Theme.controlHeight
    leftPadding: Theme.s(16)
    rightPadding: Theme.s(36)
    Accessible.name: (label !== "" ? label + " " : "") + displayText
    // OK (a remote, a gamepad's A) or Enter opens the list; inside it the
    // arrows pick and OK takes the pick. A closed list keeps its value
    // under the arrows on a TV (InputRouter::arrowKey).
    // The list opens when OK is let go: opened on the press, the release
    // that follows (a remote's OK, a pad's A, Enter) closed it again at
    // once (Tomer's TV video, 2026-12-14).
    property bool openOnRelease: false
    Keys.onReturnPressed: event => { if (!popup.visible) { openOnRelease = true; event.accepted = true } else event.accepted = false }
    Keys.onEnterPressed: event => { if (!popup.visible) { openOnRelease = true; event.accepted = true } else event.accepted = false }
    Keys.onReleased: event => {
        if ((event.key === Qt.Key_Return || event.key === Qt.Key_Enter) && openOnRelease) {
            event.accepted = true
            if (event.isAutoRepeat) return   // a held key: open on the last release
            openOnRelease = false
            popup.open()
        } else event.accepted = false
    }
    onActiveFocusChanged: if (!activeFocus) openOnRelease = false
    contentItem: Item {
        implicitWidth: (labelText.visible ? labelText.implicitWidth + Theme.s(8) : 0) + valueText.implicitWidth
        implicitHeight: valueText.implicitHeight
        Text {
            id: labelText
            textFormat: Text.PlainText
            visible: control.label !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: control.label
            font.pixelSize: control.font.pixelSize - Theme.s(2)
            color: control.tvFocus ? Theme.canvas : Theme.muted
            opacity: control.tvFocus ? 0.7 : 1
        }
        Text {
            id: valueText
            textFormat: Text.PlainText
            x: labelText.visible ? labelText.implicitWidth + Theme.s(8) : 0
            width: parent.width - x
            anchors.verticalCenter: parent.verticalCenter
            text: control.displayText
            font.pixelSize: control.font.pixelSize
            font.weight: Font.DemiBold
            color: control.tvFocus ? Theme.canvas : Theme.text
            elide: Text.ElideRight
        }
    }
    indicator: Icon {
        x: control.width - width - Theme.s(12)
        y: (control.height - height) / 2
        name: "chevronDown"
        size: Theme.s(15)
        color: control.tvFocus ? Theme.canvas : Theme.muted
    }
    background: Rectangle {
        implicitWidth: Theme.s(140)
        radius: height / 2
        color: control.tvFocus ? Theme.text : control.down ? Theme.fillPressed : control.hovered ? Theme.fillHover : Theme.fill
        border.width: control.visualFocus && !control.tvFocus ? Theme.s(2) : 0
        border.color: Theme.accent
        opacity: control.enabled ? 1 : 0.6
    }
    delegate: ItemDelegate {
        id: entry
        required property var modelData
        required property int index
        width: ListView.view ? ListView.view.width : implicitWidth
        highlighted: control.highlightedIndex === index
        contentItem: Text {
            textFormat: Text.PlainText
            text: Array.isArray(control.model) ? entry.modelData : (control.textRole ? entry.modelData[control.textRole] : entry.modelData)
            font: control.font
            color: control.currentIndex === entry.index ? Theme.link : Theme.text
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle { color: entry.highlighted ? Theme.raised : "transparent" }
    }
    popup: Popup {
        y: control.height + Theme.s(4)
        width: Math.max(control.width, Theme.s(200))
        height: Math.min(contentItem.implicitHeight + Theme.s(8), control.Window.height - Theme.s(40))
        padding: Theme.s(4)
        contentItem: ListView {
            clip: true
            implicitHeight: contentHeight
            model: control.popup.visible ? control.delegateModel : null
            currentIndex: control.highlightedIndex
            ScrollIndicator.vertical: ScrollIndicator {}
        }
        background: Rectangle { color: Theme.panel; radius: Theme.s(12); border.color: Theme.divider }
    }
}
