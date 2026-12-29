import QtQuick
import "Format.js" as Format

// The player's seek bar: the chapters as pieces, how far a torrent has
// loaded (a TV), the A-B range, and the time under the pointer or, on a TV,
// in a bubble. ControlBar.qml places it.
Slider {
    id: seek
    required property Item bar   // the ControlBar
    objectName: "seekBar"
    from: 0
    to: Math.max(1, session.duration)
    value: pressed ? value : session.position
    focusPolicy: Qt.NoFocus
    onMoved: session.seek(value)
    Accessible.name: qsTr("Playback Position")
    Accessible.description: qsTr("%1 of %2").arg(Format.time(session.position)).arg(Format.time(session.duration))
    HoverHandler { id: seekHover }

    // The chapter a time falls in, or -1.
    function chapterAt(t) {
        const list = bar.chapterList
        let found = -1
        for (let i = 0; i < list.length; ++i)
            if (list[i].start <= t) found = i
        return found
    }
    readonly property real hoverTime: seekHover.hovered
        ? Math.max(0, Math.min(1, (seekHover.point.position.x - leftPadding) / availableWidth)) * to : 0
    // A TV: how far the torrent has fetched ahead, lighter than the
    // played part (mock-up 13).
    readonly property real bufferedTo: session.duration > 0 && session.streamBufferedSeconds > 0
        ? Math.min(1, (session.position + session.streamBufferedSeconds) / session.duration) : 0

    background: Item {
        x: seek.leftPadding
        y: seek.topPadding + seek.availableHeight / 2 - height / 2
        width: seek.availableWidth
        height: bar.tv ? Theme.s(6) : bar.phone ? Theme.s(5)
              : seekHover.hovered || seek.pressed ? Theme.s(5) : Theme.s(4)
        Behavior on height { enabled: Theme.animations; NumberAnimation { duration: 100 } }
        // The track in pieces, one per chapter, with a thin gap where
        // each chapter starts (Tomer, 2026-12-15: every chapter, as gaps,
        // not ticks over the bar). No chapters: one piece.
        Repeater {
            id: pieces
            // Crowded (pieces under 16 px on average): a hairline gap, so a
            // hundred chapters still read as a bar, not a dotted line.
            readonly property real gap: bar.chapterGaps.length === 0 ? 0
                : parent.width / (bar.chapterGaps.length + 1) < Theme.s(16) ? 1 : Math.max(1, Theme.s(2))
            model: bar.chapterGaps.length + 1
            Item {
                id: piece
                required property int index
                readonly property real from: index === 0 ? 0 : bar.chapterGaps[index - 1]
                readonly property real to: index === bar.chapterGaps.length ? 1 : bar.chapterGaps[index]
                readonly property real startX: from * parent.width + (index === 0 ? 0 : pieces.gap / 2)
                readonly property real endX: to * parent.width - (index === bar.chapterGaps.length ? 0 : pieces.gap / 2)
                // Square-ish cuts: rounded pieces would read as a dotted line.
                readonly property real round: pieces.gap > 0 ? Math.min(Theme.s(1), height / 2) : height / 2
                function filled(fraction) { return Math.max(0, Math.min(width, fraction * parent.width - x)) }
                x: startX
                width: Math.max(1, endX - startX)
                height: parent.height
                Rectangle {
                    anchors.fill: parent
                    radius: piece.round
                    color: bar.tv ? Theme.fade(Theme.pText, 0.22) : Theme.pLine
                }
                Rectangle {
                    visible: bar.tv && seek.bufferedTo > seek.visualPosition && width > 0
                    width: piece.filled(seek.bufferedTo)
                    height: parent.height
                    radius: piece.round
                    color: Theme.fade(Theme.pText, 0.45)
                }
                Rectangle {
                    visible: width > 0
                    width: piece.filled(seek.visualPosition)
                    height: parent.height
                    radius: piece.round
                    color: bar.tv ? Theme.pText : Theme.accent
                }
            }
        }
        // A-B repeat range
        Rectangle {
            visible: session.abLoopA >= 0 && session.duration > 0
            x: (session.abLoopA / Math.max(1, session.duration)) * parent.width
            width: session.abLoopB >= 0 ? ((session.abLoopB - session.abLoopA) / Math.max(1, session.duration)) * parent.width : Theme.s(2)
            y: parent.height + Theme.s(3)
            height: Theme.s(3)
            color: Theme.pText
            opacity: 0.8
        }
    }
    handle: SliderKnob {
        visible: !bar.tv   // a TV shows the time in a bubble instead
        x: seek.leftPadding + seek.visualPosition * seek.availableWidth - width / 2
        y: seek.topPadding + seek.availableHeight / 2 - height / 2
        width: bar.phone ? Theme.s(18) : seekHover.hovered || seek.pressed ? Theme.s(15) : Theme.s(13)
        Behavior on width { enabled: Theme.animations; NumberAnimation { duration: 100 } }
    }
    // A TV: the time played, in a white bubble over where it is.
    Rectangle {
        objectName: "tvTimeBubble"
        visible: bar.tv && session.duration > 0
        x: Math.max(0, Math.min(seek.width - width, seek.leftPadding + seek.visualPosition * seek.availableWidth - width / 2))
        y: seek.background.y - height - Theme.s(12)
        width: bubbleText.implicitWidth + Theme.s(28)
        height: bubbleText.implicitHeight + Theme.s(8)
        radius: Theme.s(6)
        color: Theme.pText
        PlainText {
            id: bubbleText
            anchors.centerIn: parent
            text: bar.playedTime
            color: Theme.pCanvas
            font.pixelSize: Theme.s(16)
            font.weight: Font.Bold
        }
    }
    // The time (and chapter) under the pointer.
    Rectangle {
        visible: seekHover.hovered && session.duration > 0 && !bar.tv
        x: Math.max(0, Math.min(seek.width - width, seekHover.point.position.x - width / 2))
        y: -height - Theme.s(4)
        width: hoverText.implicitWidth + Theme.s(14)
        height: hoverText.implicitHeight + Theme.s(8)
        radius: Theme.s(4)
        color: Theme.pPanel
        border.color: Theme.pLine
        PlainText {
            id: hoverText
            anchors.centerIn: parent
            text: {
                const i = seek.chapterAt(seek.hoverTime)
                const c = i >= 0 ? bar.chapterList[i] : null
                return Format.time(seek.hoverTime) + (c ? "  ·  " + (c.title || qsTr("Chapter %1").arg(i + 1)) : "")
            }
            color: Theme.pText
            font.pixelSize: Theme.s(12)
        }
    }
}
