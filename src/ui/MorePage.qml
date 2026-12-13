import QtQuick
import QtQuick.Controls.Basic

// More, on a phone held upright: the pages the bottom tab bar has no room
// for (Add-ons, Local) and the ways to open something that is not in an
// add-on, each a big card (Gallery mock-up, 2026-12-13). Settings is the
// gear at the top right of every page (Tomer, 2026-12-13), not here.
Column {
    id: morePage
    required property Item nav   // the Pages: go(), openLinkRequested(), openFileRequested()
    function takeFocus() { addonsEntry.forceActiveFocus() }
    spacing: Theme.s(10)
    component MoreEntry: ItemDelegate {
        id: entry
        property string iconName
        width: morePage.width
        height: Theme.s(62)
        leftPadding: Theme.s(18); rightPadding: Theme.s(16)
        focusPolicy: Qt.StrongFocus
        Accessible.name: text
        onPressed: Theme.buzz("press")
        contentItem: Item {
            Icon { id: entryIcon; anchors.verticalCenter: parent.verticalCenter; name: entry.iconName; size: Theme.s(24); color: Theme.link }
            Text {
                textFormat: Text.PlainText
                anchors { left: entryIcon.right; leftMargin: Theme.s(16); right: chevron.left; rightMargin: Theme.s(8); verticalCenter: parent.verticalCenter }
                text: entry.text
                color: Theme.text
                font.pixelSize: Theme.s(17)
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Icon { id: chevron; anchors { right: parent.right; verticalCenter: parent.verticalCenter } name: "chevronRight"; size: Theme.s(18); color: Theme.muted }
        }
        background: Rectangle {
            radius: Theme.cardRadius
            color: entry.down ? Theme.fillPressed : entry.hovered ? Theme.fill : Theme.card
            border.width: entry.visualFocus ? Theme.s(2) : 0
            border.color: Theme.accent
        }
    }
    MoreEntry { id: addonsEntry; objectName: "moreAddons"; text: "Add-ons"; iconName: "addons"; onClicked: nav.go("addons") }
    MoreEntry { objectName: "moreLocal"; text: "Local"; iconName: "local"; onClicked: nav.go("folders") }
    MoreEntry { objectName: "moreLink"; text: "Open a link or magnet"; iconName: "link"; onClicked: nav.openLinkRequested() }
    MoreEntry { objectName: "moreFile"; text: "Open a file"; iconName: "file"; onClicked: nav.openFileRequested() }
    Muted { leftPadding: Theme.s(4); topPadding: Theme.s(12); text: "Version " + appVersion }
}
