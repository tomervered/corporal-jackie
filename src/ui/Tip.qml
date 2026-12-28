import QtQuick
import QtQuick.Templates as T

// A tooltip in the app's colours, centred above its parent (or beside it,
// `onRight`) while `shown`. Made only once it shows: a page has dozens of
// buttons, and few are ever pointed at.
Loader {
    id: tip
    property bool shown: false
    property string text
    property int delay: 500
    property bool onRight: false
    property bool onPlayer: false    // over the video: the player's colours
    anchors.fill: parent
    active: Theme.tips && shown && text !== ""
    sourceComponent: T.ToolTip {
        visible: tip.active
        delay: tip.delay
        x: tip.onRight ? (tip.LayoutMirroring.enabled ? -implicitWidth - Theme.s(6) : tip.width + Theme.s(6)) : (tip.width - implicitWidth) / 2
        y: tip.onRight ? (tip.height - implicitHeight) / 2 : -implicitHeight - 3
        implicitWidth: contentWidth + leftPadding + rightPadding
        implicitHeight: contentHeight + topPadding + bottomPadding
        margins: 6
        padding: 6
        closePolicy: T.Popup.CloseOnEscape | T.Popup.CloseOnPressOutsideParent | T.Popup.CloseOnReleaseOutsideParent
        contentItem: PlainText {
            text: tip.text
            color: tip.onPlayer ? Theme.pText : Theme.text
            font.pixelSize: Theme.s(12)
        }
        background: Rectangle {
            radius: Theme.s(5)
            color: tip.onPlayer ? Theme.pPanel : Theme.panel
            border.color: tip.onPlayer ? Theme.pLine : Theme.line
        }
    }
}
