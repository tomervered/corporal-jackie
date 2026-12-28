import QtQuick
import "Format.js" as Format

SettingsGroup {
    id: subtitleSettings

    function setSubtitleStyle(key, value) {
        const style = session.subtitleStyle
        style[key] = value
        session.subtitleStyle = style
    }

    title: qsTr("Subtitles")
    // A sample line, drawn the way the player will draw it, over a
    // drawing from Gertie the Dinosaur (Winsor McCay, 1914, public
    // domain; images/README.md).
    Item { width: 1; height: Theme.s(12) }
    // A TV: a smaller sample, in the middle (Tomer, 2026-12-15: it took
    // the whole screen there).
    Loader {
        width: Math.min(parent.width, Theme.s(Theme.tenFoot ? 330 : 560))
        x: Theme.tenFoot ? (parent.width - width) / 2 : Theme.rtl ? parent.width - width : 0
        height: active ? Math.round(width * 9 / 16) : 0
        active: subtitleSettings.visible && subtitleSettings.expanded
        sourceComponent: SubtitlePreview {}
    }
    Item { width: 1; height: Theme.s(12) }
    // Off: the add-ons' subtitles in the order they sent them, none turned
    // on by itself; the languages below then change nothing.
    SettingSwitch {
        objectName: "subtitleLanguagesFirst"
        title: qsTr("Preferred languages first")
        detail: qsTr("When enabled, your preferred languages come first and one is selected automatically. Otherwise, subtitles are listed as the add-ons send them.")
        checked: preferences.subtitleLanguagesFirst
        onToggled: on => preferences.subtitleLanguagesFirst = on
    }
    // Which add-on subtitles show (OpenSubtitles sends many languages):
    // a drop-down list with a tick per language.
    SettingRow {
        visible: preferences.subtitleLanguagesFirst
        id: languagesRow
        title: qsTr("Languages")
        detail: qsTr("Preferred subtitle languages for add-ons. They come first in the subtitle list, and English takes priority when enabled. The first one found is selected automatically. Other languages stay in the list after them.")
        readonly property var choices: subtitleSettings.visible && subtitleSettings.expanded ? preferences.subtitleLanguageChoices() : []
        readonly property var tickedNames: choices.filter(c => preferences.subtitleLanguages.indexOf(c.code) >= 0).map(c => c.name)
        // A TV: the row names them; OK opens the list (Tomer, 2026-12-15).
        tvValue: languagesButton.text
        AppButton {
            id: languagesButton
            objectName: "subtitleLanguagesButton"
            width: Theme.s(220)
            text: languagesRow.tickedNames.length === 0 ? qsTr("None")
                : languagesRow.tickedNames.length <= 2 ? languagesRow.tickedNames.join(", ")
                : qsTr("%1 and %2 more").arg(languagesRow.tickedNames.slice(0, 2).join(", ")).arg(languagesRow.tickedNames.length - 2)
            Accessible.name: qsTr("Subtitle languages: %1").arg(text)
            onClicked: languagePopup.open()
            Popup {
                id: languagePopup
                objectName: "subtitleLanguagesPopup"
                // Under the button, its right edge on the button's; moved up
                // and in to stay inside the window.
                x: Theme.rtl ? 0 : languagesButton.width - width
                y: languagesButton.height + Theme.s(4)
                margins: Theme.s(12)
                width: Math.max(languagesButton.width, Theme.s(260))
                height: Math.min(languageList.contentHeight + Theme.s(8), Theme.s(380))
                padding: Theme.s(4)
                // The ticked languages are on top, so they are not looked for
                // in the whole list. The order is taken when the list opens:
                // ticking one does not move it under the pointer.
                property var shown: []
                onAboutToShow: shown = languagesRow.choices.filter(c => preferences.subtitleLanguages.indexOf(c.code) >= 0)
                                       .concat(languagesRow.choices.filter(c => preferences.subtitleLanguages.indexOf(c.code) < 0))
                onOpened: languageList.forceActiveFocus()
                background: Rectangle { color: Theme.panel; radius: Theme.radius; border.color: Theme.line }
                contentItem: ListView {
                    id: languageList
                    objectName: "subtitleLanguageList"
                    clip: true
                    keyNavigationEnabled: true
                    model: languagePopup.shown
                    ScrollIndicator.vertical: ScrollIndicator {}
                    Keys.onSpacePressed: if (currentItem) currentItem.toggle()
                    Keys.onReturnPressed: if (currentItem) currentItem.toggle()
                    delegate: ItemDelegate {
                        id: languageEntry
                        required property var modelData
                        required property int index
                        readonly property bool ticked: preferences.subtitleLanguages.indexOf(modelData.code) >= 0
                        function toggle() { preferences.setSubtitleLanguage(modelData.code, !ticked) }
                        width: ListView.view.width
                        highlighted: ListView.isCurrentItem && languageList.activeFocus
                        Accessible.role: Accessible.CheckBox
                        Accessible.checkable: true
                        Accessible.checked: ticked
                        Accessible.name: modelData.name
                        onClicked: { languageList.currentIndex = index; toggle() }
                        contentItem: Row {
                            spacing: Theme.s(10)
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: Theme.s(18)
                                height: width
                                radius: Theme.s(4)
                                color: languageEntry.ticked ? Theme.accent : "transparent"
                                border.color: languageEntry.ticked ? Theme.accent : Theme.line
                                Icon {
                                    anchors.centerIn: parent
                                    visible: languageEntry.ticked
                                    name: "check"
                                    size: Theme.s(14)
                                    color: Theme.accentText
                                }
                            }
                            PlainText {
                                anchors.verticalCenter: parent.verticalCenter
                                text: languageEntry.modelData.name
                                color: Theme.text
                                font.pixelSize: Theme.bodySize
                            }
                        }
                        background: Rectangle { color: languageEntry.highlighted || languageEntry.hovered ? Theme.raised : "transparent" }
                    }
                }
            }
        }
    }
    SettingNote {
        objectName: "pictureSubtitleSettingsNote"
        visible: session.pictureSubtitle
        text: qsTr("The current subtitle track uses image-based subtitles (Blu-ray or DVD). Only size and the White option apply. White converts subtitles to off-white.")
    }
    SettingChoice {
        title: qsTr("Font")
        enabledHere: session.capabilities.includes("SubtitleStyle") && !session.pictureSubtitle
        options: subtitleSettings.visible && subtitleSettings.expanded
                 ? [["", qsTr("Default")]].concat(Qt.fontFamilies().map(font => [font, font])) : []
        value: session.subtitleStyle.font
        onPicked: v => subtitleSettings.setSubtitleStyle("font", v)
    }
    SettingChoice {
        title: qsTr("Size")
        detail: qsTr("During playback, press G to increase subtitle size or Shift+G to decrease it.")
        options: Format.subtitleSizes()
        value: Math.round(session.subtitleScale * 100) / 100
        onPicked: v => session.subtitleScale = v
    }
    SettingChoice {
        title: qsTr("Color")
        options: Format.subtitleColors()
        value: session.subtitleStyle.color.toUpperCase()
        onPicked: v => subtitleSettings.setSubtitleStyle("color", v)
    }
    SettingChoice {
        title: qsTr("Outline")
        enabledHere: !session.pictureSubtitle
        options: Format.subtitleOutlines()
        value: session.subtitleStyle.outline
        onPicked: v => subtitleSettings.setSubtitleStyle("outline", v)
    }
    SettingChoice {
        title: qsTr("Background")
        enabledHere: !session.pictureSubtitle
        options: Format.subtitleBackgrounds()
        value: session.subtitleStyle.background
        onPicked: v => subtitleSettings.setSubtitleStyle("background", v)
    }
    SettingSwitch {
        title: qsTr("Override embedded subtitle styling")
        enabledHere: !session.pictureSubtitle
        detail: qsTr("Override custom subtitle fonts, styling and positioning (often used in anime). When disabled, the original styling is preserved.")
        checked: session.subtitleStyle.restyleAll
        onToggled: on => subtitleSettings.setSubtitleStyle("restyleAll", on)
    }
}
