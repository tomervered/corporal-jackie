import QtQuick
import QtQuick.Dialogs

SettingsGroup {
    objectName: "downloadsGroup"
    title: "Downloads"
    SettingActions {
        title: "Download Folder"
        detail: downloads.folder + "\nVideos you download are saved here, apart from the torrent cache."
        AppButton { text: "Change…"; onClicked: downloadFolderPicker.open() }
        AppButton {
            text: "Default"
            visible: downloads.customFolder
            onClicked: downloads.resetFolder()
        }
    }
    SectionLabel { section: "Advanced" }
    SettingSwitch {
        objectName: "normalTorrentsToggle"
        title: "Download torrents in standard mode"
        detail: "Prioritize rare pieces and save directly to the download folder. Completed downloads can continue seeding. When disabled, prioritize sequential downloading to allow playback before the download finishes."
        checked: downloads.normalTorrents
        onToggled: on => downloads.normalTorrents = on
    }

    FolderDialog {
        id: downloadFolderPicker
        title: "Choose where downloads are saved"
        onAccepted: downloads.setFolder(selectedFolder)
    }
}
