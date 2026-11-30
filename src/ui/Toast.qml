import QtQuick

// A short message on a dark rounded box over the video.
Rectangle {
    property alias text: label.text
    property alias fontSize: label.font.pixelSize
    property alias bold: label.font.bold
    width: label.implicitWidth + Theme.s(32)
    height: label.implicitHeight + Theme.s(18)
    radius: Theme.s(10)
    color: "#a0000000"
    Text {
        textFormat: Text.PlainText
        id: label
        anchors.centerIn: parent
        color: Theme.text
        font.pixelSize: Theme.s(18)
    }
}
