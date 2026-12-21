import QtQuick
import QtQuick.Controls.Basic

// More, on a phone held upright: the pages the bottom tab bar has no room
// for (Add-ons, Local) and the ways to open something that is not in an
// add-on. Settings is the gear at the top right of every page (Tomer,
// 2026-12-13), not here.
Column {
    id: morePage
    required property Item nav   // the Pages: go(), openLinkRequested(), openFileRequested()
    function takeFocus() { addonsEntry.forceActiveFocus() }
    spacing: Theme.s(4)
    NavButton { id: addonsEntry; objectName: "moreAddons"; text: "Add-ons"; iconName: "addons"; onClicked: nav.go("addons") }
    NavButton { objectName: "moreLocal"; text: "Local"; iconName: "local"; onClicked: nav.go("folders") }
    NavButton { objectName: "moreLink"; text: "Open a link or magnet"; iconName: "link"; onClicked: nav.openLinkRequested() }
    NavButton { objectName: "moreFile"; text: "Open a file"; iconName: "file"; onClicked: nav.openFileRequested() }
    Muted { leftPadding: Theme.s(14); topPadding: Theme.s(12); text: "Version " + appVersion }
}
