import QtQuick

// The thin line between two groups of a card's rows.
Rectangle {
    x: Theme.s(4)
    width: parent.width - Theme.s(8)
    height: 1
    color: Theme.pDivider
}
