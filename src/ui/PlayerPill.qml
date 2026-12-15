import QtQuick
import QtQuick.Controls.Basic

// A pill in the player's cards (Gallery mock-ups 14 and 15): the tabs of
// Audio & subtitles, the Timing row's Earlier, Later and Reset, and the
// Speed and Picture choices. Picked: the accent with dark words, as the
// pages' chips and tabs (Tomer, 2026-12-15: white looked like the TV's
// focus); not picked: a dark pill with muted words. A TV's ringed pill
// turns white. It never takes the keyboard focus
// (Space must pause); a gamepad reaches it through the bar's ring.
AbstractButton {
    id: pill
    property bool selected: false
    property real fontSize: Theme.big ? Theme.s(15) : Theme.s(13)
    // Speed and Picture: as wide as the row gives it; the words shrink to
    // fit rather than wrap, so the choices stay on one line at any size.
    property bool fitText: false
    readonly property bool tvLook: Theme.tenFoot
    readonly property bool tvLit: Theme.playerFocus === pill
    focusPolicy: Qt.NoFocus
    hoverEnabled: Theme.tips
    implicitHeight: Theme.big ? Theme.s(36) : Theme.s(31)
    implicitWidth: label.implicitWidth + leftPadding + rightPadding
    leftPadding: Theme.s(13)
    rightPadding: Theme.s(13)
    Accessible.name: text
    Accessible.role: Accessible.Button
    Accessible.checkable: true
    Accessible.checked: selected
    onClicked: Theme.buzz("press")
    scale: down ? 0.96 : 1
    Behavior on scale { NumberAnimation { duration: 80 } }

    contentItem: Text {
        id: label
        textFormat: Text.PlainText
        text: pill.text
        font.pixelSize: pill.fontSize
        font.weight: pill.selected ? Font.DemiBold : Font.Medium
        fontSizeMode: pill.fitText ? Text.HorizontalFit : Text.FixedSize
        minimumPixelSize: Theme.s(9)
        color: pill.tvLit ? Theme.pCanvas : pill.selected ? Theme.accentText
             : pill.hovered || pill.down ? Theme.pText : Theme.mix(Theme.pText, Theme.pPanel, 0.62)
        opacity: pill.enabled ? 1 : 0.45
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: pill.fitText ? Text.ElideNone : Text.ElideRight
    }
    background: Rectangle {
        radius: height / 2
        color: pill.tvLit ? Theme.pText : pill.selected ? Theme.accent
             : pill.down ? Theme.mix(Theme.pText, Theme.pPanel, 0.2)
             : pill.hovered ? Theme.mix(Theme.pText, Theme.pPanel, 0.15)
             : Theme.mix(Theme.pText, Theme.pPanel, 0.1)
    }
}
