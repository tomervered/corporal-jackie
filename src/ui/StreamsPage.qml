import QtQuick

// The ways to play an episode. A movie lists them on its details page.
Item {
    id: streamsPage
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    function takeFocus() { streamList.takeFocus() }

    StreamList {
        id: streamList
        nav: streamsPage.nav
        anchors.fill: parent
    }
}
