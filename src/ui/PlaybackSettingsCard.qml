import QtQuick
import "Format.js" as Format

// Playback settings (a phone and a TV: Player settings): Speed and
// Picture each on one line at every size, then More picture settings,
// the upscaler and the stats (mock-up 15). A computer adds a few rows
// under them: the screenshot, the keyboard shortcuts and all settings.
PlayerCard {
    id: card
    objectName: "settingsPopup"
    visible: bar.openPanel === "settings"
    title: bar.desktop ? qsTr("Playback Settings") : qsTr("Player settings")

    // A row that opens its choices; one is open at a time.
    component Choices: PanelChoices {
        open: card.bar.openChoice === key
        onToggled: card.bar.openChoice = open ? "" : key
    }
    component CardLabel: PlainText {
        leftPadding: Theme.s(4)
        topPadding: Theme.s(4)
        bottomPadding: Theme.s(7)
        color: Theme.mix(Theme.pText, Theme.pPanel, 0.62)
        font.pixelSize: Theme.big ? Theme.s(14) : Theme.s(12)
    }
    // Choices side by side in equal shares of the card's width.
    component ChoiceLine: Row {
        id: line
        property var options: []    // [[value, label], ...]
        property var current
        property string itemName
        signal picked(var value)
        width: parent ? parent.width : Theme.s(300)
        spacing: Theme.s(6)
        Repeater {
            model: line.options
            PlayerPill {
                required property var modelData
                objectName: line.itemName
                width: (line.width - line.spacing * (line.options.length - 1)) / line.options.length
                leftPadding: Theme.s(4)
                rightPadding: Theme.s(4)
                fitText: true
                text: modelData[1]
                selected: line.current === modelData[0]
                onClicked: line.picked(modelData[0])
            }
        }
    }

    CardLabel { text: qsTr("Speed") }
    ChoiceLine {
        itemName: "speedChip"
        options: [0.5, 0.75, 1, 1.25, 1.5, 2].map(v => [v, v + "×"])
        current: Math.round(session.speed * 100) / 100
        onPicked: v => session.speed = v
    }
    CardLabel { text: qsTr("Picture"); topPadding: Theme.s(10) }
    ChoiceLine {
        itemName: "fitChip"
        options: [["", qsTr("Original")], ["crop", qsTr("Crop to screen")], ["stretch", qsTr("Fit to screen")]]
        current: session.screenFit
        enabled: session.capabilities.includes("Crop")
        onPicked: v => session.setScreenFit(v)
    }
    Item { width: 1; height: Theme.s(8) }
    PanelRow {
        objectName: "pictureItem"
        label: qsTr("More picture settings")
        value: bar.pictureChanged ? qsTr("Changed  ›") : "›"
        onClicked: bar.togglePanel("picture")
    }
    Choices {
        key: "upscaler"
        label: qsTr("Upscaler")
        chevron: false
        visible: Theme.upscaling && session.upscalers.length > 1
        options: session.upscalers.map(name => [name, Format.upscalerLabel(name)])
        current: session.upscaler
        onPicked: v => session.upscaler = v
    }
    PanelRow {
        objectName: "diagnosticsItem"
        label: qsTr("Stats for nerds")
        value: bar.desktop ? "I" : ""   // no pad hints anywhere (Tomer, 2026-12-13)
        selected: bar.statsShown
        onClicked: bar.statsRequested()
    }
    // The video elsewhere: its link (a magnet for a torrent), or VLC
    // (Android: the apps that open videos). A TV has no clipboard to use.
    PanelRow {
        objectName: "copyLinkItem"
        visible: externalPlayer.link !== "" && !bar.tv
        label: bar.desktop ? qsTr("Copy Link") : qsTr("Copy link")
        onClicked: { bar.closePanel(); externalPlayer.copyLink() }
    }
    PanelRow {
        objectName: "openElsewhereItem"
        visible: externalPlayer.canOpen
        label: externalPlayer.openLabel
        value: bar.desktop ? "↗" : ""
        onClicked: { bar.closePanel(); externalPlayer.open() }
    }
    CardLine { visible: bar.desktop }
    PanelRow {
        visible: preferences.screenshots && bar.desktop
        label: qsTr("Take Screenshot")
        value: "S"
        enabled: session.capabilities.includes("Screenshot")
        onClicked: session.screenshot()
    }
    PanelRow {
        objectName: "shortcutsItem"
        visible: bar.desktop
        label: qsTr("Keyboard Shortcuts")
        onClicked: bar.togglePanel("shortcuts")
    }
    PanelRow {
        visible: bar.desktop
        label: qsTr("All Settings")
        value: "↗"
        onClicked: { bar.closePanel(); bar.settingsRequested() }
    }
}
