import QtQuick

// The ways to play an episode. A movie lists them on its details page.
Column {
    id: streamsPage
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    function takeFocus() { streamList.takeFocus() }

    spacing: Theme.s(8)
    StreamList {
        id: streamList
        nav: streamsPage.nav
        width: parent.width
        height: parent.height - y
    }
}
