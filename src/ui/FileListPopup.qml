import QtQuick
import QtQuick.Templates as T

// A TV's file window (FileList): one list for the remote. OK goes into a
// folder or takes the file, Back goes a folder up and, at the top, away.
Popup {
    id: popup
    property var files: null
    modal: true
    focus: true
    closePolicy: T.Popup.NoAutoClose   // Back goes up first (below)
    padding: Theme.s(27)
    background: Rectangle { radius: Theme.s(23); color: Theme.panel; border.width: Theme.big ? 0 : 1; border.color: Theme.divider }
    T.Overlay.modal: Rectangle { color: "#aa000000" }
    onOpened: list.takeFocus()

    contentItem: FocusScope {
        // InputRouter's first focus.
        function focusPage() { list.takeFocus() }
        Keys.onEscapePressed: popup.files.back()
        Keys.onBackPressed: popup.files.back()
        Column {
            id: head
            width: parent.width
            spacing: Theme.s(4)
            bottomPadding: Theme.s(14)
            Text {
                width: parent.width
                textFormat: Text.PlainText
                text: popup.files?.title ?? ""
                color: Theme.text
                font.pixelSize: Theme.s(24)
                font.weight: Font.ExtraBold
                elide: Text.ElideRight
            }
            Muted { width: parent.width; visible: text !== ""; text: popup.files?.folder ?? ""; elide: Text.ElideLeft; maximumLineCount: 1; wrapMode: Text.NoWrap }
            Muted { width: parent.width; visible: text !== ""; text: popup.files?.note ?? "" }
        }
        ListView {
            id: list
            objectName: "fileRows"
            // Room at the sides for the focused row's growth (Theme.rowLiftRoom).
            anchors { left: parent.left; right: parent.right; top: head.bottom; bottom: parent.bottom
                      leftMargin: -Theme.rowLiftRoom; rightMargin: -Theme.rowLiftRoom }
            focus: true
            clip: true
            activeFocusOnTab: true
            keyNavigationEnabled: true
            boundsBehavior: Flickable.StopAtBounds
            model: popup.files?.rows ?? []
            ScrollBar.vertical: ScrollBar {}
            onModelChanged: takeFocus()
            // On the first folder or file, past "Up"; "Use this folder" and
            // "Allow access" come first.
            function takeFocus() {
                const rows = popup.files?.rows ?? []
                currentIndex = rows.length > 1 && rows[0].kind === "up" ? 1 : 0
                positionViewAtBeginning()
                forceActiveFocus()
            }
            delegate: RowItem {
                required property var modelData
                required property int index
                objectName: "fileRow"
                primary: modelData.name
                secondary: modelData.detail
                trailing: Icon {
                    name: ({ access: "lock", take: "check", up: "up", folder: "folder", file: "file" })[modelData.kind]
                    size: Theme.s(20)
                    color: ink
                }
                onClicked: { list.currentIndex = index; popup.files.choose(index) }
            }
            Keys.onReturnPressed: popup.files.choose(currentIndex)
            Keys.onEnterPressed: popup.files.choose(currentIndex)
            Keys.onSelectPressed: popup.files.choose(currentIndex)
        }
    }
}
