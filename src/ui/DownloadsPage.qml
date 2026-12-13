import QtQuick
import QtQuick.Controls.Basic
import CorporalJackie.Player   // KeyedList

// Downloads: what is being saved and what was saved, with progress, pause,
// resume and restart, sharing with peers, play and delete, and the folder.
// Binds to `downloads`; the folder and the normal-torrent choice are in
// Settings.
Column {
    id: downloadsPage
    required property Item nav   // the Pages: openSettingsAt(), message(), closeRequested()
    readonly property string bin: Qt.platform.os === "osx" ? "Trash" : "Recycle Bin"
    function playDownload(d) { if (d && d.canPlay && downloads.play(d.id)) nav.closeRequested() }
    function report(error) { if (error !== "") nav.message(error, true) }
    function takeFocus() { if (downloadList.count > 0) downloadList.forceActiveFocus(); else folderButton.forceActiveFocus() }

    spacing: Theme.s(14)
    // Wraps to a second line where the window is narrow (a phone: Download
    // settings was cut off at the right, 2026-12-07).
    Flow {
        width: parent.width
        spacing: Theme.s(8)
        AppButton { id: folderButton; iconName: "folder"; text: "Open download folder"; onClicked: downloads.openFolder() }
        AppButton { iconName: "settings"; text: "Download settings…"; onClicked: nav.openSettingsAt("Downloads") }
        AppButton {
            objectName: "downloadPlaying"
            visible: session.hasMedia && downloads.canDownloadPlaying()
            iconName: "download"
            text: "Download what's playing"
            onClicked: {
                const error = downloads.downloadPlaying()
                if (error !== "") nav.message(error, true)
            }
        }
        AppButton {
            visible: downloads.items.some(d => d.state === "done" || d.state === "failed" || d.state === "cancelled")
            iconName: "trash"
            text: "Clear finished"
            onClicked: downloads.clearFinished()
        }
    }
    Muted {
        width: parent.width
        // A phone's full path is long and says little: its last two folders.
        readonly property string place: nav.phone ? downloads.folder.split("/").filter(p => p !== "").slice(-2).join(" / ") : downloads.folder
        text: "Saving to " + place + (downloads.normalTorrents ? ". Torrents download like in a torrent program (rarest pieces first)." : ". Torrents download from the start, so you can play them while they download.")
    }
    Muted {
        width: parent.width
        visible: !library.keepHistory
        color: Theme.error
        text: "Watch history is disabled in Settings. This list is cleared when you close the app. Downloaded files are kept."
    }
    Rectangle { width: parent.width; height: 1; color: Theme.divider }
    Muted {
        width: parent.width
        visible: downloadList.count === 0
        text: "No active downloads. Select the download button next to a stream to start downloading."
    }
    ListView {
        id: downloadList
        objectName: "downloadList"
        width: parent.width
        height: parent.height - y
        clip: true
        spacing: Theme.s(8)
        activeFocusOnTab: true
        keyNavigationEnabled: true
        // Updated in place twice a second, so a switch or the keyboard
        // focus is not thrown away with each update.
        model: KeyedList { keyRole: "id"; values: downloads.items }
        ScrollBar.vertical: ScrollBar {}
        delegate: Rectangle {
            id: row
            required property var entry
            required property int index
            readonly property bool running: entry.state === "starting" || entry.state === "downloading"
            readonly property bool paused: entry.state === "paused"
            // Delete asks first, in the row.
            property bool askDelete: false
            width: ListView.view.width
            height: rowColumn.implicitHeight + Theme.s(24)
            radius: Theme.s(8)
            color: Theme.panel
            border.width: ListView.isCurrentItem && downloadList.activeFocus ? Theme.s(2) : 1
            border.color: ListView.isCurrentItem && downloadList.activeFocus ? Theme.accent : Theme.divider

            Icon {
                id: stateIcon
                anchors { left: parent.left; leftMargin: Theme.s(14); top: parent.top; topMargin: Theme.s(14) }
                name: row.entry.state === "done" || row.entry.state === "seeding" ? "check"
                    : row.entry.state === "failed" || row.entry.state === "cancelled" ? "close"
                    : row.paused ? "pause" : "downloads"
                color: row.entry.state === "failed" ? Theme.error : row.running ? Theme.accent : Theme.muted
            }
            Column {
                id: rowColumn
                anchors { left: stateIcon.right; leftMargin: Theme.s(12); right: rowTools.left; rightMargin: Theme.s(12); top: parent.top; topMargin: Theme.s(12) }
                spacing: Theme.s(6)
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    text: row.entry.name
                    color: Theme.text
                    font.pixelSize: Theme.bodySize
                    elide: Text.ElideMiddle
                }
                // Progress: the bar fills as the file arrives.
                Rectangle {
                    visible: row.running || (row.paused && row.entry.percent > 0)
                    width: parent.width
                    height: Theme.s(6)
                    radius: Theme.s(3)
                    color: Theme.divider
                    Rectangle {
                        width: parent.width * Math.min(1, row.entry.percent / 100)
                        height: parent.height
                        radius: Theme.s(3)
                        color: row.paused ? Theme.muted : Theme.accent
                        Behavior on width { NumberAnimation { duration: 300 } }
                    }
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    text: row.askDelete ? "Move " + row.entry.name + " to the " + downloadsPage.bin + "?"
                        : (row.running && row.entry.percent > 0 ? row.entry.percent + "%  ·  " : "") + row.entry.detail
                    color: row.entry.state === "failed" ? Theme.error : Theme.muted
                    font.pixelSize: Theme.smallSize
                    wrapMode: Text.WordWrap
                    elide: Text.ElideMiddle
                    maximumLineCount: 2
                }
            }
            Row {
                id: rowTools
                anchors { right: parent.right; rightMargin: Theme.s(10); verticalCenter: parent.verticalCenter }
                spacing: Theme.s(10)
                // Sending pieces to other peers, for this download only.
                Row {
                    visible: row.entry.canShare
                    spacing: Theme.s(8)
                    anchors.verticalCenter: parent.verticalCenter
                    Text {
                        textFormat: Text.PlainText
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Share with peers"
                        color: Theme.muted
                        font.pixelSize: Theme.smallSize
                    }
                    AppSwitch {
                        objectName: "shareSwitch"
                        anchors.verticalCenter: parent.verticalCenter
                        checked: row.entry.sharing
                        Accessible.name: "Share " + row.entry.name + " with peers"
                        onToggled: downloads.setSharing(row.entry.id, checked)
                    }
                }
                // Delete, asked in the row: the file goes to the bin.
                AppButton {
                    objectName: "confirmDelete"
                    visible: row.askDelete
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "trash"
                    text: "Move to the " + downloadsPage.bin
                    onClicked: { row.askDelete = false; downloadsPage.report(downloads.moveToTrash(row.entry.id)) }
                }
                AppButton {
                    visible: row.askDelete
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Keep"
                    onClicked: row.askDelete = false
                }
                IconButton {
                    objectName: "playDownload"
                    visible: row.entry.canPlay && !row.askDelete
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "play"
                    iconSize: Theme.s(18)
                    tip: "Play"
                    onClicked: downloadsPage.playDownload(row.entry)
                }
                IconButton {
                    objectName: "pauseDownload"
                    visible: row.entry.canPause
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "pause"
                    iconSize: Theme.s(18)
                    tip: "Pause"
                    onClicked: downloads.pause(row.entry.id)
                }
                IconButton {
                    objectName: "resumeDownload"
                    visible: row.entry.canResume
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "download"
                    iconSize: Theme.s(18)
                    tip: "Resume"
                    onClicked: downloadsPage.report(downloads.resume(row.entry.id))
                }
                IconButton {
                    objectName: "restartDownload"
                    visible: row.entry.canRestart
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "refresh"
                    iconSize: Theme.s(18)
                    tip: "Restart from the beginning"
                    onClicked: downloadsPage.report(downloads.restart(row.entry.id))
                }
                IconButton {
                    visible: (row.entry.state === "done" || row.entry.state === "seeding") && !row.askDelete
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "folder"
                    iconSize: Theme.s(18)
                    tip: "Open the download folder"
                    onClicked: downloads.openFolder()
                }
                IconButton {
                    objectName: "deleteDownload"
                    visible: row.entry.canPlay && !row.askDelete
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "trash"
                    iconSize: Theme.s(18)
                    tip: "Delete the file"
                    onClicked: row.askDelete = true
                }
                IconButton {
                    objectName: "cancelDownload"
                    visible: row.running || row.paused
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "close"
                    iconSize: Theme.s(18)
                    tip: "Cancel this download"
                    onClicked: downloads.cancel(row.entry.id)
                }
            }
        }
        Keys.onDeletePressed: {
            const d = downloads.items[currentIndex]
            if (!d) return
            if (d.canPlay && currentItem) currentItem.askDelete = true
            else downloads.cancel(d.id)
        }
        Keys.onReturnPressed: downloadsPage.playDownload(downloads.items[currentIndex])
        Keys.onEnterPressed: downloadsPage.playDownload(downloads.items[currentIndex])
    }
}
