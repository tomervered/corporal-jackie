import QtQuick
import QtQuick.Controls.Basic
import CorporalJackie.Player   // KeyedList
import "Format.js" as Format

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
    // A TV: one column, 800 wide, in the middle (TV mock-up 08).
    readonly property real inner: nav.tv ? Math.min(width, Theme.s(800)) : width
    leftPadding: (width - inner) / 2
    // A TV and a phone: no folder to open, the settings are behind the gear
    // (mock-ups 08).
    readonly property bool roomy: !nav.tv && !nav.phone
    // Wraps to a second line where the window is narrow (a phone: Download
    // settings was cut off at the right, 2026-12-07).
    Flow {
        width: downloadsPage.inner
        visible: downloadsPage.roomy || playingButton.visible || clearButton.visible
        spacing: Theme.s(8)
        AppButton { id: folderButton; visible: downloadsPage.roomy; iconName: "folder"; text: "Open download folder"; onClicked: downloads.openFolder() }
        AppButton { visible: downloadsPage.roomy; iconName: "settings"; text: "Download settings…"; onClicked: nav.openSettingsAt("Downloads") }
        AppButton {
            id: playingButton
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
            id: clearButton
            visible: downloads.items.some(d => d.state === "done" || d.state === "failed" || d.state === "cancelled")
            iconName: "trash"
            text: "Clear finished"
            onClicked: downloads.clearFinished()
        }
    }
    // The disk: what the downloads hold, what is free, and where (Gallery
    // mock-ups 08), with a bar of the downloads' share.
    Column {
        id: diskLine
        objectName: "downloadDisk"
        width: downloadsPage.inner
        spacing: Theme.s(8)
        // A phone's full path is long and says little: its last two folders.
        readonly property string place: nav.phone ? downloads.folder.split("/").filter(p => p !== "").slice(-2).join(" / ") : downloads.folder
        readonly property var disk: downloads.items.length >= 0 ? downloads.disk() : ({ used: 0, free: 0 })
        Muted {
            width: parent.width
            font.pixelSize: Theme.big ? Theme.s(15) : Theme.smallSize + 1
            text: "Disk: " + Format.size(diskLine.disk.used) + " used by downloads"
                + (diskLine.disk.free > 0 ? " · " + Format.size(diskLine.disk.free) + " free" : "") + " · " + diskLine.place
        }
        Rectangle {
            width: parent.width
            height: Theme.s(6)
            radius: height / 2
            color: Theme.fill
            Rectangle {
                width: parent.width * Math.min(1, diskLine.disk.used / Math.max(1, diskLine.disk.used + diskLine.disk.free))
                height: parent.height
                radius: height / 2
                color: Theme.accent
            }
        }
        Muted {
            width: parent.width
            visible: downloadsPage.roomy
            text: downloads.normalTorrents ? "Torrents download like in a torrent program (rarest pieces first)." : "Torrents download from the start, so you can play them while they download."
        }
    }
    Muted {
        width: downloadsPage.inner
        visible: !library.keepHistory
        color: Theme.error
        text: "Watch history is disabled in Settings. This list is cleared when you close the app. Downloaded files are kept."
    }
    Muted {
        width: downloadsPage.inner
        visible: downloadList.count === 0
        text: "No active downloads. Select the download button next to a stream to start downloading."
    }
    ListView {
        id: downloadList
        objectName: "downloadList"
        // A TV: room at the sides for the focused row's growth, so the
        // clip does not cut its round corners (Theme.rowLiftRoom).
        width: downloadsPage.inner + Theme.rowLiftRoom * 2
        transform: Translate { x: -Theme.rowLiftRoom }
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
            transform: Translate { x: Theme.rowLiftRoom }   // the list sets x
            width: ListView.view.width - Theme.rowLiftRoom * 2
            height: Math.max(Theme.big ? Theme.s(74) : 0, rowColumn.implicitHeight + Theme.s(24))
            radius: Theme.big ? Theme.s(15) : Theme.cardRadius
            // A TV (mock-up 08): the focused row turns white and grows.
            readonly property bool focusedRow: ListView.isCurrentItem && downloadList.activeFocus
            readonly property bool lit: nav.tv && focusedRow
            readonly property color ink: lit ? Theme.canvas : Theme.text
            scale: lit ? 1.02 : 1
            z: lit ? 1 : 0
            color: lit ? Theme.text : Theme.card
            border.width: focusedRow && !lit && !Theme.quietFocus ? Theme.s(2) : 0
            border.color: Theme.accent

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
                    color: row.ink
                    font.pixelSize: Theme.big ? Theme.s(16) : Theme.bodySize
                    font.weight: nav.tv || nav.phone ? Font.Bold : Font.Normal
                    elide: Text.ElideMiddle
                }
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    text: row.askDelete ? "Move " + row.entry.name + " to the " + downloadsPage.bin + "?"
                        : (row.running && row.entry.percent > 0 ? row.entry.percent + "%  ·  " : "") + row.entry.detail
                    color: row.entry.state === "failed" ? Theme.error : row.lit ? Theme.mix(Theme.canvas, Theme.text, 0.65) : Theme.muted
                    font.pixelSize: Theme.big ? Theme.s(14) : Theme.smallSize
                    wrapMode: Text.WordWrap
                    elide: Text.ElideMiddle
                    maximumLineCount: 2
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
                    iconColor: row.ink
                    tip: "Play"
                    onClicked: downloadsPage.playDownload(row.entry)
                }
                IconButton {
                    objectName: "pauseDownload"
                    visible: row.entry.canPause
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "pause"
                    iconSize: Theme.s(18)
                    iconColor: row.ink
                    tip: "Pause"
                    onClicked: downloads.pause(row.entry.id)
                }
                IconButton {
                    objectName: "resumeDownload"
                    visible: row.entry.canResume
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "download"
                    iconSize: Theme.s(18)
                    iconColor: row.ink
                    tip: "Resume"
                    onClicked: downloadsPage.report(downloads.resume(row.entry.id))
                }
                IconButton {
                    objectName: "restartDownload"
                    visible: row.entry.canRestart
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "refresh"
                    iconSize: Theme.s(18)
                    iconColor: row.ink
                    tip: "Restart from the beginning"
                    onClicked: downloadsPage.report(downloads.restart(row.entry.id))
                }
                IconButton {
                    visible: (row.entry.state === "done" || row.entry.state === "seeding") && !row.askDelete
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "folder"
                    iconSize: Theme.s(18)
                    iconColor: row.ink
                    tip: "Open the download folder"
                    onClicked: downloads.openFolder()
                }
                IconButton {
                    objectName: "deleteDownload"
                    visible: row.entry.canPlay && !row.askDelete
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "trash"
                    iconSize: Theme.s(18)
                    iconColor: row.ink
                    tip: "Delete the file"
                    onClicked: row.askDelete = true
                }
                IconButton {
                    objectName: "cancelDownload"
                    visible: row.running || row.paused
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "close"
                    iconSize: Theme.s(18)
                    iconColor: row.ink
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
