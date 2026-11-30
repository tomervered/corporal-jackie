import QtQuick
import QtQuick.Controls.Basic

// A row in a player panel (chapters, tracks, playback settings): words on
// the left, a value or a key on the right. The picked row has a filled
// background and a tick, so it never looks like the row under the pointer.
AbstractButton {
    id: row
    property string label
    property string detail         // a second, smaller line
    property string value          // on the right, muted
    property bool selected: false
    // Keeps the tick's room on every row of a list, so the values line up.
    property bool tickSpace: false
    property bool expandable: false
    property bool expanded: false
    property real fontSize: Theme.s(14)

    width: parent ? parent.width : Theme.s(300)
    implicitHeight: detail !== "" ? Theme.s(48) : Theme.s(38)
    leftPadding: Theme.s(10)
    rightPadding: Theme.s(10)
    focusPolicy: Qt.NoFocus
    hoverEnabled: true
    Accessible.name: label + (value !== "" ? ", " + value : "") + (selected ? ", chosen" : "")
    Accessible.role: expandable ? Accessible.ComboBox : Accessible.MenuItem

    contentItem: Item {
        Column {
            anchors { left: parent.left; right: endRow.left; rightMargin: Theme.s(10); verticalCenter: parent.verticalCenter }
            spacing: 1
            Text {
                textFormat: Text.PlainText
                width: parent.width
                text: row.label
                color: Theme.pText
                font.pixelSize: row.fontSize
                elide: Text.ElideRight
                opacity: row.enabled ? 1 : 0.45
            }
            Text {
                textFormat: Text.PlainText
                visible: row.detail !== ""
                width: parent.width
                text: row.detail
                color: Theme.pMuted
                font.pixelSize: Theme.s(11)
                elide: Text.ElideRight
            }
        }
        Row {
            id: endRow
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            spacing: Theme.s(6)
            Text {
                textFormat: Text.PlainText
                anchors.verticalCenter: parent.verticalCenter
                visible: text !== ""
                text: row.value
                color: Theme.pMuted
                font.pixelSize: Theme.s(12)
                opacity: row.enabled ? 1 : 0.45
            }
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: row.expandable
                name: "chevronDown"
                size: Theme.s(13)
                color: Theme.pMuted
                rotation: row.expanded ? 180 : 0
            }
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: row.selected || row.tickSpace
                opacity: row.selected ? 1 : 0
                name: "check"
                size: Theme.s(15)
                color: Theme.link
            }
        }
    }
    background: Rectangle {
        radius: Theme.s(7)
        color: row.selected ? Theme.pPressed : row.down ? Theme.pPressed : row.hovered && row.enabled ? Theme.pHover : "transparent"
    }
}
