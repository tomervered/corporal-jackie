import QtQuick
import CorporalJackie.Player   // FilePicker

// Local (Gallery mock-ups 10, 2026-12-13): a chip for each place videos
// are found (all of them, the download folder, each folder the person
// added) and Add folder; under them the videos of the picked place, each a
// card that plays it. A folder of one's own can be taken off the list while
// its chip is picked. Opening one file or a link stays in the header (link)
// and on a phone's More page.
Column {
    id: localPage
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    function takeFocus() {
        if (videoList.count > 0) videoList.forceActiveFocus()
        else addFolderButton.forceActiveFocus()
    }

    // "" = every video; "downloads" = the download folder; else a folder's path.
    property string place: ""
    readonly property var places: [["", "All videos"], ["downloads", "Downloads"]]
        .concat(browser.folders.map(f => [f, nameOf(f)]))
    onPlacesChanged: if (!places.some(p => p[0] === place)) place = ""
    function nameOf(path) {
        const parts = String(path).split(/[\\/]/).filter(s => s !== "")
        return parts.length > 0 ? parts[parts.length - 1] : String(path)
    }
    function inside(path, folder) {
        const p = String(path).replace(/\\/g, "/"), f = String(folder).replace(/\\/g, "/").replace(/\/$/, "")
        return p.startsWith(f + "/")
    }
    readonly property var shown: browser.localVideos.filter(v =>
        place === "" ? true : place === "downloads" ? v.downloaded === true : inside(v.path, place))
    readonly property bool ownFolder: place !== "" && place !== "downloads"

    spacing: Theme.s(14)
    // A TV: one column, 800 wide, in the middle (TV mock-up 10).
    readonly property real inner: nav.tv ? Math.min(width, Theme.s(800)) : width
    leftPadding: (width - inner) / 2

    // The places and the buttons, on one line where they fit.
    Item {
        width: localPage.inner
        height: Math.max(placeRow.height, buttons.height)
        Flickable {
            id: placeFlick
            anchors { left: parent.left; right: buttons.left; rightMargin: Theme.s(12); verticalCenter: parent.verticalCenter }
            height: placeRow.height
            contentWidth: placeRow.width
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            Row {
                id: placeRow
                spacing: Theme.s(8)
                Repeater {
                    model: localPage.places
                    Chip {
                        required property var modelData
                        objectName: "localPlace"
                        text: modelData[1]
                        selected: localPage.place === modelData[0]
                        onClicked: localPage.place = modelData[0]
                    }
                }
            }
        }
        Row {
            id: buttons
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            spacing: Theme.s(8)
            AppButton {
                objectName: "removeFolder"
                visible: localPage.ownFolder
                iconName: "trash"
                text: localPage.width < Theme.s(700) ? "" : "Remove folder"
                Accessible.name: "Remove this folder"
                onClicked: browser.removeFolder(localPage.place)
            }
            AppButton {
                objectName: "openDownloadFolder"
                visible: localPage.place === "downloads" && Qt.platform.os !== "android"
                iconName: "folder"
                text: localPage.width < Theme.s(700) ? "" : "Open folder"
                Accessible.name: "Open the download folder"
                onClicked: downloads.openFolder()
            }
            AppButton {
                id: addFolderButton
                objectName: "addFolder"
                iconName: "plus"
                text: localPage.width < Theme.s(420) || nav.phone ? "" : "Add folder"   // a phone: "+" only (mock-up 10)
                Accessible.name: "Add a folder with videos"
                onClicked: folderDialog.open()
            }
        }
    }
    Muted {
        width: localPage.inner
        visible: text !== ""
        text: browser.scanning ? "Scanning…"
            : localPage.shown.length > 0 ? ""
            : browser.folders.length === 0 && localPage.place === "" ? "No videos yet. Add a folder: its videos show up here and as lists on Home and in Discover."
            : localPage.place === "downloads" ? "Videos you download, in " + downloads.folder + ", show up here."
            : "No videos in this folder."
    }

    ListView {
        id: videoList
        objectName: "localVideos"
        // A TV: room at the sides for the focused row's growth, so the
        // clip does not cut its round corners (Theme.rowLiftRoom).
        width: localPage.inner + Theme.rowLiftRoom * 2
        transform: Translate { x: -Theme.rowLiftRoom }
        height: Math.min(contentHeight, Math.max(0, parent.height - y - (dropHint.visible ? dropHint.height + parent.spacing : 0)))
        visible: count > 0
        clip: true
        spacing: Theme.s(8)
        activeFocusOnTab: true
        keyNavigationEnabled: true
        model: localPage.shown
        ScrollBar.vertical: ScrollBar {}
        delegate: ItemDelegate {
            id: video
            required property var modelData
            required property int index
            objectName: "localVideo"
            width: ListView.view.width
            height: Theme.big ? Theme.s(76) : Theme.s(70)
            leftInset: Theme.rowLiftRoom; rightInset: Theme.rowLiftRoom
            leftPadding: (Theme.big ? Theme.s(17) : Theme.s(12)) + Theme.rowLiftRoom; rightPadding: (Theme.big ? Theme.s(20) : Theme.s(14)) + Theme.rowLiftRoom
            // A TV (mock-up 10): the focused row turns white and grows.
            readonly property bool focusedRow: video.ListView.isCurrentItem && videoList.activeFocus
            readonly property bool lit: nav.tv && focusedRow
            readonly property color ink: lit ? Theme.canvas : Theme.text
            scale: lit ? 1.02 : 1
            z: lit ? 1 : 0
            onClicked: { videoList.currentIndex = index; browser.playLocal(modelData.path) }
            Accessible.name: modelData.title
            contentItem: Item {
                Rectangle {
                    id: thumb
                    anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                    width: Theme.big ? Theme.s(93) : Theme.s(86); height: Theme.big ? Theme.s(52) : Theme.s(48)
                    radius: Theme.big ? Theme.s(10) : Theme.s(8)
                    color: video.lit ? Theme.mix(Theme.canvas, Theme.text, 0.15) : Theme.fill
                    Icon { anchors.centerIn: parent; name: video.modelData.downloaded ? "download" : "local"; size: Theme.s(20); color: video.lit ? Theme.canvas : Theme.muted }
                }
                Column {
                    anchors { left: thumb.right; leftMargin: Theme.s(14); right: playIcon.left; rightMargin: Theme.s(12); verticalCenter: parent.verticalCenter }
                    spacing: Theme.s(2)
                    Text { textFormat: Text.PlainText; width: parent.width; text: video.modelData.title; color: video.ink; font.pixelSize: Theme.big ? Theme.s(16) : Theme.bodySize; font.weight: Theme.big ? Font.Bold : Font.DemiBold; elide: Text.ElideRight }
                    Muted { width: parent.width; text: video.modelData.detail; elide: Text.ElideMiddle; maximumLineCount: 1; color: video.lit ? Theme.mix(Theme.canvas, Theme.text, 0.65) : Theme.muted; font.pixelSize: Theme.big ? Theme.s(15) : Theme.smallSize + 1 }
                }
                Icon { id: playIcon; anchors { right: parent.right; verticalCenter: parent.verticalCenter } name: "play"; size: Theme.s(Theme.big ? 21 : 18); color: video.ink }
            }
            background: Rectangle {
                radius: Theme.big ? Theme.s(15) : Theme.cardRadius
                color: video.lit ? Theme.text : video.down ? Theme.fillPressed : video.hovered ? Theme.fill : Theme.card
                border.width: video.focusedRow && !video.lit && !Theme.quietFocus ? Theme.s(2) : 0
                border.color: Theme.accent
            }
        }
        Keys.onReturnPressed: if (currentIndex >= 0) browser.playLocal(localPage.shown[currentIndex].path)
        Keys.onEnterPressed: if (currentIndex >= 0) browser.playLocal(localPage.shown[currentIndex].path)
    }
    Muted {
        id: dropHint
        width: localPage.inner
        visible: Qt.platform.os !== "android"   // no drag and drop on phones and TVs
        text: "Or drop video files, subtitle files or magnet links on this window."
    }

    FilePicker {
        id: folderDialog
        mode: FilePicker.Folder
        title: "Add a folder with videos"
        onAccepted: browser.addFolder(selected)
    }
}
