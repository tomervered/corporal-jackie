import QtQuick
import QtQuick.Controls.Basic

// A round icon-only button with a tooltip, and the tooltip's words as its
// accessible name. On the player bar it never takes keyboard focus (Space
// must pause, not press it again): set `takesFocus` elsewhere.
ToolButton {
    id: control
    property string iconName
    property string tip
    property real iconSize: Theme.s(20)
    property bool takesFocus: false
    property bool active: false        // its menu is open, or it is switched on
    property bool onPlayer: false      // over the video: the player's colours
    property bool tipOnRight: false    // the tip beside the button, not above it
    property bool plain: false         // only the icon: no round highlight (the keyboard ring stays)
    // A TV's player (a card's X or Back arrow): under the remote's ring it
    // turns white with a dark icon, as every player control there.
    readonly property bool tvLook: onPlayer && Theme.tenFoot
    readonly property bool tvLit: tvLook && Theme.playerFocus === control
    property color iconColor: onPlayer ? Theme.pText : Theme.text
    // A phone's player buttons: shrink a little while pressed and buzz.
    property bool touch: false
    scale: touch && down ? 0.9 : 1
    Behavior on scale { enabled: control.touch; NumberAnimation { duration: 90 } }
    onClicked: if (touch) Theme.buzz("press")   // a real tap, not finger-down (scrolling)
    focusPolicy: takesFocus ? Qt.StrongFocus : Qt.NoFocus
    implicitWidth: Theme.s(40)
    implicitHeight: Theme.s(40)
    padding: 0
    Accessible.name: tip
    // Its own tooltip, in the app's colours (the attached one takes the
    // system's, which can come out brown on Windows).
    ToolTip {
        id: tipBox
        visible: Theme.tips && control.hovered && control.tip !== ""
        delay: 500
        text: control.tip
        // Otherwise where the Basic style puts it: centred above.
        x: control.tipOnRight ? control.width + Theme.s(6) : (control.width - implicitWidth) / 2
        y: control.tipOnRight ? (control.height - implicitHeight) / 2 : -implicitHeight - 3
        contentItem: Text {
            textFormat: Text.PlainText
            text: tipBox.text
            color: control.onPlayer ? Theme.pText : Theme.text
            font.pixelSize: Theme.s(12)
        }
        background: Rectangle {
            radius: Theme.s(5)
            color: control.onPlayer ? Theme.pPanel : Theme.panel
            border.color: control.onPlayer ? Theme.pLine : Theme.line
        }
    }
    contentItem: Item {
        Icon {
            anchors.centerIn: parent
            name: control.iconName
            size: control.iconSize
            color: control.tvLit ? Theme.pCanvas : control.active ? Theme.accent : control.iconColor
            opacity: control.enabled ? 1 : 0.4
            scale: control.down ? 0.92 : 1
            Behavior on scale { NumberAnimation { duration: 90 } }
        }
    }
    background: Rectangle {
        radius: width / 2
        color: control.tvLit ? Theme.pText
             : control.plain ? "transparent"
             : control.down ? (control.onPlayer ? Theme.pPressed : Theme.pressed)
             : control.hovered || control.active ? (control.onPlayer ? Theme.pHover : Theme.hover) : "transparent"
        border.width: control.visualFocus ? Theme.s(2) : 0
        border.color: Theme.accent
    }
}
