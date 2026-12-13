import QtQuick

// A row of Settings: a card with the setting's name (and a line on what it
// does) on the left and its control on the right. A wide control (the
// palettes) on a narrow page goes under the words, so they are not
// squeezed into a column of single words.
Item {
    id: row
    property string title
    property string detail
    property bool enabledHere: true
    default property alias control: controlSlot.data
    readonly property real pad: Theme.s(18)
    readonly property bool stacked: controlSlot.width > (width - 2 * pad) * 0.5
    width: parent ? parent.width : Theme.s(400)
    height: stacked ? pad + texts.implicitHeight + Theme.s(12) + controlSlot.height + pad
                    : Math.max(controlSlot.childrenRect.height, texts.implicitHeight) + 2 * Theme.s(16)
    opacity: enabledHere ? 1 : 0.5
    Rectangle {
        anchors.fill: parent
        radius: Theme.cardRadius
        color: Theme.card
    }
    Column {
        id: texts
        anchors { left: parent.left; right: row.stacked ? parent.right : controlSlot.left
                  leftMargin: row.pad; rightMargin: row.stacked ? row.pad : Theme.s(22) }
        y: row.stacked ? row.pad : (row.height - implicitHeight) / 2
        spacing: Theme.s(3)
        Text { textFormat: Text.PlainText; width: parent.width; text: row.title; color: Theme.text; font.pixelSize: Theme.bodySize; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }
        Text { textFormat: Text.PlainText; width: parent.width; text: row.detail; color: Theme.muted; font.pixelSize: Theme.smallSize; wrapMode: Text.WordWrap; lineHeight: 1.1; visible: text !== "" }
    }
    Item {
        id: controlSlot
        x: row.stacked ? row.pad : row.width - width - row.pad
        y: row.stacked ? texts.y + texts.implicitHeight + Theme.s(12) : (row.height - height) / 2
        width: childrenRect.width
        height: childrenRect.height
    }
}
