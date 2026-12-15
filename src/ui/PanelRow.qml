import QtQuick
import QtQuick.Controls.Basic

// A row in a player card (chapters, tracks, playback settings): words on
// the left, a value or a key on the right. The picked row is filled in a
// dark shade of the accent with bold words (Gallery mock-ups 14 to 16), so
// it never looks like the row under the pointer. A list of choices that
// opens in place (PanelChoices) keeps its tick instead.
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
    property real fontSize: Theme.big ? Theme.s(16) : Theme.s(14)
    // A TV: under the remote's ring the row turns white with dark words.
    readonly property bool tvLook: Theme.tenFoot
    readonly property bool tvLit: Theme.playerFocus === row

    width: parent ? parent.width : Theme.s(300)
    implicitHeight: (detail !== "" ? Theme.s(48) : Theme.s(38)) + (Theme.big ? Theme.s(6) : 0)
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
                color: row.tvLit ? Theme.pCanvas : Theme.pText
                font.pixelSize: row.fontSize
                font.weight: row.selected ? Font.DemiBold : Font.Normal
                elide: Text.ElideRight
                opacity: row.enabled ? 1 : 0.45
            }
            Text {
                textFormat: Text.PlainText
                visible: row.detail !== ""
                width: parent.width
                text: row.detail
                color: row.tvLit ? Theme.mix(Theme.pCanvas, Theme.pText, 0.7) : Theme.pMuted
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
                color: row.tvLit ? Theme.mix(Theme.pCanvas, Theme.pText, 0.75)
                     : row.selected ? Theme.mix(Theme.pText, Theme.pPanel, 0.75) : Theme.pMuted
                font.pixelSize: row.fontSize - Theme.s(1)
                font.weight: row.selected ? Font.DemiBold : Font.Normal
                opacity: row.enabled ? 1 : 0.45
            }
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: row.expandable
                name: "chevronDown"
                size: Theme.s(13)
                color: row.tvLit ? Theme.pCanvas : Theme.pMuted
                rotation: row.expanded ? 180 : 0
            }
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                visible: row.tickSpace
                opacity: row.selected ? 1 : 0
                name: "check"
                size: Theme.s(15)
                color: row.tvLit ? Theme.pCanvas : Theme.link
            }
        }
    }
    background: Rectangle {
        radius: Theme.s(7)
        color: row.tvLit ? Theme.pText
             : row.selected ? Theme.mix(Theme.accent, Theme.pPanel, 0.22)
             : row.down ? Theme.pPressed : row.hovered && row.enabled ? Theme.pHover : "transparent"
    }
}
