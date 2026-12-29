import QtQuick

// An on/off setting. The whole card is the switch's target, so a finger or
// a TV pointer need not find the small knob. It shows and sets `store[key]`
// (preferences, "vibration"), or without those what `checked` says.
SettingRow {
    id: toggle
    property var store: null
    property string key
    property bool checked: store ? store[key] : false
    signal toggled(bool on)
    onToggled: on => { if (store) store[key] = on }
    tvValue: checked ? qsTr("On") : qsTr("Off")
    tvValueColor: checked ? Theme.link : Theme.muted
    tvValueStrong: checked
    tvChevron: false
    TapHandler {
        enabled: toggle.enabledHere
        onTapped: { Theme.buzz("press"); toggle.toggled(!toggle.checked) }
    }
    AppSwitch {
        enabled: toggle.enabledHere
        checked: toggle.checked
        Accessible.name: toggle.title
        onToggled: toggle.toggled(checked)
    }
}
