import QtQuick
import QtQuick.Controls.Basic

// One line in a list: a name, details under it, and how far it was watched.
ItemDelegate {
    id: rowItem
    property bool onPlayer: false   // over the video: the player\'s colours
    property string primary
    property string secondary
    property real progress: -1     // 0-1 shows a bar; 1 shows "Watched"
    // Controls at the right end of the row (a button), or none.
    property Component trailing: null
    width: ListView.view ? ListView.view.width : implicitWidth
    highlighted: ListView.isCurrentItem && ListView.view.activeFocus
    // Qt's Basic style gives 12 and 8, unscaled.
    padding: Theme.s(12)
    verticalPadding: Theme.s(8)
    contentItem: Item {
        implicitHeight: Math.max(texts.implicitHeight, trail.height)
        Column {
            id: texts
            width: parent.width - (trail.item ? trail.width + Theme.s(8) : 0)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.s(2)
            Text {
                textFormat: Text.PlainText
                width: parent.width
                text: rowItem.primary + (rowItem.progress >= 1 ? "   ✓ Watched" : "")
                color: rowItem.onPlayer ? Theme.pText : Theme.text
                font.pixelSize: Theme.s(14)
                elide: Text.ElideRight
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                visible: text !== ""
                text: rowItem.secondary
                color: rowItem.onPlayer ? Theme.pMuted : Theme.muted
                font.pixelSize: Theme.s(12)
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            Rectangle {
                visible: rowItem.progress > 0 && rowItem.progress < 1
                width: Math.min(Theme.s(200), parent.width); height: Theme.s(3); radius: 1
                color: rowItem.onPlayer ? Theme.pDivider : Theme.divider
                Rectangle { width: parent.width * Math.max(0, rowItem.progress); height: parent.height; color: Theme.accent }
            }
        }
        Loader {
            id: trail
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            sourceComponent: rowItem.trailing
        }
    }
    background: Rectangle {
        radius: Theme.s(6)
        color: rowItem.down ? (rowItem.onPlayer ? Theme.pPressed : Theme.pressed) : rowItem.highlighted ? (rowItem.onPlayer ? Theme.pRaised : Theme.raised)
             : rowItem.hovered ? (rowItem.onPlayer ? Theme.pHover : Theme.hover) : "transparent"
        border.color: rowItem.highlighted ? Theme.accent : "transparent"
    }
}
