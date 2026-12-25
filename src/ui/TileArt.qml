import QtQuick

// The picture of a tile: its name while there is no picture, an outline
// when the pointer or the keyboard is on it, and on a TV light from the top
// left on the lifted one.
RoundedArtwork {
    id: art
    property string name
    property bool lit: false
    property bool lift: false
    property color lightEdge: "transparent"
    color: Theme.raised
    backdrop: Theme.canvas
    Behavior on scale { enabled: Theme.animations; NumberAnimation { duration: 140 } }
    Text {
        textFormat: Text.PlainText
        anchors { fill: parent; margins: Theme.s(12) }
        visible: art.status !== Image.Ready
        text: art.name
        color: Theme.text
        font.pixelSize: Theme.bodySize
        font.weight: Font.DemiBold
        wrapMode: Text.Wrap
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight
    }
    Rectangle {
        anchors.fill: parent
        z: 2
        radius: art.radius
        color: "transparent"
        border.width: Theme.s(2)
        border.color: Theme.accent
        opacity: art.lit && !Theme.tenFoot ? 1 : 0
        Behavior on opacity { enabled: Theme.animations; NumberAnimation { duration: 140 } }
    }
    Rectangle {
        anchors.fill: parent
        z: 2
        radius: Theme.posterEffects ? art.radius : 0
        visible: art.lift
        border.width: art.lightEdge.a > 0 ? 1 : 0
        border.color: art.lightEdge
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#38ffffff" }
            GradientStop { position: 0.45; color: "#00ffffff" }
        }
    }
}
