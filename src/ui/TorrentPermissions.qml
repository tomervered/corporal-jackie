import QtQuick
import "Notices.js" as Notices

SettingsGroup {
    title: "Torrents and copyright"
    SettingNote { text: Notices.copyright; topPadding: Theme.s(4); bottomPadding: Theme.s(10) }
    SettingSwitch {
        objectName: "settingsTorrents"
        title: Notices.torrentsTitle
        detail: Notices.torrentsDetail
        checked: preferences.useTorrents
        onToggled: on => {
            preferences.useTorrents = on
            if (!on) preferences.allowUploads = false
        }
    }
    SettingSwitch {
        objectName: "settingsUploads"
        title: Notices.uploadsTitle
        detail: Notices.uploadsDetail
        enabledHere: preferences.useTorrents
        checked: preferences.allowUploads
        onToggled: on => preferences.allowUploads = on
    }
    SettingSwitch {
        objectName: "settingsFindStreams"
        title: "Find streams automatically when I open a movie"
        detail: "Off: a movie's page shows a Find streams button, and the add-ons are asked only when you press it. On: they are asked as soon as you open the movie. They receive the same thing either way: the movie's id and your IP address."
        checked: preferences.findStreamsAutomatically
        onToggled: on => preferences.findStreamsAutomatically = on
    }
}
