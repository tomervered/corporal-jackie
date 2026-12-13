import QtQuick
import QtQuick.Controls.Basic

// More, on a phone held upright: the pages the bottom tab bar has no room
// for (Add-ons, Local, Settings), and the version.
Column {
    id: morePage
    required property Item nav   // the Pages: go(), settingsRequested()
    function takeFocus() { addonsEntry.forceActiveFocus() }
    spacing: Theme.s(4)
    NavButton { id: addonsEntry; objectName: "moreAddons"; text: "Add-ons"; iconName: "addons"; onClicked: nav.go("addons") }
    NavButton { objectName: "moreLocal"; text: "Local"; iconName: "local"; onClicked: nav.go("folders") }
    NavButton { objectName: "moreSettings"; text: "Settings"; iconName: "settings"; onClicked: nav.settingsRequested() }
    Muted { leftPadding: Theme.s(14); topPadding: Theme.s(12); text: "Version " + appVersion }
}
