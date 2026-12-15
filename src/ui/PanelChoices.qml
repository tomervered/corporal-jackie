import QtQuick

// A row of a player panel that opens its choices in place under it (speed,
// aspect ratio, subtitle size...). The panel keeps which one is open, so one
// closes when another opens. (A file of its own: as an inline component, its
// ids pointed at the last instance in the file on Qt 6.4.)
Column {
    id: choices
    property string key
    property string label
    property var options: []     // [[value, label], ...]
    property var current
    property bool open: false
    // The arrow that says the row opens (the Upscaler row has none: mock-up 15).
    property bool chevron: true
    signal picked(var value)
    signal toggled()
    width: parent ? parent.width : Theme.s(300)
    PanelRow {
        objectName: "choice-" + choices.key
        label: choices.label
        value: (choices.options.find(o => o[0] === choices.current) || [null, ""])[1]
        expandable: choices.chevron
        expanded: choices.open
        enabled: choices.enabled
        onClicked: choices.toggled()
    }
    Item {
        visible: choices.open
        width: parent.width
        height: visible ? optionColumn.implicitHeight + Theme.s(6) : 0
        Rectangle { x: Theme.s(10); y: Theme.s(2); width: 1; height: optionColumn.implicitHeight; color: Theme.pLine }
        Column {
            id: optionColumn
            x: Theme.s(18)
            y: Theme.s(2)
            width: parent.width - Theme.s(22)
            Repeater {
                model: choices.open ? choices.options : []
                PanelRow {
                    required property var modelData
                    // A phone and a TV: the size of their other rows.
                    implicitHeight: Theme.big ? Theme.s(38) : Theme.s(33)
                    fontSize: Theme.big ? Theme.s(15) : Theme.s(13)
                    label: modelData[1]
                    selected: modelData[0] === choices.current
                    tickSpace: true
                    onClicked: choices.picked(modelData[0])
                }
            }
        }
    }
}
