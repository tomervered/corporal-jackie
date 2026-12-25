import QtQuick
import CorporalJackie.Player   // FilePicker

SettingsGroup {
    title: "Torrent storage"
    shortTitle: "Storage"
    SettingSwitch {
        title: "Cache torrents in memory only"
        detail: "Video data is stored in RAM instead of on disk, reducing SSD wear. Seeking beyond the cached portion requires downloading it again."
        checked: preferences.torrentsInMemory
        onToggled: on => preferences.torrentsInMemory = on
    }
    SettingChoice {
        visible: preferences.torrentsInMemory
        title: "Memory limit"
        options: [[512, "512 MB"], [1024, "1 GB"], [2048, "2 GB"], [4096, "4 GB"]]
        value: preferences.memoryCapMB
        onPicked: v => preferences.memoryCapMB = v
    }
    SettingChoice {
        visible: !preferences.torrentsInMemory
        title: "Disk cache limit"
        detail: "Cache watched videos for faster subsequent playback. The oldest cached files are removed when the limit is reached."
        options: [[5, "5 GB"], [10, "10 GB"], [20, "20 GB"], [50, "50 GB"]]
        value: preferences.diskCacheGB
        onPicked: v => preferences.diskCacheGB = v
    }
    SettingActions {
        visible: !preferences.torrentsInMemory
        title: "Cache folder"
        detail: preferences.cacheFolder + "\nPick a folder on a hard disk to keep torrent writes off your SSD."
        AppButton { text: "Change…"; onClicked: cacheFolderPicker.open() }
        AppButton {
            text: "Default"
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
        Text {
            textFormat: Text.PlainText
            id: restartNote
            anchors { fill: parent; margins: Theme.s(8) }
            text: "Changes to torrent storage take effect after restarting Corporal Jackie."
            color: Theme.text
            font.pixelSize: Theme.smallSize
            wrapMode: Text.WordWrap
        }
    }
    SettingActions {
        title: "Disk cache usage"
        detail: caches.busy ? "Measuring…" : caches.torrentCacheUsed !== "" ? "Using " + caches.torrentCacheUsed + ". What is playing now is kept." : ""
        AppButton { text: "Clear torrent cache"; enabled: !caches.busy; onClicked: caches.clearTorrents() }
    }

    FilePicker {
        id: cacheFolderPicker
        mode: FilePicker.Folder
        title: "Select torrent cache folder"
        onAccepted: preferences.setCacheFolder(selected)
    }
}
