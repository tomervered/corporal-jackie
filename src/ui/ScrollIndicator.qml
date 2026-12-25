import QtQuick
import QtQuick.Templates as T

// Where a short list is scrolled to: a hairline that shows while it moves.
T.ScrollIndicator {
    id: indicator
    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: implicitContentHeight + topPadding + bottomPadding
    padding: 2
    contentItem: Rectangle {
        implicitWidth: 2
        implicitHeight: 2
        color: Theme.line
        visible: indicator.size < 1
        opacity: indicator.active ? 0.75 : 0
        Behavior on opacity {
            enabled: Theme.animations && !indicator.active
            SequentialAnimation {
                PauseAnimation { duration: 450 }
                NumberAnimation { duration: 200 }
            }
        }
    }
}
