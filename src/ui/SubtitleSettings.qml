import QtQuick
import QtQuick.Controls.Basic
import "Format.js" as Format

SettingsGroup {
    id: subtitleSettings

    function setSubtitleStyle(key, value) {
        const style = session.subtitleStyle
        style[key] = value
        session.subtitleStyle = style
    }

    title: "Subtitles"
    // A sample line, drawn the way the player will draw it, over a
    // drawing from Gertie the Dinosaur (Winsor McCay, 1914, public
    // domain; images/README.md).
    Item { width: 1; height: Theme.s(12) }
    Loader {
        width: Math.min(parent.width, Theme.s(560))
        height: active ? Math.round(width * 9 / 16) : 0
        active: subtitleSettings.visible && subtitleSettings.expanded
        sourceComponent: SubtitlePreview {}
    }
    Item { width: 1; height: Theme.s(12) }
    // Which add-on subtitles show (OpenSubtitles sends many languages):
    // a drop-down list with a tick per language.
    SettingRow {
        id: languagesRow
        title: "Languages"
        detail: "Subtitles from add-ons (like OpenSubtitles) in these languages. English comes first and turns on by itself while it is ticked; with English off, the first ticked language there is."
        readonly property var choices: subtitleSettings.visible && subtitleSettings.expanded ? preferences.subtitleLanguageChoices() : []
        readonly property var tickedNames: choices.filter(c => preferences.subtitleLanguages.indexOf(c.code) >= 0).map(c => c.name)
        AppButton {
            id: languagesButton
            objectName: "subtitleLanguagesButton"
            width: Theme.s(220)
            text: languagesRow.tickedNames.length === 0 ? "None"
                : languagesRow.tickedNames.length <= 2 ? languagesRow.tickedNames.join(", ")
                : languagesRow.tickedNames.slice(0, 2).join(", ") + " and " + (languagesRow.tickedNames.length - 2) + " more"
            Accessible.name: "Subtitle languages: " + text
            onClicked: languagePopup.open()
            Popup {
                id: languagePopup
                objectName: "subtitleLanguagesPopup"
                // Under the button, its right edge on the button's; moved up
                // and in to stay inside the window.
                x: languagesButton.width - width
                y: languagesButton.height + Theme.s(4)
                margins: Theme.s(12)
                width: Math.max(languagesButton.width, Theme.s(260))
                height: Math.min(languageList.contentHeight + Theme.s(8), Theme.s(380))
                padding: Theme.s(4)
                onOpened: languageList.forceActiveFocus()
                background: Rectangle { color: Theme.panel; radius: Theme.radius; border.color: Theme.line }
                contentItem: ListView {
                    id: languageList
                    objectName: "subtitleLanguageList"
                    clip: true
                    keyNavigationEnabled: true
                    model: languagesRow.choices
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
                            Text {
                                textFormat: Text.PlainText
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
        text: "The subtitle playing now is a picture (from a Blu-ray or DVD): only its size, and White, change it. White turns it grey-white."
    }
    SettingChoice {
        title: "Font"
        enabledHere: session.supports("SubtitleStyle") && !session.pictureSubtitle
        options: subtitleSettings.visible && subtitleSettings.expanded
                 ? [["", "Default"]].concat(Qt.fontFamilies().map(font => [font, font])) : []
        value: session.subtitleStyle.font
        onPicked: v => subtitleSettings.setSubtitleStyle("font", v)
    }
    SettingChoice {
        title: "Size"
        detail: "While watching, G makes subtitles bigger and Shift+G smaller."
        options: Format.subtitleSizes
        value: Math.round(session.subtitleScale * 100) / 100
        onPicked: v => session.subtitleScale = v
    }
    SettingChoice {
        title: "Color"
        options: Format.subtitleColors
        value: session.subtitleStyle.color.toUpperCase()
        onPicked: v => subtitleSettings.setSubtitleStyle("color", v)
    }
    SettingChoice {
        title: "Outline"
        enabledHere: !session.pictureSubtitle
        options: Format.subtitleOutlines
        value: session.subtitleStyle.outline
        onPicked: v => subtitleSettings.setSubtitleStyle("outline", v)
    }
    SettingChoice {
        title: "Background"
        enabledHere: !session.pictureSubtitle
        options: Format.subtitleBackgrounds
        value: session.subtitleStyle.background
        onPicked: v => subtitleSettings.setSubtitleStyle("background", v)
    }
    SettingSwitch {
        title: "Also restyle subtitles that have their own look"
        enabledHere: !session.pictureSubtitle
        detail: "Some subtitles (often anime) come with their own fonts and placement. Off keeps those as they are."
        checked: session.subtitleStyle.restyleAll
        onToggled: on => subtitleSettings.setSubtitleStyle("restyleAll", on)
    }
}
