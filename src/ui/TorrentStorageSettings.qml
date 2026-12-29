import QtQuick
import CorporalJackie.Player   // FilePicker

SettingsGroup {
    title: qsTr("Torrent storage")
    shortTitle: qsTr("Storage")
    SettingSwitch {
        title: qsTr("Cache torrents in memory only")
        detail: qsTr("Video data is stored in RAM instead of on disk, reducing SSD wear. Seeking beyond the cached portion requires downloading it again.")
        checked: preferences.torrentsInMemory
        onToggled: on => preferences.torrentsInMemory = on
    }
    SettingChoice {
        visible: preferences.torrentsInMemory
        title: qsTr("Memory limit")
        options: [[512, qsTr("512 MB")], [1024, qsTr("1 GB")], [2048, qsTr("2 GB")], [4096, qsTr("4 GB")]]
        value: preferences.memoryCapMB
        onPicked: v => preferences.memoryCapMB = v
    }
    SettingChoice {
        visible: !preferences.torrentsInMemory
        title: qsTr("Disk cache limit")
        detail: qsTr("Cache watched videos for faster subsequent playback. The oldest cached files are removed when the limit is reached.")
        options: [[5, qsTr("5 GB")], [10, qsTr("10 GB")], [20, qsTr("20 GB")], [50, qsTr("50 GB")]]
        value: preferences.diskCacheGB
        onPicked: v => preferences.diskCacheGB = v
    }
    SettingActions {
        visible: !preferences.torrentsInMemory
        title: qsTr("Cache folder")
        detail: preferences.cacheFolder + "\n" + qsTr("Pick a folder on a hard disk to keep torrent writes off your SSD.")
        AppButton { text: qsTr("Change…"); onClicked: cacheFolderPicker.open() }
        AppButton {
            text: qsTr("Default")
            visible: preferences.customCacheFolder
            onClicked: preferences.resetCacheFolder()
        }
    }
    Rectangle {
        visible: preferences.restartNeeded
        width: parent.width
        height: restartNote.implicitHeight + Theme.s(16)
        radius: Theme.s(6)
        color: Theme.raised
        border.color: Theme.accent
        PlainText {
            id: restartNote
            anchors { fill: parent; margins: Theme.s(8) }
            text: qsTr("Changes to torrent storage take effect after restarting Corporal Jackie.")
            color: Theme.text
            font.pixelSize: Theme.smallSize
            wrapMode: Text.WordWrap
        }
    }
    SettingActions {
        title: qsTr("Disk cache usage")
        detail: caches.busy ? qsTr("Measuring…") : caches.torrentCacheUsed !== "" ? qsTr("Using %1. What is playing now is kept.").arg(caches.torrentCacheUsed) : ""
        AppButton { text: qsTr("Clear torrent cache"); enabled: !caches.busy; onClicked: caches.clearTorrents() }
    }

    FilePicker {
        id: cacheFolderPicker
        mode: FilePicker.Folder
        title: qsTr("Select torrent cache folder")
        onAccepted: preferences.setCacheFolder(selected)
    }
}
