import QtQuick
import QtQuick.Templates as T

// A small menu of AppMenuItems, on a card. `compact`: a right-click menu,
// smaller than a list of choices for a remote or a finger.
T.Menu {
    id: menu
    property bool compact: false
    implicitWidth: Math.max(implicitBackgroundWidth, contentWidth + leftPadding + rightPadding)
    implicitHeight: contentHeight + topPadding + bottomPadding
    padding: Theme.s(compact ? 4 : 6)
    overlap: 1
    contentItem: ListView {
        implicitHeight: contentHeight
        model: menu.contentModel
        interactive: false
        currentIndex: menu.currentIndex
    }
    background: Rectangle { implicitWidth: Theme.s(menu.compact ? 150 : 280); radius: Theme.s(menu.compact ? 10 : 14); color: Theme.panel; border.color: Theme.line }
}
