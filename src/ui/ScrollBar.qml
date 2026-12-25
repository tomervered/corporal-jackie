import QtQuick
import QtQuick.Templates as T

// A thin scroll bar that shows while the page moves or the mouse is on it,
// then fades.
T.ScrollBar {
    id: bar
    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: implicitContentHeight + topPadding + bottomPadding
    padding: 2
    visible: policy !== T.ScrollBar.AlwaysOff
    minimumSize: orientation === Qt.Horizontal ? height / width : width / height
    contentItem: Rectangle {
        implicitWidth: bar.interactive ? 6 : 2
        implicitHeight: bar.interactive ? 6 : 2
        radius: width / 2
        color: Theme.line
        opacity: 0
        states: State {
            name: "active"
            when: bar.policy === T.ScrollBar.AlwaysOn || (bar.active && bar.size < 1)
            PropertyChanges { target: bar.contentItem; opacity: 0.75 }
        }
        transitions: Transition {
            from: "active"
            SequentialAnimation {
                PauseAnimation { duration: 450 }
                NumberAnimation { property: "opacity"; duration: 200 }
            }
        }
    }
}
