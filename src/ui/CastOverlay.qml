import QtQuick

// Over the video while it plays on a Cast device: nothing plays here, so
// the picture gives way to where it does ("Playing on Living Room TV").
Rectangle {
    id: overlay
    property var api: null
    visible: !!api && api.active
    color: Theme.pCanvas

    Column {
        anchors.centerIn: parent
        width: Math.min(parent.width - Theme.s(48), Theme.s(520))
        spacing: Theme.s(12)
        Icon {
            anchors.horizontalCenter: parent.horizontalCenter
            name: "cast"
            size: Theme.s(56)
            color: Theme.accent
        }
        Text {
            textFormat: Text.PlainText
            objectName: "castOverlayText"
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            color: Theme.pText
            font.pixelSize: Theme.big ? Theme.s(22) : Theme.s(19)
            font.weight: Font.DemiBold
            text: !overlay.api ? "" : overlay.api.connecting ? qsTr("Connecting to %1…").arg(overlay.api.deviceName)
                                                             : qsTr("Playing on %1").arg(overlay.api.deviceName)
        }
    }
}
