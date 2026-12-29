import QtQuick

// More, on a phone held upright: the pages the bottom tab bar has no room
// for (Add-ons, Local) and the ways to open something that is not in an
// add-on, each a big card (Gallery mock-up, 2026-12-13). Settings is the
// gear at the top right of every page (Tomer, 2026-12-13), not here.
Column {
    id: morePage
    required property Item nav   // the Pages: go(), openLinkRequested(), openFileRequested()
    function takeFocus() { addonsEntry.forceActiveFocus() }
    spacing: Theme.s(9)
    component MoreEntry: ItemDelegate {
        id: entry
        property string iconName
        width: morePage.width
        // Big rows (phone mock-up 11b, 2026-12-13).
        height: Theme.s(73)
        leftPadding: Theme.s(mirrored ? 17 : 19); rightPadding: Theme.s(mirrored ? 19 : 17)
        focusPolicy: Qt.StrongFocus
        Accessible.name: text
        onClicked: Theme.buzz("press")   // on a real tap, not when a scroll starts here
        contentItem: Item {
            Icon { id: entryIcon; anchors { left: parent.left; verticalCenter: parent.verticalCenter } name: entry.iconName; size: Theme.s(30); color: Theme.accent }
            PlainText {
                anchors { left: entryIcon.right; leftMargin: Theme.s(17); right: chevron.left; rightMargin: Theme.s(8); verticalCenter: parent.verticalCenter }
                text: entry.text
                color: Theme.text
                font.pixelSize: Theme.s(17)
                font.weight: Font.Bold
                elide: Text.ElideRight
            }
            Icon { id: chevron; anchors { right: parent.right; verticalCenter: parent.verticalCenter } name: "chevronRight"; size: Theme.s(22); color: Theme.muted }
        }
        background: Rectangle {
            radius: Theme.s(15)
            color: entry.down ? Theme.fillPressed : entry.hovered ? Theme.fill : Theme.card
            border.width: entry.visualFocus && !Theme.quietFocus ? Theme.s(2) : 0
            border.color: Theme.accent
        }
    }
    MoreEntry { id: addonsEntry; objectName: "moreAddons"; text: qsTr("Add-ons"); iconName: "addons"; onClicked: nav.go("addons") }
    MoreEntry { objectName: "moreLiveTv"; visible: liveGuide.available; text: qsTr("Live TV"); iconName: "live"; onClicked: nav.go("liveTv") }
    MoreEntry { objectName: "moreLocal"; text: qsTr("Local"); iconName: "local"; onClicked: nav.go("folders") }
    MoreEntry { objectName: "moreLink"; text: qsTr("Open a link or magnet"); iconName: "link"; onClicked: nav.openLinkRequested() }
    MoreEntry { objectName: "moreFile"; text: qsTr("Open a file"); iconName: "file"; onClicked: nav.openFileRequested() }
    Muted { anchors.left: parent.left; leftPadding: Theme.s(4); rightPadding: leftPadding; topPadding: Theme.s(12); text: qsTr("Version %1").arg(appVersion) }
}
