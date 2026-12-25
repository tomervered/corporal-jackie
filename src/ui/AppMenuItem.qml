import QtQuick
import QtQuick.Templates as T

T.MenuItem {
    id: item
    property bool compact: false
    implicitWidth: implicitContentWidth + leftPadding + rightPadding
    implicitHeight: Theme.s(compact ? 32 : 44)
    leftPadding: Theme.s(compact ? 10 : 16); rightPadding: leftPadding
    font.pixelSize: Theme.bodySize
    Keys.onReturnPressed: triggered()
    contentItem: Text {
        textFormat: Text.PlainText
        text: item.text
        font: item.font
        color: item.highlighted || item.activeFocus ? Theme.canvas : Theme.text
        opacity: item.enabled ? 1 : 0.45
        verticalAlignment: Text.AlignVCenter
    }
    background: Rectangle {
        radius: Theme.s(item.compact ? 6 : 8)
        color: item.highlighted || item.activeFocus ? Theme.text : "transparent"
    }
}
