import QtQuick

// The app's button: an outlined panel button, or with `primary` the one
// filled accent button of a screen (Resume, Install). `iconName` puts an
// Icon before the words.
AbstractButton {
    id: control
    property bool primary: false
    property string iconName: ""
    // Centre the icon and words, for a button stretched wider than its words
    // (the full-width buttons of a phone's details page).
    property bool centered: false
    // A light buzz on a real tap (Android), not on finger-down: a scroll
    // that starts on it stays quiet (Tomer, 2026-12-14).
    onClicked: Theme.buzz("press")
    // A TV (mock-up 2026-12-13): bigger pills, and the focused one turns
    // white and grows a little, as the TV's tabs and rows.
    readonly property bool tvFocus: Theme.tenFoot && control.activeFocus
    scale: tvFocus ? 1.06 : 1
    Behavior on scale { enabled: Theme.animations; NumberAnimation { duration: 120 } }
    font.pixelSize: Theme.big ? Theme.s(16) : Theme.bodySize
    font.weight: Theme.big ? Font.Bold : Font.DemiBold
    implicitHeight: Theme.big ? Theme.s(46) : Theme.controlHeight
    // The side the icon is on is a little tighter.
    readonly property real iconSidePadding: Theme.s(Theme.big ? 23 : iconName !== "" && text !== "" ? 16 : 18)
    leftPadding: mirrored ? Theme.s(Theme.big ? 23 : 18) : iconSidePadding
    rightPadding: mirrored ? iconSidePadding : Theme.s(Theme.big ? 23 : 18)
    Accessible.name: text
    // The words get cut short (…) when the button is narrower than they are.
    contentItem: Item {
        readonly property real iconSize: Theme.big ? Theme.s(19) : Theme.s(16)
        readonly property real iconRoom: control.iconName !== "" ? iconSize + (label.visible ? Theme.s(Theme.big ? 10 : 8) : 0) : 0
        readonly property real start: control.centered ? Math.max(0, (width - implicitWidth) / 2) : 0
        implicitWidth: iconRoom + (label.visible ? label.implicitWidth : 0)
        implicitHeight: Math.max(Theme.s(16), label.implicitHeight)
        Icon {
            id: buttonIcon
            visible: control.iconName !== ""
            anchors { left: parent.left; leftMargin: parent.start; verticalCenter: parent.verticalCenter }
            name: control.iconName
            size: parent.iconSize
            color: label.color
        }
        PlainText {
            id: label
            anchors { left: parent.left; leftMargin: parent.start + parent.iconRoom; verticalCenter: parent.verticalCenter }
            width: Math.min(implicitWidth, parent.width - parent.iconRoom)
            visible: text !== ""
            text: control.text
            font: control.font
            color: control.tvFocus ? Theme.canvas : control.primary ? Theme.accentText : Theme.text
            opacity: control.enabled ? 1 : 0.45
            elide: Text.ElideRight
        }
    }
    background: Rectangle {
        implicitWidth: Theme.s(40)
        // A pill, filled, no outline (Gallery look); the keyboard ring stays.
        radius: height / 2
        color: control.tvFocus ? Theme.text : control.primary ? (control.down ? Qt.darker(Theme.accent, 1.15) : control.hovered ? Qt.lighter(Theme.accent, 1.08) : Theme.accent)
             : control.down ? Theme.fillPressed : control.hovered || control.checked ? Theme.fillHover : Theme.fill
        border.width: control.tvFocus ? 0 : control.visualFocus ? Theme.s(2) : control.checked ? 1 : 0
        border.color: control.visualFocus ? (control.primary ? Theme.text : Theme.accent) : Theme.accent
        opacity: control.enabled ? 1 : 0.6
    }
}
