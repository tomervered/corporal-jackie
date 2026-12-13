import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Dialogs

// Local: open one video or a link, and the user's own folders of videos.
Column {
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    function takeFocus() { openFileButton.forceActiveFocus() }

    spacing: Theme.s(14)
    Row {
        spacing: Theme.s(8)
        AppButton { id: openFileButton; iconName: "file"; text: "Open a video…"; onClicked: nav.openFileRequested() }
        AppButton { iconName: "link"; text: "Open a link or magnet…"; onClicked: nav.openLinkRequested() }
    }
    Muted {
        width: parent.width
        visible: Qt.platform.os !== "android"   // no drag and drop on phones and TVs
        text: "Drag and drop video files, subtitle files or magnet links anywhere in the window."
    }
    Rectangle { width: parent.width; height: 1; color: Theme.divider }
    // The download folder: scanned as the Downloaded lists. It follows the
    // setting, so it has no Remove.
    Item {
        width: parent.width
        height: openDownloadsButton.height
        Heading { anchors { left: parent.left; verticalCenter: parent.verticalCenter } text: "Downloaded" }
        AppButton {
            id: openDownloadsButton
            objectName: "openDownloadFolder"
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            iconName: "folder"
            text: "Open the download folder"
            onClicked: downloads.openFolder()
        }
    }
    Muted {
        width: parent.width
        text: "Videos you download, in " + downloads.folder + ", show up as the Downloaded lists on Home and in Discover. This is the download folder from Settings, so it can't be removed here."
    }
    Item {
        width: parent.width
        height: addFolderButton.height
        Heading { anchors { left: parent.left; verticalCenter: parent.verticalCenter } text: "Your folders" }
        Row {
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            spacing: Theme.s(8)
            Muted {
                anchors.verticalCenter: parent.verticalCenter
                visible: browser.folders.length > 0
                text: browser.scanning ? "Scanning…" : browser.localVideoCount === 1 ? "1 video found" : browser.localVideoCount + " videos found"
            }
            AppButton {
                iconName: "refresh"
                text: "Scan again"
                visible: browser.folders.length > 0
                enabled: !browser.scanning
                onClicked: browser.rescanFolders()
            }
            AppButton { id: addFolderButton; iconName: "plus"; text: "Add a folder…"; onClicked: folderDialog.open() }
        }
    }
    Muted {
        width: parent.width
        text: browser.folders.length === 0 ? "No folders yet. Videos in a folder you add show up as lists on Home and in Discover."
            : "Videos in these folders show up as lists on Home and in Discover. Subtitle files next to a video, or in a Subs folder beside it, load with it."
    }
    ListView {
        id: folderList
        width: parent.width
        // Up to three folders show; more scroll. The videos get the rest.
        height: Math.min(contentHeight, 3 * Theme.s(52) + 2 * Theme.s(6))
        visible: count > 0
        clip: true
        spacing: Theme.s(6)
        activeFocusOnTab: true
        keyNavigationEnabled: true
        model: browser.folders
        delegate: Rectangle {
            id: folderRow
            required property var modelData
            required property int index
            width: ListView.view.width
            height: Theme.s(52)
            radius: Theme.s(8)
            color: Theme.panel
            border.width: ListView.isCurrentItem && folderList.activeFocus ? Theme.s(2) : 1
            border.color: ListView.isCurrentItem && folderList.activeFocus ? Theme.accent : Theme.divider
            Icon { id: folderIcon; anchors { left: parent.left; leftMargin: Theme.s(14); verticalCenter: parent.verticalCenter } name: "local"; color: Theme.muted }
            Text {
                textFormat: Text.PlainText
                anchors { left: folderIcon.right; leftMargin: Theme.s(12); right: removeFolder.left; rightMargin: Theme.s(12); verticalCenter: parent.verticalCenter }
                text: folderRow.modelData
                color: Theme.text
                font.pixelSize: Theme.bodySize - 1
                elide: Text.ElideMiddle
            }
            IconButton {
                id: removeFolder
                anchors { right: parent.right; rightMargin: Theme.s(6); verticalCenter: parent.verticalCenter }
                iconName: "trash"
                iconSize: Theme.s(17)
                tip: "Remove this folder"
                onClicked: browser.removeFolder(folderRow.modelData)
            }
        }
        Keys.onDeletePressed: if (currentIndex >= 0) browser.removeFolder(browser.folders[currentIndex])
    }

    // The videos found, in the folders and the download folder: a click plays one.
    Heading {
        visible: videoList.count > 0
        text: "Videos"
    }
    ListView {
        id: videoList
        objectName: "localVideos"
        width: parent.width
        height: Math.max(0, parent.height - y)
        visible: count > 0
        clip: true
        activeFocusOnTab: true
        keyNavigationEnabled: true
        model: browser.localVideos
        ScrollBar.vertical: ScrollBar {}
        delegate: RowItem {
            required property var modelData
            required property int index
            objectName: "localVideo"
            primary: modelData.title
            secondary: (modelData.downloaded ? "Downloaded  ·  " : "") + modelData.detail
            onClicked: { videoList.currentIndex = index; browser.playLocal(modelData.path) }
            Icon {
                anchors { right: parent.right; rightMargin: Theme.s(14); verticalCenter: parent.verticalCenter }
                name: "play"
                size: Theme.s(16)
                color: Theme.muted
            }
        }
        Keys.onReturnPressed: if (currentIndex >= 0) browser.playLocal(browser.localVideos[currentIndex].path)
        Keys.onEnterPressed: if (currentIndex >= 0) browser.playLocal(browser.localVideos[currentIndex].path)
    }

    FolderDialog {
        id: folderDialog
        title: "Add a folder with videos"
        onAccepted: browser.addFolder(selectedFolder)
    }
}
