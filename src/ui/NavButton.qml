import QtQuick
import QtQuick.Controls.Basic

// An entry in the side bar: an icon and a name. The page that shows has a
// raised background and a short accent bar inside its left edge (straight,
// not following the rounded corner). Compact (a narrow window): the icon
// alone, centred, with the name as a tooltip.
ItemDelegate {
    id: nav
    property string iconName
    property bool selected: false
    property bool compact: false
    width: parent ? parent.width : Theme.s(160)
    height: Theme.s(44)
    // Compact: centres the 19 px icon in the 40 px the compact side bar
    // leaves (64 less 12 on each side, Pages.qml). Not from `width`: that
    // makes a binding loop through implicitWidth.
    leftPadding: compact ? Math.round((Theme.s(40) - Theme.s(19)) / 2) : Theme.s(14)
    font.pixelSize: Theme.bodySize
    // Tab, the arrow keys, a remote and a gamepad reach it; a click does
    // not keep the focus on it.
    focusPolicy: Qt.TabFocus
    Accessible.name: text
    contentItem: Row {
        spacing: Theme.s(12)
        Icon {
            anchors.verticalCenter: parent.verticalCenter
            name: nav.iconName
            size: Theme.s(19)
            color: nav.selected || nav.hovered ? Theme.text : Theme.muted
        }
        Text {
            objectName: "navLabel"
            textFormat: Text.PlainText
            visible: !nav.compact
            anchors.verticalCenter: parent.verticalCenter
            width: nav.availableWidth - Theme.s(31)
            text: nav.text
            color: nav.selected || nav.hovered ? Theme.text : Theme.muted
            font: nav.font
            elide: Text.ElideRight
        }
    }
    // Its own tooltip, in the app's colours, as IconButton's.
    ToolTip {
        id: tipBox
        visible: Theme.tips && nav.compact && nav.hovered
        delay: 300
        text: nav.text
        contentItem: Text {
            textFormat: Text.PlainText
            text: tipBox.text
            color: Theme.text
            font.pixelSize: Theme.s(12)
        }
        background: Rectangle { radius: Theme.s(5); color: Theme.panel; border.color: Theme.line }
    }
    background: Rectangle {
        radius: Theme.radius
        color: nav.selected ? Theme.raised : nav.down ? Theme.pressed : nav.hovered ? Theme.hover : "transparent"
        border.width: nav.visualFocus ? Theme.s(2) : 0
        border.color: Theme.accent
        Rectangle {
            visible: nav.selected
            x: Theme.s(5)
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.s(3)
            height: Theme.s(18)
            radius: 1.5
            color: Theme.accent
        }
    }
}
