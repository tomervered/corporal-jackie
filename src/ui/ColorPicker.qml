import QtQuick

// "Pick a color": a square of strength and brightness, a bar of hues, and
// the colour's hex code to type or copy. The arrow keys work in the square
// and on the bar. `picked` on OK.
Popup {
    id: picker
    signal picked(color color)
    // The colour as hue, saturation and value, 0-1: a grey has no hue of its
    // own, and this keeps the bar where the person left it.
    property real hue: 0
    property real saturation: 0
    property real value: 0
    readonly property color color: Qt.hsva(hue, saturation, value, 1)

    function show(start) {
        take(start)
        open()
    }
    function take(c) {
        if (c.hsvHue >= 0) hue = c.hsvHue
        saturation = c.hsvSaturation
        value = c.hsvValue
    }
    function clamped(x) { return Math.max(0, Math.min(1, x)) }

    modal: true
    focus: true
    padding: Theme.s(20)
    background: Rectangle { radius: Theme.s(18); color: Theme.panel; border.color: Theme.divider }
    onOpened: square.forceActiveFocus()

    component Knob: Rectangle {
        width: Theme.s(16); height: width; radius: width / 2
        color: "transparent"
        border { width: Theme.s(2); color: "white" }
        Rectangle { anchors { fill: parent; margins: -1 } radius: width / 2; color: "transparent"; border.color: "#80000000" }
    }
    // A coloured area that takes the mouse and the arrow keys.
    component Area: Item {
        id: area
        signal placed(real x, real y)         // 0-1 across and down
        signal stepped(int right, int down)   // an arrow key
        activeFocusOnTab: true
        Keys.onLeftPressed: stepped(-1, 0)
        Keys.onRightPressed: stepped(1, 0)
        Keys.onUpPressed: stepped(0, -1)
        Keys.onDownPressed: stepped(0, 1)
        MouseArea {
            anchors.fill: parent
            preventStealing: true
            function place(mouse) { area.placed(picker.clamped(mouse.x / width), picker.clamped(mouse.y / height)) }
            onPressed: mouse => { area.forceActiveFocus(); place(mouse) }
            onPositionChanged: mouse => place(mouse)
        }
        Rectangle {
            anchors { fill: parent; margins: -Theme.s(4) }
            radius: Theme.s(4)
            color: "transparent"
            border { width: Theme.s(2); color: Theme.accent }
            visible: area.activeFocus
        }
    }

    Column {
        spacing: Theme.s(14)
        PlainText {
            anchors.left: parent.left
            text: qsTr("Pick a color")
            color: Theme.text
            font.pixelSize: Theme.s(18)
            font.weight: Font.Bold
        }
        Area {
            id: square
            objectName: "colorSquare"
            width: Theme.s(280); height: Theme.s(180)
            Accessible.name: qsTr("Saturation and brightness")
            onPlaced: (x, y) => { picker.saturation = x; picker.value = 1 - y }
            onStepped: (right, down) => {
                picker.saturation = picker.clamped(picker.saturation + right * 0.02)
                picker.value = picker.clamped(picker.value - down * 0.02)
            }
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0; color: "white" }
                    GradientStop { position: 1; color: Qt.hsva(picker.hue, 1, 1, 1) }
                }
            }
            Rectangle {
                anchors.fill: parent
                gradient: Gradient {
                    GradientStop { position: 0; color: "transparent" }
                    GradientStop { position: 1; color: "black" }
                }
            }
            Knob { x: picker.saturation * parent.width - width / 2; y: (1 - picker.value) * parent.height - height / 2 }
        }
        Area {
            id: hueBar
            objectName: "colorHue"
            width: square.width; height: Theme.s(16)
            Accessible.name: qsTr("Hue")
            onPlaced: x => picker.hue = x
            onStepped: right => picker.hue = picker.clamped(picker.hue + right / 180)
            Rectangle {
                anchors.fill: parent
                radius: height / 2
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0 / 6; color: "#ff0000" }
                    GradientStop { position: 1 / 6; color: "#ffff00" }
                    GradientStop { position: 2 / 6; color: "#00ff00" }
                    GradientStop { position: 3 / 6; color: "#00ffff" }
                    GradientStop { position: 4 / 6; color: "#0000ff" }
                    GradientStop { position: 5 / 6; color: "#ff00ff" }
                    GradientStop { position: 6 / 6; color: "#ff0000" }
                }
            }
            Knob { x: picker.hue * parent.width - width / 2; anchors.verticalCenter: parent.verticalCenter }
        }
        Row {
            anchors.left: parent.left
            spacing: Theme.s(10)
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.s(38); height: width; radius: Theme.s(8)
                color: picker.color
                border.color: Theme.line
            }
            AppField {
                id: hex
                objectName: "colorHex"
                width: square.width - Theme.s(48)
                Accessible.name: qsTr("Hex code")
                maximumLength: 7
                validator: RegularExpressionValidator { regularExpression: /#?[0-9a-fA-F]{6}/ }
                onTextEdited: if (acceptableInput) picker.take(Qt.color("#" + text.replace("#", "")))
                onAccepted: okButton.clicked()
                // Follows the square and the bar, but not while it is typed in.
                Binding { target: hex; property: "text"; value: picker.color.toString(); when: !hex.activeFocus; restoreMode: Binding.RestoreNone }
            }
        }
        Row {
            anchors.right: parent.right
            spacing: Theme.s(8)
            AppButton { text: qsTr("Cancel"); onClicked: picker.close() }
            AppButton { id: okButton; objectName: "colorOk"; primary: true; text: qsTr("OK"); onClicked: { picker.picked(picker.color); picker.close() } }
        }
    }
}
