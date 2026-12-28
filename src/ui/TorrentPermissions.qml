import QtQuick
import "Notices.js" as Notices

SettingsGroup {
    title: qsTr("Torrents and copyright")
    shortTitle: qsTr("Torrents")
    SettingNote { text: Notices.copyright(); topPadding: Theme.s(4); bottomPadding: Theme.s(10) }
    SettingSwitch {
        objectName: "settingsTorrents"
        title: Notices.torrentsTitle()
        detail: Notices.torrentsDetail()
        checked: preferences.useTorrents
        onToggled: on => {
            preferences.useTorrents = on
            if (!on) preferences.allowUploads = false
        }
    }
    SettingSwitch {
        objectName: "settingsUploads"
        title: Notices.uploadsTitle()
        detail: Notices.uploadsDetail()
        enabledHere: preferences.useTorrents
        checked: preferences.allowUploads
        onToggled: on => preferences.allowUploads = on
    }
    SettingSwitch {
        objectName: "settingsFindStreams"
        title: qsTr("Automatically search for streams")
        detail: qsTr("When enabled, add-ons are queried when you open a movie. Otherwise, select Find streams manually. In both cases, add-ons receive your IP address and the movie ID.")
        checked: preferences.findStreamsAutomatically
        onToggled: on => preferences.findStreamsAutomatically = on
    }
}
