import QtQuick
import QtQuick.Controls.Basic

// A row of Settings: a card with the setting's name (and a line on what it
// does) on the left and its control on the right. A wide control (the
// palettes) on a narrow page goes under the words, so they are not
// squeezed into a column of single words.
//
// Android TV (Theme.tenFoot, TV mock-ups 2026-12-13): a row with a
// `tvValue` shows only its name and that value in words with a chevron,
// and lights up (bright card, dark words) while focus is inside it. The
// control stays there, unseen, and still takes OK and the arrows.
Item {
    id: row
    property string title
    property string detail
    property bool enabledHere: true
    // The value in words, for the TV row ("On", "500 MB", "TV").
    property string tvValue: ""
    property color tvValueColor: Theme.muted
    property bool tvValueStrong: false   // bold (a switch that is on)
    property bool tvChevron: true      // a switch has none: OK flips it
    // Little colour dots before the value (the palette row).
    property var tvDots: []
    // A row whose control is big (the palettes): on a TV it shows its value
    // until OK opens it in place; OK on the title closes it again.
    property bool tvExpands: false
    property bool tvOpen: false
    default property alias control: controlSlot.data
    readonly property bool tvRow: Theme.tenFoot && tvValue !== "" && !tvOpen
    readonly property real pad: Theme.s(tvRow ? 24 : 18)
    readonly property bool stacked: !tvRow && controlSlot.width > (width - 2 * pad) * 0.5
    // Focus somewhere in this row (its control, or the row's own handler).
    readonly property bool lit: {
        if (!Theme.tenFoot) return false
        for (let item = Window.activeFocusItem; item; item = item.parent)
            if (item === row) return true
        return false
    }
    // An opened row (the palettes) folds again once the focus leaves it
    // (Tomer, 2026-12-14: it stayed open behind him).
    onLitChanged: if (!lit && tvOpen) tvOpen = false
    width: parent ? parent.width : Theme.s(400)
    height: tvRow ? Theme.s(61)
          : stacked ? pad + texts.implicitHeight + Theme.s(12) + controlSlot.height + pad
          : Math.max(controlSlot.childrenRect.height, texts.implicitHeight) + 2 * Theme.s(16)
    opacity: enabledHere ? 1 : 0.5
    z: lit ? 1 : 0
    // The D-pad's page scroll shows this whole card, not only its control.
    readonly property bool revealWhole: true
    Rectangle {
        anchors.fill: parent
        radius: Theme.tenFoot ? Theme.s(13) : Theme.cardRadius
        color: row.lit ? Theme.text : Theme.card
        scale: row.lit ? 1.04 : 1
        Behavior on scale { NumberAnimation { duration: 120 } }
    }
    Column {
        id: texts
        anchors { left: parent.left; right: row.stacked ? parent.right : row.tvRow ? tvValueRow.left : controlSlot.left
                  leftMargin: row.pad; rightMargin: row.stacked ? row.pad : Theme.s(22) }
        y: row.stacked ? row.pad : (row.height - implicitHeight) / 2
        spacing: Theme.s(3)
        Text {
            textFormat: Text.PlainText; width: parent.width; text: row.title
            color: row.lit ? Theme.canvas : Theme.text
            font.pixelSize: row.tvRow ? Theme.s(18) : Theme.bodySize; font.weight: Font.DemiBold
            wrapMode: row.tvRow ? Text.NoWrap : Text.WordWrap; elide: Text.ElideRight
        }
        Text { textFormat: Text.PlainText; width: parent.width; text: row.detail; color: row.lit ? Theme.mix(Theme.canvas, Theme.text, 0.3) : Theme.muted; font.pixelSize: Theme.smallSize; wrapMode: Text.WordWrap; lineHeight: 1.1; visible: text !== "" && !row.tvRow && !Theme.tenFoot }
    }
    Item {
        id: controlSlot
        x: row.stacked ? row.pad : row.width - width - row.pad
        y: row.stacked ? texts.y + texts.implicitHeight + Theme.s(12) : (row.height - height) / 2
        width: childrenRect.width
        height: childrenRect.height
        opacity: row.tvRow ? 0 : 1
        // Unseen on a TV row but still reached by the arrows (InputRouter).
        readonly property bool focusWhileHidden: true
        visible: !(row.tvExpands && row.tvRow)
    }
    // The TV's way into an expanding row: focus and OK land here.
    AbstractButton {
        id: opener
        visible: row.tvExpands && Theme.tenFoot
        x: 0; y: 0
        width: row.width
        height: row.tvRow ? row.height : texts.y + texts.implicitHeight
        focusPolicy: Qt.StrongFocus
        Accessible.name: row.title
        onClicked: row.tvOpen = !row.tvOpen
        Keys.onReturnPressed: clicked()
        Keys.onEnterPressed: clicked()
        background: null
    }
    Row {
        id: tvValueRow
        visible: row.tvRow
        anchors { right: parent.right; rightMargin: row.pad; verticalCenter: parent.verticalCenter }
        spacing: Theme.s(7)
        Row {
            anchors.verticalCenter: parent.verticalCenter
            rightPadding: Theme.s(4)
            spacing: -Theme.s(4)
            visible: row.tvDots.length > 0
            Repeater {
                model: row.tvDots
                Rectangle {
                    required property var modelData
                    width: Theme.s(17); height: width; radius: width / 2
                    color: modelData
                    border.width: Math.max(1, Theme.s(1.5))
                    border.color: row.lit ? Theme.text : Theme.canvas
                }
            }
        }
        Text {
            textFormat: Text.PlainText
            anchors.verticalCenter: parent.verticalCenter
            text: row.tvValue
            // On in the accent, bold; other values muted (TV mock-up 11).
            readonly property bool strong: row.tvValueStrong
            color: row.lit ? (strong ? Theme.canvas : Theme.mix(Theme.canvas, Theme.text, 0.7)) : row.tvValueColor
            font.pixelSize: Theme.s(16)
            font.weight: strong ? Font.Bold : Font.Medium
        }
        Icon {
            visible: row.tvChevron
            anchors.verticalCenter: parent.verticalCenter
            name: "chevronRight"
            size: Theme.s(15)
            color: row.lit ? Theme.canvas : Theme.muted
        }
    }
}
