import QtQuick
import QtQuick.Controls.Basic

// "Open a link": a magnet link, an info hash or a web address. Starts with
// what is on the clipboard.
Popup {
    id: popup
    signal openRequested(string text)   // the receiver closes the popup if it opened
    modal: true
    focus: true
    padding: Theme.s(20)
    background: Rectangle { radius: Theme.s(20); color: Theme.overlay; border.color: Theme.divider }
    onOpened: { linkField.text = ""; linkField.paste(); linkField.selectAll(); linkField.forceActiveFocus() }
    Column {
        width: parent.width
        spacing: Theme.s(12)
        Text {
            textFormat: Text.PlainText
            text: "Open a link"
            color: Theme.text
            font.pixelSize: Theme.s(18)
            font.weight: Font.DemiBold
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            wrapMode: Text.WordWrap
            text: "A magnet link, a torrent info hash, or a web address of a video."
            color: Theme.muted
            font.pixelSize: Theme.s(13)
        }
        AppField {
            id: linkField
            width: parent.width
            placeholderText: "magnet:?xt=urn:btih:…"
            onAccepted: popup.openRequested(text)
        }
        Row {
            anchors.right: parent.right
            spacing: Theme.s(8)
            AppButton { text: "Cancel"; onClicked: popup.close() }
            AppButton { primary: true; text: "Open"; enabled: linkField.text.trim() !== ""; onClicked: popup.openRequested(linkField.text) }
        }
    }
}
