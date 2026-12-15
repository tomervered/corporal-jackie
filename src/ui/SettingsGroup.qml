import QtQuick
import QtQuick.Controls.Basic

// One category of Settings (Gallery look, 2026-12-13): its rows as cards,
// one under the other. SettingsPanel lists the categories (a column on the
// left on a wide window, a list to tap into on a phone) and shows the one
// picked; `expanded` is that one. `iconName` and `summary` are for the list.
Column {
    id: group
    property string title
    property string shortTitle: title   // the TV tab's word
    property string iconName: "settings"
    property string summary: ""
    property bool expanded: false
    // Groups a platform does not have (set false) stay out of the list.
    property bool available: true
    default property alias content: groupBody.data
    // The keyboard goes to the first control of the category.
    function focusHeader() { group.nextItemInFocusChain(true)?.forceActiveFocus() }
    width: parent ? parent.width : Theme.s(400)
    visible: expanded && available
    spacing: Theme.s(10)
    Text {
        textFormat: Text.PlainText
        visible: !Theme.tenFoot   // the TV tabs already name it
        text: group.title.toUpperCase()
        color: Theme.link
        font.pixelSize: Theme.s(12)
        font.weight: Font.DemiBold
        font.letterSpacing: Theme.s(1.5)
        bottomPadding: Theme.s(2)
    }
    Column {
        id: groupBody
        width: parent.width
        spacing: Theme.tenFoot ? Theme.s(7) : Theme.s(8)
    }
}
