import QtQuick

// One line in a list: a name, details under it, and how far it was watched.
ItemDelegate {
    id: rowItem
    property bool onPlayer: false   // over the video: the player\'s colours
    property string primary
    property string secondary
    property real progress: -1     // 0-1 shows a bar; 1 shows "Watched"
    // Controls at the right end of the row (a button), or none.
    property Component trailing: null
    // Two letters in a rounded square at the left (the add-on of a
    // stream, as the mock-ups' "WM"), or none.
    property string badge: ""
    property real badgeStrength: 0.25
    width: ListView.view ? ListView.view.width : implicitWidth
    highlighted: ListView.isCurrentItem && ListView.view.activeFocus
    // On the pages each row is a card with a gap under it (Gallery look,
    // 2026-12-13); over the video a plain line.
    readonly property bool card: !onPlayer
    // A TV (mock-up 05): bigger rows; the focused one turns white and grows.
    readonly property bool tv: card && Theme.big
    readonly property bool lit: card && Theme.tenFoot && highlighted
    readonly property color ink: lit ? Theme.canvas : onPlayer ? Theme.pText : Theme.text
    readonly property color inkMuted: lit ? Theme.mix(Theme.canvas, Theme.text, 0.65) : onPlayer ? Theme.pMuted : Theme.muted
    scale: lit ? 1.02 : 1
    z: lit ? 1 : 0
    Behavior on scale { enabled: Theme.animations; NumberAnimation { duration: 120 } }
    readonly property real gap: tv ? Theme.s(10) : card ? Theme.s(8) : 0
    // A TV: the card drawn inside room for its growth (Theme.rowLiftRoom);
    // the list runs that much past the page's sides.
    readonly property real room: card ? Theme.rowLiftRoom : 0
    leftInset: room
    rightInset: room
    // Qt's Basic style gives 12 and 8, unscaled.
    padding: tv ? Theme.s(17) : card ? Theme.s(16) : Theme.s(12)
    readonly property real startPadding: (tv ? Theme.s(17) : card ? Theme.s(16) : Theme.s(12)) + room
    leftPadding: mirrored ? endRoom + room : startPadding
    // Room at the end of the row for what its user puts there.
    property real endRoom: tv ? Theme.s(17) : card ? Theme.s(16) : Theme.s(12)
    rightPadding: mirrored ? startPadding : endRoom + room
    topPadding: card ? Theme.s(12) : Theme.s(8)
    bottomPadding: (card ? Theme.s(12) : Theme.s(8)) + gap
    implicitHeight: Math.max(tv ? Theme.s(74) + gap : 0, implicitContentHeight + topPadding + bottomPadding)
    bottomInset: gap
    contentItem: Item {
        implicitHeight: Math.max(texts.implicitHeight, trail.height, badgeBox.visible ? badgeBox.height : 0)
        Rectangle {
            id: badgeBox
            visible: rowItem.badge !== ""
            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
            width: rowItem.tv ? Theme.s(50) : Theme.s(42); height: width
            radius: rowItem.tv ? Theme.s(13) : Theme.s(11)
            color: Theme.mix(Theme.accent, rowItem.lit ? Theme.text : Theme.canvas, rowItem.badgeStrength)
            PlainText {
                anchors.centerIn: parent
                text: rowItem.badge
                color: rowItem.ink
                font.pixelSize: rowItem.tv ? Theme.s(17) : Theme.s(15)
                font.weight: Font.Black
            }
        }
        Column {
            id: texts
            readonly property real start: badgeBox.visible ? badgeBox.width + Theme.s(rowItem.tv ? 16 : 12) : 0
            anchors { left: parent.left; leftMargin: start }
            width: parent.width - start - (trail.item ? trail.width + Theme.s(8) : 0)
            anchors.verticalCenter: parent.verticalCenter
            spacing: Theme.s(2)
            PlainText {
                width: parent.width
                text: rowItem.primary + (rowItem.progress >= 1 ? qsTr("   ✓ Watched") : "")
                color: rowItem.ink
                font.pixelSize: rowItem.tv ? Theme.s(16) : rowItem.card ? Theme.s(15) : Theme.s(14)
                font.weight: rowItem.tv ? Font.Bold : rowItem.card ? Font.DemiBold : Font.Normal
                elide: Text.ElideRight
            }
            PlainText {
                width: parent.width
                visible: text !== ""
                text: rowItem.secondary
                color: rowItem.inkMuted
                font.pixelSize: rowItem.tv ? Theme.s(14) : rowItem.card ? Theme.s(13) : Theme.s(12)
                wrapMode: Text.WordWrap
                maximumLineCount: 3
                elide: Text.ElideRight
            }
            Rectangle {
                visible: rowItem.progress > 0 && rowItem.progress < 1
                width: Math.min(Theme.s(200), parent.width); height: Theme.s(3); radius: 1
                color: rowItem.onPlayer ? Theme.pDivider : Theme.divider
                Rectangle { width: parent.width * Math.max(0, rowItem.progress); height: parent.height; color: Theme.accent }
            }
        }
        Loader {
            id: trail
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            sourceComponent: rowItem.trailing
        }
    }
    background: Rectangle {
        radius: rowItem.tv ? Theme.s(15) : rowItem.card ? Theme.cardRadius : Theme.s(6)
        color: rowItem.onPlayer ? (rowItem.down ? Theme.pPressed : rowItem.highlighted ? Theme.pRaised : rowItem.hovered ? Theme.pHover : "transparent")
             : rowItem.lit ? Theme.text : rowItem.down ? Theme.fillPressed : rowItem.hovered ? Theme.fill : Theme.card
        border.width: rowItem.highlighted && !rowItem.lit && !Theme.quietFocus ? Theme.s(2) : 0
        border.color: Theme.accent
    }
}
