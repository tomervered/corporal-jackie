import QtQuick
import QtQuick.Controls.Basic
import "Format.js" as Format
import QtQuick.Dialogs

// Settings (press P), a page of groups that each open on their own:
// Appearance, Picture, Subtitles, Torrents and copyright, Privacy, Torrent
// storage, Posters and images, History and backup. Binds to `session` for
// playback options, and to `preferences`, `caches`, `graphics` and
// `library` for the rest.
Item {
    id: panel

    signal closeRequested()
    // The room a control has inside a settings group (its 16 px margins), and
    // whether the page is phone-narrow: there, wide controls wrap.
    readonly property real rowSpace: body.width - Theme.s(32)
    readonly property bool narrow: body.width < Theme.s(560)

    function takeFocus() { appearanceGroup.focusHeader() }
    // Opens one group (by its title) and scrolls to it.
    function openGroup(title) {
        for (let index = 0; index < body.children.length; ++index) {
            const group = body.children[index]
            if (group.title !== title) continue
            group.expanded = true
            Qt.callLater(() => {
                const bottom = Math.max(0, flick.contentHeight - flick.height)
                flick.contentY = Math.min(group.y, bottom)
            })
            return
        }
    }

    // Clicks and scrolls on the page stay here, away from the video below.
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: wheel => wheel.accepted = true }
    onVisibleChanged: if (visible) { caches.measure(); panel.confirmClear = false; panel.result = ""; panel.importAsks = [] }

    property bool confirmClear: false
    property string result: ""      // what the last export or import did
    property url importFile         // an import waiting for a yes or no...
    property var importAsks: []     // ...to the add-ons and folders it adds

    function finishImport(withAddonsAndFolders) {
        const error = library.importFrom(panel.importFile, withAddonsAndFolders)
        panel.result = error !== "" ? error : "Imported."
        panel.importAsks = []
        panel.importFile = ""
    }

    // One colour of the current look, as Appearance edits it.
    function setColor(key, value) {
        const edits = JSON.parse(JSON.stringify(preferences.colorEdits || {}))
        const own = edits[Theme.mode] || {}
        own[key] = value.toString().slice(0, 7)
        edits[Theme.mode] = own
        preferences.colorEdits = edits
    }
    // The four colours in use now.
    function currentColors() {
        return { accent: Theme.accent.toString(), canvas: Theme.canvas.toString(), panel: Theme.panel.toString(), text: Theme.text.toString() }
    }
    function paletteKey(colors) {
        return [colors.accent, colors.canvas, colors.panel, colors.text].join("/").toLowerCase()
    }
    function usePalette(entry) {
        const edits = JSON.parse(JSON.stringify(preferences.colorEdits || {}))
        if (entry[2] !== "custom") {
            delete edits[entry[2]]
        } else {
            const c = entry[1]
            edits.custom = { accent: c.accent, canvas: c.canvas, panel: c.panel, text: c.text }
        }
        preferences.setTheme(entry[2], edits)
    }
    function resetColors() {
        const edits = JSON.parse(JSON.stringify(preferences.colorEdits || {}))
        delete edits[Theme.mode]
        preferences.colorEdits = edits
    }

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: body.implicitHeight + Theme.s(24)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        Column {
            id: body
            width: Math.min(Theme.s(920), flick.width - Theme.s(14))
            spacing: Theme.s(8)

            // --- Appearance ----------------------------------------------------------
            SettingsGroup {
                id: appearanceGroup
                objectName: "settingsAppearance"
                title: "Appearance"
                expanded: true
                // How big everything is. Auto follows the window's size
                // (Main.qml, docs/GUI_SCALING.md).
                SettingChoice {
                    objectName: "interfaceSize"
                    title: "Interface Scaling"
                    detail: "Auto adjusts the interface to the window size and optimizes it for viewing from a distance on displays of 45 inches or larger. TV mode applies this layout to any display. Select a fixed size to disable automatic scaling."
                    options: [["auto", "Auto (fit the window)"], ["tv", "TV (across the room)"], ["90", "90%"], ["100", "100%"], ["115", "115%"],
                              ["130", "130%"], ["150", "150%"], ["175", "175%"], ["200", "200%"], ["250", "250%"]]
                    value: preferences.interfaceSize
                    onPicked: v => preferences.interfaceSize = v
                }
                // One list: the built-in looks, the ready-made palettes and
                // the ones the person saved. Commando Jackie and OLED black
                // are modes of their own; the rest set the Custom mode.
                SettingRow {
                    objectName: "colorPalettes"
                    title: "Color Palettes"
                    detail: "Saved and imported palettes appear here."
                    Flow {
                        id: palettePicker
                        readonly property string liveKey: Theme.mode === "custom" ? panel.paletteKey(panel.currentColors()) : ""
                        // Four tiles to a row at every size. The width is the
                        // tiles' own, each rounded as it is drawn: 440 x scale
                        // rounded on its own came out a pixel short at a scale
                        // of 1.65 and the fourth tile fell to the next row (three
                        // to a row, a ragged last row; Tomer, 2026-11-30).
                        // On a phone-narrow page, as many as fit (Android, 2026-12-07:
                        // four ran off the right edge).
                        readonly property int perRow: Math.max(1, Math.min(4, Math.floor((panel.rowSpace + Theme.s(8)) / (Theme.s(104) + Theme.s(8)))))
                        width: perRow * Theme.s(104) + (perRow - 1) * Theme.s(8)
                        spacing: Theme.s(8)
                        Repeater {
                            model: Theme.palettes.concat((preferences.savedPalettes || []).map(p => [p.name, p, "custom", true]))
                            AbstractButton {
                                id: paletteButton
                                required property var modelData
                                readonly property var colors: modelData[1]
                                readonly property string mode: modelData[2]
                                readonly property string key: mode === "custom" ? panel.paletteKey(colors) : ""
                                readonly property bool chosen: Theme.mode === mode && (mode === "custom"
                                    ? key === palettePicker.liveKey : !(preferences.colorEdits || {})[mode])
                                objectName: "palette-" + modelData[0]
                                width: Theme.s(104); height: Theme.s(58)
                                hoverEnabled: true
                                Accessible.name: modelData[0] + " palette" + (chosen ? ", chosen" : "")
                                onClicked: panel.usePalette(modelData)
                                background: Rectangle {
                                    radius: Theme.s(7)
                                    color: paletteButton.colors.canvas
                                    border.width: paletteButton.chosen || paletteButton.visualFocus || paletteButton.hovered ? Theme.s(2) : 1
                                    border.color: paletteButton.chosen || paletteButton.visualFocus || paletteButton.hovered ? Theme.accent : Theme.line
                                    Rectangle {
                                        anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.s(5) }
                                        height: Theme.s(20)
                                        radius: Theme.s(4)
                                        color: paletteButton.colors.panel
                                        Rectangle {
                                            anchors { left: parent.left; leftMargin: Theme.s(6); verticalCenter: parent.verticalCenter }
                                            width: Theme.s(26); height: Theme.s(8); radius: Theme.s(4)
                                            color: paletteButton.colors.accent
                                        }
                                        Icon {
                                            visible: paletteButton.chosen
                                            anchors { right: parent.right; rightMargin: Theme.s(4); verticalCenter: parent.verticalCenter }
                                            name: "check"
                                            size: Theme.s(14)
                                            color: paletteButton.colors.text
                                        }
                                    }
                                    Text {
                                        textFormat: Text.PlainText
                                        anchors { left: parent.left; right: parent.right; leftMargin: Theme.s(8); rightMargin: Theme.s(6); bottom: parent.bottom; bottomMargin: Theme.s(4) }
                                        text: paletteButton.modelData[0]
                                        color: paletteButton.colors.text
                                        font.pixelSize: Theme.s(11)
                                        lineHeight: 0.95
                                        wrapMode: Text.WordWrap
                                        maximumLineCount: 2
                                        elide: Text.ElideRight
                                    }
                                }
                                // A saved palette can be taken off the list.
                                IconButton {
                                    visible: paletteButton.modelData[3] === true && paletteButton.hovered
                                    x: parent.width - width + Theme.s(6); y: -Theme.s(6)
                                    width: Theme.s(22); height: Theme.s(22)
                                    iconName: "close"
                                    iconSize: Theme.s(11)
                                    tip: "Remove " + paletteButton.modelData[0]
                                    background: Rectangle { radius: Theme.s(11); color: Theme.panel; border.color: Theme.line }
                                    onClicked: preferences.removePalette(paletteButton.modelData[0])
                                }
                            }
                        }
                    }
                }
                SettingRow {
                    title: "Customize"
                    detail: "Adjust the color palette of the interface and player."
                    Grid {
                        columns: panel.narrow ? 1 : 2
                        columnSpacing: Theme.s(18)
                        rowSpacing: Theme.s(8)
                        Repeater {
                            model: [["accent", "Accent"], ["canvas", "Background"], ["panel", "Panels"], ["text", "Text"]]
                            Row {
                                id: swatchRow
                                required property var modelData
                                readonly property bool locked: Theme.mode === "oled" && (modelData[0] === "canvas" || modelData[0] === "panel")
                                spacing: Theme.s(8)
                                opacity: locked ? 0.45 : 1
                                AbstractButton {
                                    id: swatch
                                    objectName: "swatch-" + swatchRow.modelData[0]
                                    width: Theme.s(34); height: Theme.s(30)
                                    enabled: !swatchRow.locked
                                    Accessible.name: swatchRow.modelData[1] + " color"
                                    ToolTip.visible: hovered
                                    ToolTip.text: "Change the " + swatchRow.modelData[1].toLowerCase() + " color"
                                    background: Rectangle {
                                        radius: Theme.s(5)
                                        color: Theme.canvas
                                        border.width: swatch.visualFocus ? Theme.s(2) : 1
                                        border.color: swatch.visualFocus ? Theme.accent : Theme.line
                                        Rectangle { anchors { fill: parent; margins: Theme.s(4) } radius: Theme.s(3); color: Theme[swatchRow.modelData[0]] }
                                    }
                                    onClicked: { colorPopup.key = swatchRow.modelData[0]; colorPopup.parent = swatch; colorPopup.open() }
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Theme.s(86)
                                    text: swatchRow.modelData[1]
                                    color: Theme.text
                                    font.pixelSize: Theme.smallSize + 1
                                }
                                Text {
                                    textFormat: Text.PlainText
                                    anchors.verticalCenter: parent.verticalCenter
                                    readonly property string presetName: Format.colorName(Theme[swatchRow.modelData[0]])
                                    text: presetName !== "" ? presetName : Theme[swatchRow.modelData[0]].toString().toUpperCase()
                                    color: Theme.muted
                                    font.family: presetName !== "" ? Qt.application.font.family : "monospace"
                                    font.pixelSize: Theme.smallSize
                                }
                            }
                        }
                    }
                }
                SettingActions {
                    title: "Restore palette's colors"
                    AppButton {
                        text: "Restore defaults"
                        enabled: !!(preferences.colorEdits || {})[Theme.mode] && Theme.mode !== "custom"
                        onClicked: panel.resetColors()
                    }
                }
                SettingRow {
                    id: saveRow
                    title: "Save Palette"
                    detail: saveRow.result !== "" ? saveRow.result : "Name it to add it to Color Palettes, or export it to a file to share."
                    property string result: ""
                    Flow {
                        // Field, Save and Export on one line where they fit.
                        width: Math.min(Theme.s(170) + Theme.s(260), panel.rowSpace)
                        spacing: Theme.s(6)
                        AppField {
                            id: paletteName
                            objectName: "paletteName"
                            width: Theme.s(170)
                            placeholderText: "Palette Name"
                            maximumLength: 40
                            onAccepted: saveButton.clicked()
                        }
                        AppButton {
                            id: saveButton
                            objectName: "savePalette"
                            text: "Save"
                            enabled: paletteName.text.trim() !== ""
                            onClicked: {
                                const error = preferences.savePalette(paletteName.text, panel.currentColors())
                                if (error === "") panel.usePalette([paletteName.text.trim(), panel.currentColors(), "custom"])
                                saveRow.result = error !== "" ? error : "Saved as " + paletteName.text.trim() + "."
                            }
                        }
                        AppButton {
                            objectName: "exportColors"
                            text: "Export…"
                            onClicked: colorsExportDialog.open()
                        }
                    }
                }
                SettingActions {
                    id: importRow
                    title: "Import a Palette"
                    detail: importRow.result !== "" ? importRow.result : "Load a palette file someone shared. It is added to Color Palettes and used."
                    property string result: ""
                    AppButton {
                        objectName: "importColors"
                        text: "Import…"
                        onClicked: colorsImportDialog.open()
                    }
                }
                SettingChoice {
                    objectName: "playerHalo"
                    title: "Player Control Halo"
                    detail: "Customize the gradient behind the playback controls. Light panel colors use charcoal controls for contrast."
                    options: [["full", "Full"], ["half", "Half"], ["little", "Just a little"], ["off", "Off"]]
                    value: preferences.playerHalo
                    onPicked: v => preferences.playerHalo = v
                }
            }

            // --- Picture ------------------------------------------------------------
            PictureSettings { id: pictureGroup }

            // --- Subtitles ------------------------------------------------------------
            SubtitleSettings { id: subtitlesGroup }

            // --- Torrents and copyright -----------------------------------------
            TorrentPermissions { id: torrentsGroup }

            // --- What may be contacted ------------------------------------------
            PrivacySettings { id: privacyGroup }

            // --- Torrents --------------------------------------------------------
            TorrentStorageSettings {}

            // --- Downloads ---------------------------------------------------------
            DownloadSettings {}

            // --- Controller ------------------------------------------------------
            // A short manual: no button pictures on the screens (Tomer,
            // 2026-12-13: people know a controller by now).
            SettingsGroup {
                id: controllerGroup
                title: "Controller and remote"
                SettingNote { text: "Left stick or D-pad: move between buttons and lists. A: select. B: back. LB and RB: previous and next page. Y: search." }
                SettingNote { text: "Player: A pauses or plays and shows the bar. Left stick: jump 10 seconds, held for more. D-pad Left and Right: move a ring along the bar's buttons, then A presses the ringed one; in an open panel the D-pad moves through its rows. D-pad Up and Down: volume. LT and RT: jump 1 minute. B: close the panel, then the ring, then the bar, then the video. X: audio and subtitles. View: volume. Menu: player settings. Right stick click: stats." }
                SettingNote { text: "A TV remote works the same way as the D-pad: arrows move, OK selects, Back goes back. In the player its arrows and OK work like the D-pad and A." }
            }

            // --- Images ------------------------------------------------------------
            SettingsGroup {
                id: imagesGroup
                title: "Posters and images"
                SettingChoice {
                    title: "Disk space for posters"
                    options: [[100, "100 MB"], [250, "250 MB"], [500, "500 MB"], [1000, "1 GB"]]
                    value: caches.imageCacheMB
                    onPicked: v => caches.imageCacheMB = v
                }
                SettingActions {
                    title: "Image cache"
                    detail: caches.busy ? "Measuring…" : caches.imageCacheUsed !== "" ? "Using " + caches.imageCacheUsed + ". Posters are kept so lists show quickly." : ""
                    AppButton { text: "Clear image cache"; enabled: !caches.busy; onClicked: caches.clearImages() }
                }
            }

            // --- History and library -------------------------------------------------
            SettingsGroup {
                id: historyGroup
                title: "History and backup"
                SettingSwitch {
                    title: "Save watch history"
                    detail: "When disabled, new activity is not added to History or Continue Watching. Existing entries remain until manually cleared."
                    checked: library.keepHistory
                    onToggled: on => library.keepHistory = on
                }
                SettingActions {
                    title: "Watch history"
                    detail: (library.historyCount === 1 ? "1 video" : library.historyCount + " videos") + ". Continue Watching comes from this. Clearing it also clears the log files, which name what played."
                    AppButton {
                        text: panel.confirmClear ? "Clear all history?" : "Clear watch history"
                        onClicked: {
                            if (!panel.confirmClear) { panel.confirmClear = true; return }
                            library.clearHistory()
                            panel.confirmClear = false
                        }
                    }
                }
                SettingActions {
                    title: "Back up or move"
                    detail: "Export your library, history, add-ons and folders to a single file. Importing merges data with your existing collection. Credentials, signed stream URLs and add-on settings are excluded. Add-ons requiring configuration are listed for manual setup."
                    AppButton { text: "Export…"; onClicked: exportDialog.open() }
                    AppButton { text: "Import…"; onClicked: importDialog.open() }
                }
                // An export can come from someone else, so the add-ons and folders
                // it would add are listed for a yes or no first (an add-on decides
                // what plays; a folder can be another computer's share). History
                // and library items import either way.
                Column {
                    width: parent.width
                    spacing: Theme.s(8)
                    visible: panel.importAsks.length > 0
                    bottomPadding: Theme.s(8)
                    SettingNote { text: "This file also adds these. Add them only if you know where the file came from:" }
                    Repeater {
                        model: panel.importAsks
                        SettingNote { required property string modelData; text: "•  " + modelData }
                    }
                    Row {
                        spacing: Theme.s(8)
                        AppButton { text: "Add them too"; onClicked: panel.finishImport(true) }
                        AppButton { text: "Import without them"; onClicked: panel.finishImport(false) }
                        AppButton { text: "Cancel"; onClicked: { panel.importAsks = []; panel.importFile = "" } }
                    }
                }
                SettingNote { visible: panel.result !== ""; text: panel.result }
                SettingNote { visible: library.storageError !== ""; text: library.storageError }
            }

            // --- Misc ----------------------------------------------------------------
            SettingsGroup {
                id: miscGroup
                title: "Misc"
                SettingSwitch {
                    objectName: "screenshotsToggle"
                    title: "Screenshots"
                    detail: "Save the current video frame to Pictures › Corporal Jackie using the S key or Take screenshot menu item. Disabling this option removes both."
                    checked: preferences.screenshots
                    onToggled: on => preferences.screenshots = on
                }
                SettingSwitch {
                    objectName: "startMenuToggle"
                    visible: desktop.available
                    title: "Show in the Start menu"
                    detail: "Adds Corporal Jackie to the Start menu, so Windows search finds it. If you move the app's folder, the shortcut follows the next time the app opens."
                    checked: desktop.startMenuShortcut
                    onToggled: on => desktop.startMenuShortcut = on
                }
                SettingSwitch {
                    objectName: "openLinksToggle"
                    visible: desktop.available
                    title: "Open magnet and Stremio links from the browser"
                    detail: "Clicking a magnet: or stremio:// link opens it in Corporal Jackie. Add-on links still ask before they install. Turning this off gives the links back to the app that had them."
                    checked: desktop.openLinks
                    onToggled: on => desktop.openLinks = on
                }
                SettingActions {
                    visible: desktop.available && desktop.linksNeedWindowsChoice
                    title: "Windows sends these links to another app"
                    detail: "Pick Corporal Jackie for MAGNET and STREMIO in Windows Settings › Default apps."
                    AppButton { text: "Open Default apps"; onClicked: desktop.openWindowsDefaultApps() }
                }
            }
        }
    }

    // Named colors to pick from; "Other color…" opens the full picker.
    Popup {
        id: colorPopup
        objectName: "colorPopup"
        property string key
        y: parent ? parent.height + Theme.s(6) : 0
        padding: Theme.s(12)
        background: Rectangle { radius: Theme.s(10); color: Theme.overlay; border.color: Theme.line }
        Column {
            spacing: Theme.s(10)
            Grid {
                columns: 6
                spacing: Theme.s(6)
                Repeater {
                    model: Format.colorPresets
                    AbstractButton {
                        id: presetButton
                        required property var modelData
                        objectName: "colorPreset-" + modelData[1]
                        width: Theme.s(34); height: Theme.s(30)
                        hoverEnabled: true
                        Accessible.name: modelData[1]
                        ToolTip.visible: hovered
                        ToolTip.text: modelData[1]
                        onClicked: { panel.setColor(colorPopup.key, modelData[0]); colorPopup.close() }
                        background: Rectangle {
                            radius: Theme.s(5)
                            color: presetButton.modelData[0]
                            border.width: presetButton.hovered || presetButton.visualFocus ? Theme.s(2) : 1
                            border.color: presetButton.hovered || presetButton.visualFocus ? Theme.accent : Theme.line
                        }
                    }
                }
            }
            AppButton {
                text: "Other color…"
                onClicked: { colorDialog.key = colorPopup.key; colorDialog.selectedColor = Theme[colorPopup.key]; colorPopup.close(); colorDialog.open() }
            }
        }
    }
    ColorDialog {
        id: colorDialog
        property string key
        title: "Pick a color"
        onAccepted: panel.setColor(key, selectedColor)
    }
    FileDialog {
        id: exportDialog
        title: "Export library and history"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: ["Corporal Jackie export (*.json)"]
        onAccepted: {
            const error = library.exportTo(selectedFile)
            panel.result = error !== "" ? error : "Exported."
        }
    }
    FileDialog {
        id: importDialog
        title: "Import library and history"
        fileMode: FileDialog.OpenFile
        nameFilters: ["Corporal Jackie export (*.json)", "All files (*)"]
        onAccepted: {
            panel.result = ""
            panel.importFile = selectedFile
            panel.importAsks = library.importAsks(selectedFile)
            if (panel.importAsks.length === 0)
                panel.finishImport(false)
        }
    }
    FileDialog {
        id: colorsExportDialog
        title: "Export colors"
        fileMode: FileDialog.SaveFile
        defaultSuffix: "json"
        nameFilters: ["Corporal Jackie colors (*.json)"]
        onAccepted: {
            const error = preferences.exportColors(selectedFile, paletteName.text, panel.currentColors())
            saveRow.result = error !== "" ? error : "Exported."
        }
    }
    FileDialog {
        id: colorsImportDialog
        title: "Import colors"
        fileMode: FileDialog.OpenFile
        nameFilters: ["Corporal Jackie colors (*.json)", "All files (*)"]
        onAccepted: {
            const error = preferences.importColors(selectedFile)
            importRow.result = error !== "" ? error : "Imported and added to Color Palettes."
        }
    }
}
