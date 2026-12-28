import QtQuick

// A line of explanation in a player card.
PlainText {
    width: parent ? parent.width : implicitWidth
    leftPadding: Theme.s(10)
    rightPadding: Theme.s(10)
    bottomPadding: Theme.s(6)
    color: Theme.pText
    opacity: 0.75
    font.pixelSize: Theme.smallSize
    wrapMode: Text.WordWrap
}
