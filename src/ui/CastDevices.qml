import QtQuick

// The rows of the Cast card (ControlBar): the TVs and speakers with
// Chromecast built in on this network, or, while casting, the one playing
// and a way back. It looks for them only while the card is open.
Column {
    id: devices
    // The app's `cast` object; null where casting is not built in (tests).
    property var api: null
    signal done()
    width: parent ? parent.width : Theme.s(300)

    onVisibleChanged: {
        if (!api) return
        if (visible) api.search()
        else api.stopSearch()
    }
    Component.onCompleted: if (visible && api) api.search()

    PanelRow {
        objectName: "castStop"
        visible: !!devices.api && devices.api.active
        label: qsTr("Play on this device")
        onClicked: { devices.api.stopCasting(); devices.done() }
    }
    Repeater {
        model: devices.api ? devices.api.devices : []
        PanelRow {
            required property var modelData
            objectName: "castDevice"
            label: modelData.name
            value: devices.api.deviceId === modelData.id && devices.api.connecting ? qsTr("Connecting…") : ""
            selected: devices.api.deviceId === modelData.id
            onClicked: { devices.api.castTo(modelData.id); devices.done() }
        }
    }
    Text {
        textFormat: Text.PlainText
        color: Theme.fade(Theme.pText, 0.6)
        font.pixelSize: Theme.big ? Theme.s(15) : Theme.s(13)
        visible: !!devices.api && devices.api.devices.length === 0
        x: Theme.s(10)
        width: parent.width - Theme.s(20)
        topPadding: Theme.s(4)
        bottomPadding: Theme.s(10)
        wrapMode: Text.WordWrap
        text: devices.api && devices.api.searching ? qsTr("Looking for Chromecast devices on this network…")
                                                   : qsTr("No Chromecast devices found on this network.")
    }
}
