import QtQuick

// A row of gamepad buttons and what they do here ("A Select", "B Back"),
// in a soft pill. Shown only while a gamepad is connected (Tomer,
// 2026-12-13: never for a TV remote). The faces are Xbox's, which most
// pads on PC and Android follow: A green, B red, X blue, Y yellow; the
// shoulders, triggers, View and Menu as small grey keys.
Rectangle {
    id: hints
    // [{ button: "A", text: "Select" }, { button: "LB", button2: "RB", text: "Pages" }]
    property var hints: []
    property bool onPlayer: false
    width: row.implicitWidth + Theme.s(28)
    height: Theme.s(34)
    radius: height / 2
    color: onPlayer ? Theme.pOverlay : Theme.overlay
    border.color: onPlayer ? Theme.pLine : Theme.line

    readonly property var faces: ({ A: "#5fb246", B: "#d9473f", X: "#3c79d8", Y: "#e0b521" })

    component Key: Rectangle {
        required property string name
        readonly property bool face: hints.faces[name] !== undefined
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        width: face ? Theme.s(20) : Math.max(Theme.s(24), keyLabel.implicitWidth + Theme.s(10))
        height: Theme.s(20)
        radius: face ? width / 2 : Theme.s(5)
        color: face ? hints.faces[name] : (hints.onPlayer ? Theme.pRaised : Theme.raised)
        border.color: face ? "transparent" : (hints.onPlayer ? Theme.pLine : Theme.line)
        Text {
            id: keyLabel
            textFormat: Text.PlainText
            anchors.centerIn: parent
            text: parent.name
            color: parent.face ? "#ffffff" : (hints.onPlayer ? Theme.pText : Theme.text)
            font.pixelSize: parent.face ? Theme.s(12) : Theme.s(10)
            font.weight: Font.Bold
        }
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: Theme.s(18)
        Repeater {
            model: hints.hints
            Row {
                required property var modelData
                spacing: Theme.s(4)
                height: Theme.s(20)
                Key { name: modelData.button }
                Key { visible: modelData.button2 !== undefined; name: modelData.button2 ?? "" }
                Text {
                    textFormat: Text.PlainText
                    anchors.verticalCenter: parent.verticalCenter
                    leftPadding: Theme.s(3)
                    text: modelData.text
                    color: hints.onPlayer ? Theme.pText : Theme.text
                    font.pixelSize: Theme.s(13)
                }
            }
        }
    }
}
