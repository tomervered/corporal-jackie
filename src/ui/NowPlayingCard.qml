import QtQuick
import QtQuick.Controls.Basic
import "Format.js" as Format

// At the foot of the side bar while something plays behind the pages: what
// it is, how far in, and the way back to it.
Rectangle {
    id: card
    objectName: "nowPlaying"
    signal backRequested()
    height: nowColumn.implicitHeight + Theme.s(20)
    radius: Theme.s(8)
    color: Theme.raised
    border.color: Theme.line
    Column {
        id: nowColumn
        anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.s(10) }
        spacing: Theme.s(8)
        Text {
            textFormat: Text.PlainText
            width: parent.width
            text: session.loading && !session.hasMedia ? "Opening…" : session.paused ? "Paused" : "Playing"
            color: Theme.muted
            font.pixelSize: Theme.s(12)
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            text: session.title
            visible: text !== ""
            color: Theme.text
            font.pixelSize: Theme.s(14)
            font.weight: Font.DemiBold
            elide: Text.ElideRight
            maximumLineCount: 2
            wrapMode: Text.Wrap
        }
        // How far in, and how much is left.
        Column {
            width: parent.width
            spacing: Theme.s(4)
            visible: session.duration > 0
            Rectangle {
                objectName: "nowPlayingProgress"
                width: parent.width
                height: Theme.s(4)
                radius: Theme.s(2)
                color: Theme.line
                Rectangle {
                    width: parent.width * Math.min(1, session.position / Math.max(1, session.duration))
                    height: parent.height
                    radius: Theme.s(2)
                    color: Theme.accent
                }
            }
            Text {
                textFormat: Text.PlainText
                width: parent.width
                text: Format.time(session.position) + " / " + Format.time(session.duration)
                color: Theme.muted
                font.pixelSize: Theme.s(11)
                elide: Text.ElideRight
            }
        }
        AppButton {
            objectName: "backToVideo"
            width: parent.width
            font.pixelSize: Theme.smallSize + 1
            primary: true
            iconName: "play"
            text: "Back to video"
            onClicked: card.backRequested()
        }
    }
}
