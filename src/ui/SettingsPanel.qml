import QtQuick
import CorporalJackie.Player   // FilePicker
import "Format.js" as Format

// Settings (press P), a page of groups that each open on their own:
// Appearance, Picture, Subtitles, Torrents and copyright, Privacy, Torrent
// storage, Posters and images, History and backup. Binds to `session` for
// playback options, and to `preferences`, `caches`, `graphics` and
// `library` for the rest.
Item {
    id: panel

    signal closeRequested()
    // The room a control has inside a category, and whether the page is
    // phone-narrow: there, wide controls wrap.
    readonly property real rowSpace: body.width - Theme.s(36)
    readonly property bool narrow: body.width < Theme.s(560)

    // Gallery look (Tomer, 2026-12-13): on a wide page the categories are a
    // column on the left and the picked one's rows are big cards on the
    // right (as the Marquee mock-up). On a narrow page (a phone) the
    // categories are a list of cards; one opens over the list, with a way
    // back at its top.
    readonly property bool wide: width >= Theme.s(720)
    // Android TV (TV mock-up 11-settings, 2026-12-13): "Settings" in the
    // middle, the categories as a row of tabs under it, and the picked
    // one's rows as one centred column of big rows, each a name and a value.
    readonly property bool tv: Theme.tenFoot && wide
    // What a weak TV box is spared, as switches on a strong one.
    readonly property bool tvChoices: !Theme.lightVersion && typeof input !== "undefined" && input.tvDevice
    property var groups: []
    property int current: 0
    property bool picking: true          // narrow: the list shows, not a category
    readonly property bool listShown: !wide && picking
    // A TV and a phone list the categories in the mock-ups' order
    // (11-settings); the ones they do not show come after.
    readonly property var tvOrder: [qsTr("Appearance"), qsTr("Picture"), qsTr("Subtitles"), qsTr("Downloads"), qsTr("Torrents"), qsTr("Privacy"), qsTr("Backup")]
    function listGroups() {
        const all = Array.prototype.filter.call(body.children, c => c.title !== undefined && c.available === true)
        if (!screenOrder) return all
        const rank = g => { const i = tvOrder.indexOf(g.shortTitle); return i < 0 ? tvOrder.length : i }
        return all.map((g, i) => [g, i]).sort((a, b) => rank(a[0]) - rank(b[0]) || a[1] - b[1]).map(p => p[0])
    }
    // The layout can change while Settings is open (tests, a window moved to a TV).
    readonly property bool screenOrder: tv || Theme.phone
    function relist() { groups = listGroups(); pick(0) }
    Component.onCompleted: relist()
    onTvChanged: relist()
    onScreenOrderChanged: relist()
    function pick(index) {
        current = Math.max(0, Math.min(index, groups.length - 1))
        // The list's own arrow keys step from its currentIndex: keep it on
        // the category shown, or Right jumped on from a stale one (Tomer,
        // 2026-12-15: Appearance to Storage in one press).
        categoryList.currentIndex = current
        for (let k = 0; k < groups.length; ++k) groups[k].expanded = k === current
        flick.contentY = 0
    }
    // Opens one category from the list (a click, Enter, A).
    function enter(index) {
        pick(index)
        picking = false
        Qt.callLater(() => groups[current].focusHeader())
    }
    function takeFocus() {
        if (wide || picking) categoryList.itemAtIndex(current)?.forceActiveFocus()
        else groups[current]?.focusHeader()
    }
    // Opens one category (by its English title).
    function openGroup(title) {
        const index = groups.findIndex(g => g.title === qsTr(title))
        if (index < 0) return
        pick(index)
        picking = false
    }

    // Clicks and scrolls on the page stay here, away from the video below.
    MouseArea { anchors.fill: parent; acceptedButtons: Qt.AllButtons; onWheel: wheel => wheel.accepted = true }
    // Settings opens at its first category (on a phone, at the list).
    onVisibleChanged: if (visible) {
        caches.measure(); panel.confirmClear = false; panel.result = ""; panel.importAsks = []
        if (groups.length > 0) { pick(0); picking = true }
    }

    property bool confirmClear: false
    property string result: ""      // what the last export or import did
    property url importFile         // an import waiting for a yes or no...
    property var importAsks: []     // ...to the add-ons and folders it adds

    function finishImport(withAddonsAndFolders) {
        panel.result = library.importFrom(panel.importFile, withAddonsAndFolders) || qsTr("Imported.")
        panel.importAsks = []
        panel.importFile = ""
    }

    // The colours changed by hand, by mode.
    readonly property var colorEdits: preferences.colorEdits || {}
    // One colour of the current look, as Appearance edits it.
    function setColor(key, value) {
        const own = Object.assign({}, colorEdits[Theme.mode], { [key]: value.toString().slice(0, 7) })
        preferences.colorEdits = Object.assign({}, colorEdits, { [Theme.mode]: own })
    }
    // The four colours in use now.
    function currentColors() {
        return { accent: Theme.accent.toString(), canvas: Theme.canvas.toString(), panel: Theme.panel.toString(), text: Theme.text.toString() }
    }
    function paletteKey(colors) {
        return [colors.accent, colors.canvas, colors.panel, colors.text].join("/").toLowerCase()
    }
    // A palette is [name, colours, mode]: a mode with no changes, or Custom
    // with the palette's four colours.
    function usePalette(entry) {
        const [, c, mode] = entry
        preferences.setTheme(mode, mode !== "custom" ? editsWithout(mode)
            : Object.assign({}, colorEdits, { custom: { accent: c.accent, canvas: c.canvas, panel: c.panel, text: c.text } }))
    }
    function editsWithout(mode) {
        const edits = Object.assign({}, colorEdits)
        delete edits[mode]
        return edits
    }
    readonly property var palettes: Theme.palettes.concat((preferences.savedPalettes || []).map(p => [p.name, p, "custom", true]))
    readonly property string liveKey: Theme.mode === "custom" ? paletteKey(currentColors()) : ""
    function inUse(palette) {
        return Theme.mode === palette[2]
            && (palette[2] === "custom" ? paletteKey(palette[1]) === liveKey : !colorEdits[palette[2]])
    }
    // The name of the palette in use, for the TV's palette row.
    function nameOf(palette) { return palette[3] ? palette[0] : qsTr(palette[0]) }   // the built-in names are translated
    readonly property string paletteName: nameOf(palettes.find(inUse) || [QT_TR_NOOP("Custom")])

    // --- The categories ------------------------------------------------------
    component CategoryEntry: ItemDelegate {
        id: entry
        required property var modelData
        required property int index
        readonly property bool picked: panel.wide && panel.current === index
        width: ListView.view ? ListView.view.width : Theme.s(240)
        height: panel.wide ? Theme.s(44) : Theme.s(73)
        leftPadding: Theme.s(panel.wide ? 14 : mirrored ? 17 : 19)
        rightPadding: Theme.s(panel.wide ? 14 : mirrored ? 19 : 17)
        focusPolicy: Qt.StrongFocus
        Accessible.name: modelData.title
        Accessible.role: Accessible.Button
        onClicked: { Theme.buzz("press"); panel.wide ? panel.pick(index) : panel.enter(index) }
        // Arrows walk the list; on a wide page the right arrow goes into
        // the picked category's rows.
        Keys.onRightPressed: event => goIn(event, !Theme.rtl)
        Keys.onLeftPressed: event => goIn(event, Theme.rtl)
        function goIn(event, inward) {
            event.accepted = inward && panel.wide && !panel.tv
            if (event.accepted) panel.groups[panel.current].focusHeader()
        }
        onActiveFocusChanged: if (activeFocus && panel.wide && panel.current !== index) panel.pick(index)
        contentItem: Item {
            Icon {
                id: entryIcon
                anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                name: entry.modelData.iconName
                size: Theme.s(panel.wide ? 18 : 26)
                color: entry.picked ? Theme.text : panel.wide ? Theme.muted : Theme.accent
            }
            Column {
                anchors { left: entryIcon.right; leftMargin: Theme.s(panel.wide ? 12 : 18); right: chevron.left; rightMargin: Theme.s(8); verticalCenter: parent.verticalCenter }
                spacing: Theme.s(2)
                PlainText {
                    width: parent.width
                    text: entry.modelData.title
                    color: entry.picked || !panel.wide ? Theme.text : Theme.muted
                    font.pixelSize: panel.wide ? Theme.bodySize : Theme.s(17)
                    font.weight: !panel.wide ? Font.Bold : entry.picked ? Font.DemiBold : Font.Medium
                    elide: Text.ElideRight
                }
                PlainText {
                    width: parent.width
                    visible: !panel.wide && text !== ""
                    text: entry.modelData.summary
                    color: Theme.muted
                    font.pixelSize: Theme.big ? Theme.s(14) : Theme.smallSize
                    elide: Text.ElideRight
                }
            }
            Icon {
                id: chevron
                anchors { right: parent.right; verticalCenter: parent.verticalCenter }
                visible: !panel.wide
                name: "chevronRight"
                size: Theme.s(panel.wide ? 18 : 22)
                color: Theme.muted
            }
        }
        background: Rectangle {
            radius: panel.wide ? Theme.s(10) : Theme.s(15)
            color: entry.down ? Theme.fillPressed : entry.picked ? Theme.fill : entry.hovered ? Theme.hover
                 : panel.wide ? "transparent" : Theme.card
            border.width: entry.visualFocus && !Theme.quietFocus ? Theme.s(2) : 0
            border.color: Theme.accent
        }
    }
    // A TV category tab: the short name in a pill; the picked one is bright.
    component CategoryTab: ItemDelegate {
        id: tab
        required property var modelData
        required property int index
        readonly property bool picked: panel.current === index
        height: Theme.s(31)
        leftPadding: Theme.s(15); rightPadding: Theme.s(15)
        focusPolicy: Qt.StrongFocus
        Accessible.name: modelData.title
        Accessible.role: Accessible.PageTab
        onClicked: panel.pick(index)
        // Down goes into the picked category's rows.
        Keys.onDownPressed: panel.groups[panel.current].focusHeader()
        onActiveFocusChanged: if (activeFocus && panel.current !== index) panel.pick(index)
        contentItem: PlainText {
            text: tab.modelData.shortTitle
            font.pixelSize: Theme.s(14)
            font.weight: Font.Medium
            color: tab.activeFocus ? Theme.canvas : tab.picked ? Theme.accentText : Theme.muted
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: height / 2
            // The category shown stands out in the accent (as the TV's page
            // tabs); the focused one is white.
            color: tab.activeFocus ? Theme.text : tab.picked ? Theme.accent : tab.hovered ? Theme.hover : "transparent"
        }
    }
    Component { id: categoryEntry; CategoryEntry {} }
    Component { id: categoryTab; CategoryTab {} }
    PlainText {
        id: tvTitle
        visible: panel.tv
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top }
        text: qsTr("Settings")
        color: Theme.text
        font.pixelSize: Theme.s(29)
        font.weight: Font.ExtraBold
    }
    ListView {
        id: categoryList
        objectName: "settingsCategories"
        // Coming back from the rows lands on the category they belong to,
        // not the one that happens to sit nearest (InputRouter).
        function focusEntry() { return itemAtIndex(panel.current) }
        visible: panel.wide || panel.picking
        orientation: panel.tv ? ListView.Horizontal : ListView.Vertical
        x: panel.tv ? Math.round((panel.width - width) / 2) : Theme.rtl ? panel.width - width : 0
        y: panel.tv ? tvTitle.height + Theme.s(15) : 0
        height: panel.tv ? Theme.s(31) : panel.height
        width: panel.tv ? Math.min(contentWidth, panel.width) : panel.wide ? Math.min(Theme.s(250), panel.width * 0.3) : panel.width
        spacing: panel.tv ? Theme.s(9) : panel.wide ? Theme.s(2) : Theme.s(9)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        keyNavigationEnabled: true
        model: panel.groups
        delegate: panel.tv ? categoryTab : categoryEntry
        bottomMargin: panel.tv ? 0 : Theme.s(16)
    }

    // A narrow page's way back from a category to the list.
    ItemDelegate {
        id: backToList
        objectName: "settingsBackToList"
        visible: !panel.wide && !panel.picking
        anchors { left: parent.left; top: parent.top }
        height: visible ? Theme.s(40) : 0
        leftPadding: Theme.s(mirrored ? 12 : 4); rightPadding: Theme.s(mirrored ? 4 : 12)
        focusPolicy: Qt.StrongFocus
        Accessible.name: qsTr("All settings")
        onClicked: { panel.picking = true; Qt.callLater(panel.takeFocus) }
        Keys.onBackPressed: clicked()
        contentItem: Row {
            spacing: Theme.s(6)
            Icon { anchors.verticalCenter: parent.verticalCenter; name: "back"; size: Theme.s(18); color: Theme.link }
            PlainText { anchors.verticalCenter: parent.verticalCenter; text: qsTr("All settings"); color: Theme.link; font.pixelSize: Theme.bodySize; font.weight: Font.DemiBold }
        }
        background: Rectangle {
            radius: height / 2
            color: backToList.down ? Theme.fillPressed : backToList.hovered ? Theme.hover : "transparent"
            border.width: backToList.visualFocus ? Theme.s(2) : 0
            border.color: Theme.accent
        }
    }

    Flickable {
        id: flick
        visible: !panel.listShown
        anchors { left: panel.wide && !panel.tv ? categoryList.right : parent.left; leftMargin: panel.wide && !panel.tv ? Theme.s(28) : 0
                  right: parent.right; top: panel.tv ? categoryList.bottom : panel.wide ? parent.top : backToList.bottom
                  topMargin: panel.tv ? Theme.s(33) : panel.wide ? 0 : Theme.s(8)
                  bottom: parent.bottom }
        contentHeight: body.implicitHeight + Theme.s(24)
        clip: true
        boundsBehavior: Flickable.StopAtBounds
        ScrollBar.vertical: ScrollBar {}

        Column {
            id: body
            width: panel.tv ? Math.min(Theme.s(667), flick.width - Theme.s(40)) : Math.min(Theme.s(920), flick.width - Theme.s(14))
            x: panel.tv ? (flick.width - width) / 2 : Theme.rtl ? flick.width - width : 0
            topPadding: panel.tv ? Theme.s(6) : 0
            spacing: 0

            // --- Appearance ----------------------------------------------------------
            SettingsGroup {
                id: appearanceGroup
                objectName: "settingsAppearance"
                title: qsTr("Appearance")
                iconName: "palette"
                summary: qsTr("Size, language, colors, player halo")
                // How big everything is. Auto follows the window's size
                // (Main.qml, docs/GUI_SCALING.md).
                SettingChoice {
                    objectName: "interfaceSize"
                    title: Theme.tenFoot ? qsTr("Interface size") : qsTr("Interface Scaling")
                    detail: qsTr("Auto adjusts the interface to the window size and optimizes it for viewing from a distance on displays of 45 inches or larger. TV mode applies this layout to any display. Select a fixed size to disable automatic scaling.")
                    options: [["auto", qsTr("Auto (fit the window)")], ["tv", qsTr("TV (across the room)")], ["90", "90%"], ["100", "100%"], ["115", "115%"],
                              ["130", "130%"], ["150", "150%"], ["175", "175%"], ["200", "200%"], ["250", "250%"]]
                    value: preferences.interfaceSize
                    onPicked: v => preferences.interfaceSize = v
                }
                SettingChoice {
                    objectName: "languageChoice"
                    title: qsTr("Language")
                    detail: qsTr("The words of the app. Titles, plots and subtitles come from your add-ons in their own languages.")
                    options: languages.choices
                    value: languages.current
                    onPicked: v => preferences.language = v
                }
                // One list: the built-in looks, the ready-made palettes and
                // the ones the person saved. Commando Jackie and OLED black
                // are modes of their own; the rest set the Custom mode.
                SettingRow {
                    objectName: "colorPalettes"
                    // A TV: "Color palette  ●●●  Olive  ›", OK opens the tiles
                    // (TV mock-up 11).
                    tvExpands: true
                    tvValue: panel.paletteName
                    tvDots: [Theme.accent, Theme.canvas, Theme.text]
                    title: Theme.tenFoot ? qsTr("Color palette") : qsTr("Color Palettes")
                    detail: qsTr("Saved and imported palettes appear here.")
                    Flow {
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
                            model: panel.palettes
                            AbstractButton {
                                id: paletteButton
                                required property var modelData
                                readonly property var colors: modelData[1]
                                readonly property bool chosen: panel.inUse(modelData)
                                objectName: "palette-" + modelData[0]
                                width: Theme.s(104); height: Theme.s(58)
                                hoverEnabled: true
                                // A TV: the focused tile grows with a white edge
                                // (Tomer, 2026-12-15: no focus showed on them).
                                readonly property bool tvLit: Theme.tenFoot && activeFocus
                                readonly property bool lit: chosen || visualFocus || hovered
                                scale: tvLit ? 1.1 : 1
                                z: tvLit ? 1 : 0
                                Behavior on scale { enabled: Theme.animations; NumberAnimation { duration: 120 } }
                                Accessible.name: (chosen ? qsTr("%1 palette, chosen") : qsTr("%1 palette")).arg(panel.nameOf(modelData))
                                onClicked: panel.usePalette(modelData)
                                background: Rectangle {
                                    radius: Theme.s(7)
                                    color: paletteButton.colors.canvas
                                    border.width: paletteButton.tvLit ? Theme.s(3) : paletteButton.lit ? Theme.s(2) : 1
                                    border.color: paletteButton.tvLit ? Theme.canvas : paletteButton.lit ? Theme.accent : Theme.line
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
                                    PlainText {
                                        anchors { left: parent.left; right: parent.right; leftMargin: Theme.s(8); rightMargin: Theme.s(6); bottom: parent.bottom; bottomMargin: Theme.s(4) }
                                        text: panel.nameOf(paletteButton.modelData)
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
                                    anchors { right: parent.right; rightMargin: -Theme.s(6) }
                                    y: -Theme.s(6)
                                    width: Theme.s(22); height: Theme.s(22)
                                    iconName: "close"
                                    iconSize: Theme.s(11)
                                    tip: qsTr("Remove %1").arg(paletteButton.modelData[0])
                                    background: Rectangle { radius: Theme.s(11); color: Theme.panel; border.color: Theme.line }
                                    onClicked: preferences.removePalette(paletteButton.modelData[0])
                                }
                            }
                        }
                    }
                }
                SettingRow {
                    visible: !Theme.tenFoot   // colour pickers want a mouse
                    title: qsTr("Customize")
                    detail: qsTr("Adjust the color palette of the interface and player.")
                    Grid {
                        columns: panel.narrow ? 1 : 2
                        columnSpacing: Theme.s(18)
                        rowSpacing: Theme.s(8)
                        Repeater {
                            model: [["accent", qsTr("Accent")], ["canvas", qsTr("Background")], ["panel", qsTr("Panels")], ["text", qsTr("Text")]]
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
                                    Accessible.name: qsTr("%1 color").arg(swatchRow.modelData[1])
                                    Tip { shown: swatch.hovered; text: qsTr("Change the %1 color").arg(swatchRow.modelData[1].toLowerCase()) }
                                    background: Rectangle {
                                        radius: Theme.s(5)
                                        color: Theme.canvas
                                        border.width: swatch.visualFocus ? Theme.s(2) : 1
                                        border.color: swatch.visualFocus ? Theme.accent : Theme.line
                                        Rectangle { anchors { fill: parent; margins: Theme.s(4) } radius: Theme.s(3); color: Theme[swatchRow.modelData[0]] }
                                    }
                                    onClicked: { colorPopup.key = swatchRow.modelData[0]; colorPopup.parent = swatch; colorPopup.open() }
                                }
                                PlainText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Theme.s(86)
                                    text: swatchRow.modelData[1]
                                    color: Theme.text
                                    font.pixelSize: Theme.smallSize + 1
                                }
                                PlainText {
                                    anchors.verticalCenter: parent.verticalCenter
                                    readonly property string presetName: Format.colorName(Theme[swatchRow.modelData[0]])
                                    text: presetName !== "" ? qsTr(presetName) : Theme[swatchRow.modelData[0]].toString().toUpperCase()
                                    color: Theme.muted
                                    font.family: presetName !== "" ? Qt.application.font.family : "monospace"
                                    font.pixelSize: Theme.smallSize
                                }
                            }
                        }
                    }
                }
                SettingActions {
                    visible: !Theme.tenFoot
                    title: qsTr("Restore palette's colors")
                    AppButton {
                        text: qsTr("Restore defaults")
                        enabled: !!panel.colorEdits[Theme.mode] && Theme.mode !== "custom"
                        onClicked: preferences.colorEdits = panel.editsWithout(Theme.mode)
                    }
                }
                SettingRow {
                    id: saveRow
                    visible: !Theme.tenFoot
                    title: qsTr("Save Palette")
                    detail: saveRow.result || qsTr("Name it to add it to Color Palettes, or export it to a file to share.")
                    property string result: ""
                    Flow {
                        // Field, Save and Export on one line where they fit.
                        width: Math.min(Theme.s(170) + Theme.s(260), panel.rowSpace)
                        spacing: Theme.s(6)
                        AppField {
                            id: paletteName
                            objectName: "paletteName"
                            width: Theme.s(170)
                            placeholderText: qsTr("Palette Name")
                            maximumLength: 40
                            onAccepted: saveButton.clicked()
                        }
                        AppButton {
                            id: saveButton
                            objectName: "savePalette"
                            text: qsTr("Save")
                            enabled: paletteName.text.trim() !== ""
                            onClicked: {
                                const name = paletteName.text.trim()
                                const error = preferences.savePalette(name, panel.currentColors())
                                if (error === "") panel.usePalette([name, panel.currentColors(), "custom"])
                                saveRow.result = error || qsTr("Saved as %1.").arg(name)
                            }
                        }
                        AppButton {
                            objectName: "exportColors"
                            text: qsTr("Export…")
                            onClicked: colorsExportDialog.open()
                        }
                    }
                }
                SettingActions {
                    id: importRow
                    visible: !Theme.tenFoot
                    title: qsTr("Import a Palette")
                    detail: importRow.result || qsTr("Load a palette file someone shared. It is added to Color Palettes and used.")
                    property string result: ""
                    AppButton {
                        objectName: "importColors"
                        text: qsTr("Import…")
                        onClicked: colorsImportDialog.open()
                    }
                }
                SettingChoice {
                    objectName: "playerHalo"
                    title: Theme.tenFoot ? qsTr("Player control halo") : qsTr("Player Control Halo")
                    detail: qsTr("Customize the gradient behind the playback controls. Light panel colors use charcoal controls for contrast.")
                    options: [["full", qsTr("Full")], ["half", qsTr("Half")], ["little", qsTr("Just a little")], ["off", qsTr("Off")]]
                    value: preferences.playerHalo
                    onPicked: v => preferences.playerHalo = v
                }
            }

            // --- Picture ------------------------------------------------------------
            PictureSettings { id: pictureGroup; iconName: "picture"; summary: qsTr("Decoding, upscaling, lighter video drawing") }

            // --- Subtitles ------------------------------------------------------------
            SubtitleSettings { id: subtitlesGroup; iconName: "captions"; summary: qsTr("Size, color, language") }

            // --- Torrents and copyright -----------------------------------------
            TorrentPermissions { id: torrentsGroup; iconName: "magnet"; summary: qsTr("Play torrents, uploads") }

            // --- What may be contacted ------------------------------------------
            PrivacySettings { id: privacyGroup; iconName: "shield"; summary: qsTr("Built-in add-ons, DHT, trackers") }

            // --- Torrents --------------------------------------------------------
            TorrentStorageSettings { iconName: "drive"; summary: qsTr("Memory or disk"); available: !Theme.lightVersion }

            // --- Downloads ---------------------------------------------------------
            DownloadSettings { iconName: "downloads"; summary: qsTr("Folder, speed") }

            // --- Images ------------------------------------------------------------
            SettingsGroup {
                id: imagesGroup
                title: qsTr("Posters and images")
                shortTitle: qsTr("Posters")
                iconName: "picture"
                summary: qsTr("Poster disk space")
                SettingChoice {
                    title: qsTr("Disk space for posters")
                    options: [[100, qsTr("100 MB")], [250, qsTr("250 MB")], [500, qsTr("500 MB")], [1000, qsTr("1 GB")]]
                    value: caches.imageCacheMB
                    onPicked: v => caches.imageCacheMB = v
                }
                SettingActions {
                    title: qsTr("Image cache")
                    detail: caches.busy ? qsTr("Measuring…") : caches.imageCacheUsed !== "" ? qsTr("Using %1. Posters are kept so lists show quickly.").arg(caches.imageCacheUsed) : ""
                    AppButton { text: qsTr("Clear image cache"); enabled: !caches.busy; onClicked: caches.clearImages() }
                }
            }

            // --- History and library -------------------------------------------------
            SettingsGroup {
                id: historyGroup
                title: qsTr("History and backup")
                shortTitle: qsTr("Backup")
                iconName: "history"
                summary: qsTr("Watch history, export, import")
                SettingSwitch {
                    title: qsTr("Save watch history")
                    detail: qsTr("When disabled, new activity is not added to History or Continue Watching. Existing entries remain until manually cleared.")
                    checked: library.keepHistory
                    onToggled: on => library.keepHistory = on
                }
                SettingActions {
                    title: qsTr("Watch history")
                    detail: qsTr("%n video(s). Continue Watching comes from this. Clearing it also clears the log files, which name what played.", "", library.historyCount)
                    AppButton {
                        text: panel.confirmClear ? qsTr("Clear all history?") : qsTr("Clear watch history")
                        onClicked: {
                            if (!panel.confirmClear) { panel.confirmClear = true; return }
                            library.clearHistory()
                            panel.confirmClear = false
                        }
                    }
                }
                SettingActions {
                    title: qsTr("Back up or move")
                    detail: qsTr("Export your library, history, add-ons and folders to a single file. Importing merges data with your existing collection. Credentials, signed stream URLs and add-on settings are excluded. Add-ons requiring configuration are listed for manual setup.")
                    AppButton { text: qsTr("Export…"); onClicked: exportDialog.open() }
                    AppButton { text: qsTr("Import…"); onClicked: importDialog.open() }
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
                    SettingNote { text: qsTr("This file also adds these. Add them only if you know where the file came from:") }
                    Repeater {
                        model: panel.importAsks
                        SettingNote { required property string modelData; text: "•  " + modelData }
                    }
                    Row {
                        anchors.left: parent.left
                        spacing: Theme.s(8)
                        AppButton { text: qsTr("Add them too"); onClicked: panel.finishImport(true) }
                        AppButton { text: qsTr("Import without them"); onClicked: panel.finishImport(false) }
                        AppButton { text: qsTr("Cancel"); onClicked: { panel.importAsks = []; panel.importFile = "" } }
                    }
                }
                SettingNote { visible: panel.result !== ""; text: panel.result }
                SettingNote { visible: library.storageError !== ""; text: library.storageError }
            }

            // --- Misc ----------------------------------------------------------------
            SettingsGroup {
                id: miscGroup
                title: qsTr("Misc")
                iconName: "more"
                summary: desktop.available ? qsTr("Screenshots, next episode, Start menu, links") : Theme.device ? qsTr("Screenshots, next episode, vibration") : qsTr("Screenshots, next episode, controllers")
                SettingSwitch {
                    objectName: "screenshotsToggle"
                    title: qsTr("Screenshots")
                    detail: qsTr("Save the current video frame to Pictures › Corporal Jackie using the S key or Take screenshot menu item. Disabling this option removes both.")
                    checked: preferences.screenshots
                    onToggled: on => preferences.screenshots = on
                }
                SettingSwitch {
                    objectName: "autoNextToggle"
                    title: qsTr("Play next episode by itself")
                    detail: qsTr("Near the end of an episode, a card offers the next one. With this on, it counts down 10 seconds and plays the next episode from the same release, asking your add-ons for its streams by itself. Off, the card waits for Watch now.")
                    checked: preferences.autoNextEpisode
                    onToggled: on => preferences.autoNextEpisode = on
                }
                SettingSwitch {
                    objectName: "discoverPreviewsToggle"
                    visible: Theme.device === null && !panel.tvChoices
                    title: qsTr("Previews on Discover")
                    detail: qsTr("Rest the pointer on a poster to see its details and trailer. The add-on that has the title is asked for its details, as when you open it.")
                    checked: preferences.discoverPreviews
                    onToggled: on => preferences.discoverPreviews = on
                }
                SettingSwitch {
                    objectName: "vibrationToggle"
                    visible: Theme.device !== null
                    title: qsTr("Vibration")
                    detail: qsTr("A short buzz when you tap a button or a switch. It also follows your phone's touch vibration setting: when that is off, nothing buzzes.")
                    checked: preferences.vibration
                    onToggled: on => preferences.vibration = on
                }
                SettingSwitch {
                    objectName: "remoteBackToggle"
                    visible: Theme.device !== null
                    title: qsTr("Back button goes back in the app")
                    detail: qsTr("The remote's Back button (a phone's back gesture) closes the open panel, the player's bar, then the video, and goes to the page before. Off: Android's own Back.")
                    checked: preferences.remoteBack
                    onToggled: on => preferences.remoteBack = on
                }
                SettingSwitch {
                    objectName: "upToSeekBarToggle"
                    visible: Theme.device !== null || (typeof input !== "undefined" && input.tvDevice)
                    title: qsTr("Up in the player stops at the time bar")
                    detail: qsTr("With the player's bar showing, Up from its buttons lands on the time bar: left and right then jump 10 seconds, Down goes back to the buttons.")
                    checked: preferences.upToSeekBar
                    onToggled: on => preferences.upToSeekBar = on
                }
                SettingSwitch {
                    objectName: "tvAnimationsToggle"
                    visible: panel.tvChoices
                    title: qsTr("Animations")
                    detail: qsTr("Buttons and posters move smoothly. Needs a strong TV box.")
                    checked: preferences.tvAnimations
                    onToggled: on => preferences.tvAnimations = on
                }
                SettingSwitch {
                    objectName: "tvPosterEffectsToggle"
                    visible: panel.tvChoices
                    title: qsTr("Poster effects")
                    detail: qsTr("Round corners, and a shadow behind the picked poster. Needs a strong TV box.")
                    checked: preferences.tvPosterEffects
                    onToggled: on => preferences.tvPosterEffects = on
                }
                SettingSwitch {
                    objectName: "tvUpscalingToggle"
                    visible: panel.tvChoices
                    title: qsTr("Upscaling")
                    detail: qsTr("Sharpens videos smaller than the screen. It takes a strong graphics chip: most TV boxes stutter with it.")
                    checked: preferences.tvUpscaling
                    onToggled: on => preferences.tvUpscaling = on
                }
                SettingSwitch {
                    objectName: "startMenuToggle"
                    visible: desktop.available
                    title: qsTr("Show in the Start menu")
                    detail: qsTr("Adds Corporal Jackie to the Start menu, so Windows search finds it. If you move the app's folder, the shortcut follows the next time the app opens.")
                    checked: desktop.startMenuShortcut
                    onToggled: on => desktop.startMenuShortcut = on
                }
                SettingSwitch {
                    objectName: "openLinksToggle"
                    visible: desktop.available
                    title: qsTr("Open magnet and Stremio links from the browser")
                    detail: qsTr("Clicking a magnet: or stremio:// link opens it in Corporal Jackie. Add-on links still ask before they install. Turning this off gives the links back to the app that had them.")
                    checked: desktop.openLinks
                    onToggled: on => desktop.openLinks = on
                }
                SettingActions {
                    visible: desktop.available && desktop.linksNeedWindowsChoice
                    title: qsTr("Windows sends these links to another app")
                    detail: qsTr("Pick Corporal Jackie for MAGNET and STREMIO in Windows Settings › Default apps.")
                    AppButton { text: qsTr("Open Default apps"); onClicked: desktop.openWindowsDefaultApps() }
                }
                // A short manual: no button pictures on the screens (Tomer,
                // 2026-12-13: people know a controller by now). Part of Misc,
                // not a category of its own (Tomer, 2026-12-15). A TV shows
                // the row; OK opens the manual in place.
                SettingRow {
                    id: controllerManual
                    objectName: "controllerManual"
                    title: qsTr("Controller and remote")
                    tvExpands: true
                    tvValue: qsTr("Show")
                    onTvOpenChanged: if (tvOpen) Qt.callLater(() => {
                        const top = controllerManual.mapToItem(flick.contentItem, 0, 0).y - Theme.s(12)
                        flick.contentY = Math.max(0, Math.min(top, flick.contentHeight - flick.height))
                    })
                    Column {
                        width: panel.rowSpace - Theme.s(36)
                        spacing: Theme.s(4)
                        Repeater {
                            model: [
                                qsTr("Left stick or D-pad: move between buttons and lists. A: select. B: back. LB and RB: previous and next page. Y: search."),
                                qsTr("Player: A pauses or plays and shows the bar. D-pad or left stick: move a ring over the player's buttons (along the bar, up to Back and Close), then A presses the ringed one; in an open panel they move through its rows. Right stick left and right: jump 10 seconds, held for more. Right stick up and down: volume. LT and RT: jump 1 minute. LB and RB: chapters. B: close the panel, then the ring, then the bar, then the video. X: audio and subtitles. View: volume. Menu: player settings. Right stick click: stats."),
                                qsTr("A TV remote works the same way as the D-pad: arrows move, OK selects, Back goes back. In the player, while the bar is hidden, left and right jump 10 seconds; up, down or OK show the bar, and then the arrows move the ring.")
                            ]
                            SettingNote {
                                required property string modelData
                                color: controllerManual.lit ? Theme.mix(Theme.canvas, Theme.text, 0.25) : Theme.muted
                                text: modelData
                            }
                        }
                    }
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
                anchors.left: parent.left
                columns: 6
                spacing: Theme.s(6)
                Repeater {
                    model: Format.colorPresets()
                    AbstractButton {
                        id: presetButton
                        required property var modelData
                        objectName: "colorPreset-" + modelData[1]
                        width: Theme.s(34); height: Theme.s(30)
                        hoverEnabled: true
                        Accessible.name: qsTr(modelData[1])
                        Tip { shown: presetButton.hovered; text: presetButton.Accessible.name }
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
                anchors.left: parent.left
                text: qsTr("Other color…")
                onClicked: { colorDialog.key = colorPopup.key; const color = Theme[colorPopup.key]; colorPopup.close(); colorDialog.show(color) }
            }
        }
    }
    ColorPicker {
        id: colorDialog
        objectName: "colorDialog"
        property string key
        parent: panel.Window.contentItem
        anchors.centerIn: parent
        onPicked: color => panel.setColor(key, color)
        onClosed: if (colorPopup.parent) colorPopup.parent.forceActiveFocus()   // back on its swatch
    }
    FilePicker {
        id: exportDialog
        title: qsTr("Export library and history")
        mode: FilePicker.SaveFile
        defaultSuffix: "json"
        nameFilters: [qsTr("Corporal Jackie export (*.json)")]
        onAccepted: panel.result = library.exportTo(selected) || qsTr("Exported.")
    }
    FilePicker {
        id: importDialog
        title: qsTr("Import library and history")
        nameFilters: [qsTr("Corporal Jackie export (*.json)"), qsTr("All files (*)")]
        onAccepted: {
            panel.result = ""
            panel.importFile = selected
            panel.importAsks = library.importAsks(selected)
            if (panel.importAsks.length === 0)
                panel.finishImport(false)
        }
    }
    FilePicker {
        id: colorsExportDialog
        title: qsTr("Export colors")
        mode: FilePicker.SaveFile
        defaultSuffix: "json"
        nameFilters: [qsTr("Corporal Jackie colors (*.json)")]
        onAccepted: saveRow.result = preferences.exportColors(selected, paletteName.text, panel.currentColors()) || qsTr("Exported.")
    }
    FilePicker {
        id: colorsImportDialog
        title: qsTr("Import colors")
        nameFilters: [qsTr("Corporal Jackie colors (*.json)"), qsTr("All files (*)")]
        onAccepted: importRow.result = preferences.importColors(selected) || qsTr("Imported and added to Color Palettes.")
    }
}
