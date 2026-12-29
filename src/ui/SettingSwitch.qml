import QtQuick

// An on/off setting. The whole card is the switch's target, so a finger or
// a TV pointer need not find the small knob.
SettingRow {
    id: toggle
    property bool checked
    signal toggled(bool on)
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
