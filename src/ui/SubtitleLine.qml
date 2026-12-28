import QtQuick

// The subtitles where the video has a layer of its own under the app's
// window and the box's decoder fills it (Android TV, docs/NATIVE_VIDEO.md):
// mpv has nothing to draw them on there. Sized and placed as mpv does it:
// in units of a 720-line picture, letters 38, clear of the player's bar.
Item {
    id: line
    objectName: "subtitleLine"
    required property string text
    required property rect picture     // where the video shows, in this window
    readonly property real unit: Math.min(picture.height, parent ? parent.height : 0) / 720
    readonly property real outline: session.subtitleStyle.outline * unit
    visible: text !== ""
    anchors.fill: parent
    Rectangle {
        visible: session.subtitleStyle.background > 0
        anchors.centerIn: letters
        width: letters.contentWidth + 2 * Math.max(4, line.outline * 2)
        height: letters.contentHeight + 2 * Math.max(2, line.outline)
        color: Qt.rgba(0, 0, 0, session.subtitleStyle.background / 100)
    }
    // The outline: the line in black, eight times around. A new line is
    // drawn once; nothing here costs anything between two lines.
    Repeater {
        model: line.outline > 0 ? 8 : 0
        Text {
            required property int index
            textFormat: Text.PlainText
            x: letters.x + Math.round(Math.cos(index * Math.PI / 4) * line.outline)
            y: letters.y + Math.round(Math.sin(index * Math.PI / 4) * line.outline)
            width: letters.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.Wrap
            text: letters.text
            font: letters.font
            color: "black"
        }
    }
    Text {
        id: letters
        textFormat: Text.PlainText
        width: Math.round(parent.width * 0.9)
        x: Math.round((parent.width - width) / 2)
        y: Math.round(Math.min(line.picture.y + line.picture.height, parent.height) - 130 * line.unit - height)
        horizontalAlignment: Text.AlignHCenter
        wrapMode: Text.Wrap
        text: line.text
        font.family: session.subtitleStyle.font !== "" ? session.subtitleStyle.font : Qt.application.font.family
        font.pixelSize: Math.max(8, Math.round(38 * line.unit * session.subtitleScale))
        color: session.subtitleStyle.color
    }
}
