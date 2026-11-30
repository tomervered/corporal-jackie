import QtQuick
import QtQuick.Controls.Basic

// A panel that opens above the player bar (chapters, audio and subtitles,
// playback settings): a title, then its rows, which scroll inside it when
// they are too many. Clicks on it stay on it.
Rectangle {
    id: panel
    property string title
    property real maxHeight: Theme.s(535)
    // Extra parts under the scrolling rows (the subtitle timing).
    property alias footer: footerItem.data
    default property alias rows: body.data

    width: Theme.s(365)
    height: Math.min(maxHeight, header.height + body.implicitHeight + Theme.s(6) + footerItem.height + (footerItem.height > 0 ? Theme.s(12) : Theme.s(6)))
    radius: Theme.s(15)
    color: Theme.pPanel
    border.color: Qt.rgba(Theme.pText.r, Theme.pText.g, Theme.pText.b, 0.17)
    Accessible.role: Accessible.Pane
    Accessible.name: title

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: wheel => wheel.accepted = true }

    Text {
        id: header
        textFormat: Text.PlainText
        x: Theme.s(17)
        topPadding: Theme.s(16)
        bottomPadding: Theme.s(10)
        text: panel.title
        color: Theme.pText
        font.pixelSize: Theme.s(16)
        font.weight: Font.DemiBold
    }
    Flickable {
        id: flick
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: footerItem.top; bottomMargin: Theme.s(6) }
        contentHeight: body.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: flick.contentHeight > flick.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }
        Column {
            id: body
            x: Theme.s(7)
            width: flick.width - Theme.s(14) - (flick.contentHeight > flick.height + 1 ? Theme.s(8) : 0)
        }
    }
    Item {
        id: footerItem
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom; bottomMargin: height > 0 ? Theme.s(12) : Theme.s(6) }
        height: childrenRect.height
    }
}
