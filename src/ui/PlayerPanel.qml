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
    // A phone: the panel is a sheet at the screen's edge (ControlBar), as
    // tall as it may be when `fillHeight`, with bigger rows' room.
    property bool fillHeight: false
    property bool sheet: false
    // A back arrow before the title (a phone's More settings goes back to
    // the short sheet).
    property bool canGoBack: false
    signal backRequested()
    // Parts at the right of the title (the Episodes card's season).
    property alias headerRight: headerRightItem.data
    // An X at the top right (a TV and a phone: a remote or a finger needs a
    // way to close it besides Back; Tomer, 2026-12-15).
    property bool closable: false
    signal closeRequested()

    width: Theme.s(365)
    height: fillHeight ? maxHeight : Math.min(maxHeight, header.height + body.implicitHeight + Theme.s(6) + footerItem.height + (footerItem.height > 0 ? Theme.s(12) : Theme.s(6)))
    radius: Theme.s(16)
    color: Theme.pPanel
    border.color: Qt.rgba(Theme.pText.r, Theme.pText.g, Theme.pText.b, 0.17)
    Accessible.role: Accessible.Pane
    Accessible.name: title

    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: wheel => wheel.accepted = true }

    IconButton {
        id: backArrow
        visible: panel.canGoBack
        onPlayer: true
        x: Theme.s(6)
        anchors.verticalCenter: header.verticalCenter
        iconName: "arrowLeft"
        tip: "Back"
        onClicked: panel.backRequested()
    }
    Text {
        id: header
        textFormat: Text.PlainText
        x: panel.canGoBack ? backArrow.x + backArrow.width + Theme.s(4) : Theme.s(17)
        topPadding: Theme.s(16)
        bottomPadding: Theme.s(10)
        text: panel.title
        color: Theme.pText
        width: Math.min(implicitWidth, headerRightItem.x - x - Theme.s(8))
        font.pixelSize: panel.sheet ? Theme.s(19) : Theme.big ? Theme.s(18) : Theme.s(15)
        font.weight: Font.DemiBold
        elide: Text.ElideRight
    }
    IconButton {
        id: closeX
        objectName: "panelClose"
        visible: panel.closable
        onPlayer: true
        anchors { right: parent.right; rightMargin: Theme.s(8); verticalCenter: header.verticalCenter
                  verticalCenterOffset: (header.topPadding - header.bottomPadding) / 2 }
        width: Theme.big ? Theme.s(40) : Theme.s(34)
        height: width
        iconSize: Theme.big ? Theme.s(20) : Theme.s(18)
        iconName: "close"
        tip: "Close"
        onClicked: panel.closeRequested()
    }
    Item {
        id: headerRightItem
        anchors { right: panel.closable ? closeX.left : parent.right; rightMargin: panel.closable ? Theme.s(4) : Theme.s(12)
                  verticalCenter: header.verticalCenter
                  verticalCenterOffset: (header.topPadding - header.bottomPadding) / 2 }
        width: childrenRect.width
        height: childrenRect.height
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
