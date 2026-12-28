import QtQuick

// Playback and window keys, grouped in a scrollable sheet over the video.
Rectangle {
    id: sheet
    signal closeRequested()

    // [group, [[what it does, keys], ...]]
    readonly property var groups: [
        ["Playback", [
            ["Play / pause", "Space · P"],
            ["2× speed while held", "Hold Space"],
            ["Seek 5 seconds", "← / →"],
            ["Volume", "↑ / ↓"],
            ["Fine seek", "Shift + arrows"],
            ["Previous / next chapter", "PgDn / PgUp"],
            ["Slower / faster", "[ / ]"],
            ["Normal speed", "Backspace"],
            ["Half / double speed", "{ / }"],
            ["Frame forward / back", ". / ,"],
            ["Show position", "O"],
            ["A–B repeat", "L"],
            ["Loop file", "Shift + L"]]],
        ["Audio and subtitles", [
            ["Volume down / up", "9 / 0"],
            ["Mute", "M"],
            ["Next subtitle / audio track", "J / #"],
            ["Toggle subtitles", "V"],
            ["Earlier / later subtitles", "Z / X"],
            ["Move subtitles up / down", "R / T"],
            ["Subtitle size", "Shift + G / F"],
            ["Audio delay", "Ctrl + + / −"],
            ["Track list", "F9"]]],
        ["Picture and window", [
            ["Full screen", "F"],
            ["Close panel / leave full screen", "Esc"],
            ["Close video", "Q"],
            ["Original / crop / fit to screen", "A"],
            ["Aspect ratio", "Shift + A"],
            ["Zoom", "W / E"],
            ["Picture adjustments", "1–8"],
            ["Hardware decoding", "Ctrl + H"],
            ["Screenshot", "S"],
            ["Diagnostics", "I"]]]
    ]
    readonly property int columns: width >= 620 ? 2 : 1

    width: Math.min(Theme.s(680), parent.width - Theme.s(32))
    height: Math.min(header.height + body.implicitHeight + Theme.s(16), Theme.s(420), parent.height - Theme.s(112))
    radius: Theme.s(15)
    color: Theme.pPanel
    border.color: Theme.fade(Theme.pText, 0.2)
    Accessible.role: Accessible.Dialog
    Accessible.name: "Keyboard shortcuts"
    // Clicks on the sheet stay here (they would pause the video).
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons }

    Item {
        id: header
        anchors { left: parent.left; right: parent.right; top: parent.top }
        height: Theme.s(48)
        Text {
            textFormat: Text.PlainText
            anchors { left: parent.left; leftMargin: Theme.s(20); verticalCenter: parent.verticalCenter }
            text: "Keyboard shortcuts"
            color: Theme.pText
            font.pixelSize: Theme.headingSize
            font.weight: Font.DemiBold
        }
        IconButton {
            onPlayer: true
            objectName: "closeShortcuts"
            anchors { right: parent.right; rightMargin: Theme.s(10); verticalCenter: parent.verticalCenter }
            iconName: "close"
            iconSize: Theme.s(18)
            tip: "Close keyboard shortcuts"
            onClicked: sheet.closeRequested()
        }
    }

    Flickable {
        id: flick
        anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; bottomMargin: Theme.s(14) }
        contentHeight: body.implicitHeight
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar { policy: flick.contentHeight > flick.height ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff }

        Grid {
            id: body
            x: Theme.s(16)
            width: flick.width - Theme.s(32) - (flick.contentHeight > flick.height ? Theme.s(10) : 0)
            columns: sheet.columns
            columnSpacing: Theme.s(20)
            readonly property real columnWidth: (width - (columns - 1) * columnSpacing) / columns
            // Two columns: Playback on the left, the other two on the right.
            Repeater {
                model: sheet.columns === 2 ? [[sheet.groups[0]], sheet.groups.slice(1)]
                     : [sheet.groups]
                Column {
                    required property var modelData
                    width: body.columnWidth
                    spacing: Theme.s(12)
                    Repeater {
                        model: parent.modelData
                        Column {
                            required property var modelData
                            width: body.columnWidth
                            Text {
                                textFormat: Text.PlainText
                                text: parent.modelData[0]
                                color: Theme.pMuted
                                font.pixelSize: Theme.smallSize
                                font.weight: Font.DemiBold
                                bottomPadding: Theme.s(6)
                            }
                            Repeater {
                                model: parent.modelData[1]
                                Item {
                                    id: keyRow
                                    required property var modelData
                                    width: body.columnWidth
                                    height: Theme.s(27)
                                    Text {
                                        textFormat: Text.PlainText
                                        anchors { left: parent.left; right: cap.left; rightMargin: Theme.s(10); verticalCenter: parent.verticalCenter }
                                        text: keyRow.modelData[0]
                                        color: Theme.pText
                                        font.pixelSize: Theme.s(14)
                                        elide: Text.ElideRight
                                    }
                                    Rectangle {
                                        id: cap
                                        anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                                        width: capText.implicitWidth + Theme.s(14)
                                        height: Theme.s(24)
                                        radius: Theme.s(5)
                                        color: Theme.pCanvas
                                        border.color: Theme.pLine
                                        Text {
                                            id: capText
                                            textFormat: Text.PlainText
                                            anchors.centerIn: parent
                                            text: keyRow.modelData[1]
                                            color: Theme.pText
                                            font.family: "monospace"
                                            font.pixelSize: Theme.s(12)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
