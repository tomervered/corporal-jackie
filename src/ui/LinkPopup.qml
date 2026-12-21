import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Templates as T   // Overlay: not in Controls.Basic on older Qt (Linux CI)

// "Open a link": a magnet link, an info hash or a web address. Starts with
// what is on the clipboard.
Popup {
    id: popup
    signal openRequested(string text)   // the receiver closes the popup if it opened
    modal: true
    focus: true
    // Gallery mock-ups 12: a panel-coloured card over a dark page.
    padding: Theme.s(27)
    background: Rectangle { radius: Theme.s(23); color: Theme.panel; border.width: Theme.big ? 0 : 1; border.color: Theme.divider }
    T.Overlay.modal: Rectangle { color: "#aa000000" }
    onOpened: { linkField.text = ""; linkField.paste(); linkField.selectAll(); linkField.forceActiveFocus() }
    Column {
        width: parent.width
        spacing: Theme.s(10)
        Text {
            textFormat: Text.PlainText
            text: "Open a link"
            color: Theme.text
            font.pixelSize: Theme.phone ? Theme.s(28) : Theme.tenFoot ? Theme.s(24) : Theme.s(21)
            font.weight: Font.ExtraBold
        }
        Text {
            textFormat: Text.PlainText
            width: parent.width
            wrapMode: Text.WordWrap
            text: "A magnet link, a torrent info hash, or a web address of a video."
            color: Theme.muted
            font.pixelSize: Theme.big ? Theme.s(15) : Theme.s(14)
            bottomPadding: Theme.s(6)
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
            AppButton { primary: true; iconName: "play"; text: "Play"; enabled: linkField.text.trim() !== ""; onClicked: popup.openRequested(linkField.text) }
        }
    }
}
