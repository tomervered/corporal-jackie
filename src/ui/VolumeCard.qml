import QtQuick

// Volume (a computer): a narrow card with the level and a slider to
// 150%, the knob a dot in the accent; it catches at 100% (mock-up 13).
Rectangle {
    id: card
    required property Item bar   // the ControlBar
    objectName: "volumePanel"
    visible: bar.openPanel === "volume" && bar.desktop
    width: Theme.s(54)
    height: Theme.s(186)
    radius: Theme.s(14)
    color: Theme.pPanel
    border.color: Theme.fade(Theme.pText, 0.12)
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }
    WheelHandler { onWheel: event => bar.nudgeVolume(event.angleDelta.y) }

    Text {
        id: volumeValue
        textFormat: Text.PlainText
        anchors { top: parent.top; topMargin: Theme.s(11); horizontalCenter: parent.horizontalCenter }
        text: Math.round(volumeSlider.pressed ? volumeSlider.value : bar.shownVolume) + "%"
        color: Theme.pText
        font.pixelSize: Theme.s(12)
        font.weight: Font.DemiBold
    }
    Slider {
        id: volumeSlider
        objectName: "volumeSlider"
        orientation: Qt.Vertical
        anchors { top: volumeValue.bottom; topMargin: Theme.s(8); bottom: parent.bottom; bottomMargin: Theme.s(10); horizontalCenter: parent.horizontalCenter }
        width: Theme.s(30)
        // No padding of its own: the knob can go to either end, and the
        // line runs from the knob's middle at the top to its middle at
        // the bottom, so the knob is on the line's end at 0 and at 150%.
        padding: 0
        readonly property real knobSize: Theme.s(15)
        from: 0; to: session.maxVolume
        stepSize: 1
        value: session.muted ? 0 : session.volume
        focusPolicy: Qt.NoFocus
        onMoved: {
            session.volume = Math.abs(value - 100) < 3 ? 100 : value
            if (session.muted) session.muted = false
        }
        Accessible.name: "Player Volume"
        Accessible.description: Math.round(session.volume) + "%"
        background: Item {
            x: volumeSlider.leftPadding + volumeSlider.availableWidth / 2 - width / 2
            y: volumeSlider.topPadding + volumeSlider.knobSize / 2
            width: Theme.s(4)
            height: volumeSlider.availableHeight - volumeSlider.knobSize
            Rectangle { anchors.fill: parent; radius: Theme.s(2); color: Theme.pLine }
            Rectangle {
                anchors.bottom: parent.bottom
                width: parent.width
                height: (1 - volumeSlider.visualPosition) * parent.height
                radius: Theme.s(2)
                color: Theme.accent
            }
        }
        handle: SliderKnob {
            x: volumeSlider.leftPadding + volumeSlider.availableWidth / 2 - width / 2
            y: volumeSlider.topPadding + volumeSlider.visualPosition * (volumeSlider.availableHeight - height)
            width: volumeSlider.knobSize
            scale: volumeSlider.pressed ? 1.15 : 1
        }
    }
}
