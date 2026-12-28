import QtQuick
import CorporalJackie.Player   // FilePicker

SettingsGroup {
    objectName: "downloadsGroup"
    title: qsTr("Downloads")
    SettingActions {
        title: Theme.tenFoot ? qsTr("Download folder") : qsTr("Download Folder")
        detail: downloads.folder + "\n" + qsTr("Videos you download are saved here, apart from the torrent cache.")
        // A TV: "Download folder   Movies  ›", OK picks another (Tomer,
        // 2026-12-15: the Change… button was not a TV row).
        tvValue: downloads.folder.replace(/[\\/]+$/, "").split(/[\\/]/).pop() || downloads.folder
        AppButton { text: qsTr("Change…"); Accessible.name: qsTr("Change download folder"); onClicked: downloadFolderPicker.open() }
        AppButton {
            text: qsTr("Default")
            visible: downloads.customFolder && !Theme.tenFoot
            onClicked: downloads.resetFolder()
        }
    }
    // A TV: a quiet heading over the rows, as the mock-up's (Tomer,
    // 2026-12-15: the small link-coloured label did not fit there).
    SectionLabel {
        section: Theme.tenFoot ? qsTr("ADVANCED") : qsTr("Advanced")
        color: Theme.tenFoot ? Theme.muted : Theme.link
        font.pixelSize: Theme.tenFoot ? Theme.s(13) : Theme.bodySize
        font.letterSpacing: Theme.tenFoot ? Theme.s(1.5) : 0
        width: parent.width
        leftPadding: Theme.tenFoot ? Theme.s(24) : 0
        rightPadding: leftPadding
        topPadding: Theme.tenFoot ? Theme.s(18) : Theme.s(14)
    }
    SettingSwitch {
        objectName: "normalTorrentsToggle"
        title: qsTr("Download torrents in standard mode")
        detail: qsTr("Prioritize rare pieces and save directly to the download folder. Completed downloads can continue seeding. When disabled, prioritize sequential downloading to allow playback before the download finishes.")
        checked: downloads.normalTorrents
        onToggled: on => downloads.normalTorrents = on
    }

    FilePicker {
        id: downloadFolderPicker
        mode: FilePicker.Folder
        title: qsTr("Choose where downloads are saved")
        onAccepted: downloads.setFolder(selected)
    }
}
