import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic
import "Notices.js" as Notices

// Add-ons: install by link, order, remove. Installing asks first: the
// add-on is contacted only after the person agrees to the notice.
Column {
    id: addonsPage
    objectName: "addonsPage"
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    // A phone: not the field, which would bring up the keyboard.
    function takeFocus() { if (!nav.phone) addonField.forceActiveFocus() }

    property string pendingLink: ""
    // A phone (mock-up 09, 2026-12-13): the link field over a full-width
    // Install, a short line, and cards with only the on/off switch; a tap
    // on a card shows its order buttons and Remove.
    readonly property bool narrow: width < Theme.s(600)
    // A phone or a TV: the short words of the mock-ups.
    readonly property bool brief: narrow || Theme.tenFoot
    // A link offered from outside (Pages.offerAddon) goes through the same
    // question as a pasted one.
    function takeOffer() {
        if (nav.addonOffer === "") return
        pendingLink = nav.addonOffer
        nav.addonOffer = ""
    }
    Component.onCompleted: takeOffer()
    Connections {
        target: addonsPage.nav
        function onAddonOfferChanged() { addonsPage.takeOffer() }
    }
    // scheme://host of a link: the rest can hold an add-on's settings or a login.
    function siteOf(link) {
        const m = /^\s*([a-z][a-z0-9+.-]*:\/\/[^\/?#]+)/i.exec(link)
        return m ? m[1] : link.trim()
    }

    spacing: Theme.s(12)
    // A TV: one column, 800 wide, in the middle (TV mock-up 09).
    readonly property real inner: Theme.tenFoot ? Math.min(width, Theme.s(800)) : width
    leftPadding: (width - inner) / 2
    // "WikiMaze" -> "WM", "Public Domain Movies" -> "PD", "Cinemeta" -> "CI".
    function initials(name) {
        const words = (name || "").split(/[\s\-_.]+/).filter(w => w !== "")
        if (words.length === 0) return "?"
        if (words.length > 1) return (words[0][0] + words[1][0]).toUpperCase()
        const caps = words[0].replace(/[^A-Z]/g, "")
        return caps.length >= 2 ? caps.slice(0, 2) : words[0].slice(0, 2).toUpperCase()
    }
    Muted {
        width: addonsPage.inner
        visible: !addonsPage.brief
        text: "Add-ons provide catalogs, media details and streams. To install an add-on, paste its manifest.json URL. The order of add-ons determines their request priority and the order of their catalogs on Home."
    }
    Grid {
        width: addonsPage.inner
        columns: addonsPage.narrow ? 1 : 2
        spacing: Theme.s(8)
        AppField {
            id: addonField
            width: addonsPage.narrow ? parent.width : parent.width - installButton.width - Theme.s(8)
            // A TV and a phone: a link mark and the mock-ups' words (09).
            iconName: Theme.big ? "link" : ""
            placeholderText: Theme.big ? "Paste an add-on link" : addonsPage.brief ? "Paste an add-on link (manifest.json)" : "https://…/manifest.json"
            onAccepted: installButton.clicked()
        }
        AppButton {
            id: installButton
            primary: true
            width: addonsPage.narrow ? parent.width : implicitWidth
            centered: addonsPage.narrow
            iconName: "plus"
            text: browser.installing ? "Installing…" : "Install"
            enabled: !browser.installing && addonField.text.trim() !== ""
            onClicked: { addonsPage.pendingLink = addonField.text.trim(); addonField.text = "" }
        }
    }
    Rectangle {
        objectName: "addonConsent"
        visible: addonsPage.pendingLink !== ""
        width: addonsPage.inner
        height: visible ? consentColumn.implicitHeight + Theme.s(24) : 0
        radius: Theme.s(8)
        color: Theme.raised
        border.color: Theme.accent
        Column {
            id: consentColumn
            x: Theme.s(12); y: Theme.s(12)
            width: parent.width - Theme.s(24)
            spacing: Theme.s(10)
            Text {
                textFormat: Text.PlainText
                width: parent.width
                text: Notices.addonConsent(addonsPage.siteOf(addonsPage.pendingLink))
                color: Theme.text
                font.pixelSize: Theme.s(13)
                wrapMode: Text.WordWrap
            }
            Row {
                spacing: Theme.s(8)
                AppButton {
                    primary: true
                    objectName: "addonConsentInstall"
                    text: "Install"
                    onClicked: { browser.installAddon(addonsPage.pendingLink); addonsPage.pendingLink = "" }
                }
                AppButton {
                    objectName: "addonConsentCancel"
                    text: "Cancel"
                    onClicked: addonsPage.pendingLink = ""
                }
            }
        }
    }
    Muted {
        width: addonsPage.inner
        visible: addonsPage.brief
        text: "Add-ons are made by other people. Only use add-ons for media you have the rights to."
    }
    Heading { text: addonsPage.brief ? "Installed · " + browser.addons.length : "Installed Add-Ons"; topPadding: Theme.s(6) }
    ListView {
        // A TV: room at the sides for the focused card's growth, so the
        // clip does not cut its round corners (Theme.rowLiftRoom).
        width: addonsPage.inner + Theme.rowLiftRoom * 2
        transform: Translate { x: -Theme.rowLiftRoom }
        height: parent.height - y
        clip: true
        model: browser.addons
        spacing: Theme.s(6)
        ScrollBar.vertical: ScrollBar {}
        delegate: Rectangle {
            id: addonCard
            required property var modelData
            required property int index
            transform: Translate { x: Theme.rowLiftRoom }   // the list sets x
            width: ListView.view.width - Theme.rowLiftRoom * 2
            property bool open: false
            height: Math.max(addonsPage.brief ? Theme.s(76) : 0, addonText.implicitHeight + Theme.s(28))
            TapHandler { enabled: addonsPage.narrow; onTapped: addonCard.open = !addonCard.open }
            radius: Theme.big ? Theme.s(15) : Theme.cardRadius
            // A TV (mock-up 09): the card with the focus turns white.
            function holds(item) { for (let i = item; i; i = i.parent) if (i === addonCard) return true; return false }
            readonly property bool lit: Theme.tenFoot && holds(addonCard.Window.activeFocusItem)
            readonly property color ink: lit ? Theme.canvas : Theme.text
            scale: lit ? 1.02 : 1
            z: lit ? 1 : 0
            color: lit ? Theme.text : Theme.card
            // The add-on's two letters (Gallery mock-ups 09).
            Rectangle {
                id: addonBadge
                visible: addonsPage.brief
                anchors { left: parent.left; leftMargin: Theme.s(17); top: parent.top; topMargin: Theme.s(12) }
                width: Theme.s(Theme.big ? 50 : 44); height: width
                radius: Theme.s(13)
                color: Theme.mix(Theme.accent, addonCard.lit ? Theme.text : Theme.canvas, 0.25)
                Text {
                    textFormat: Text.PlainText
                    anchors.centerIn: parent
                    text: addonsPage.initials(addonCard.modelData.name)
                    color: addonCard.ink
                    font.pixelSize: Theme.s(Theme.big ? 17 : 15)
                    font.weight: Font.Black
                }
            }
            // A switched-off add-on stays here, dimmed.
            opacity: modelData.enabled ? 1 : 0.6
            Column {
                id: addonText
                anchors { left: addonBadge.visible ? addonBadge.right : parent.left; right: addonButtons.left; verticalCenter: parent.verticalCenter; margins: Theme.s(14)
                          leftMargin: addonBadge.visible ? Theme.s(16) : Theme.s(14) }
                spacing: Theme.s(3)
                Text {
                    textFormat: Text.PlainText
                    width: parent.width
                    text: addonsPage.brief && !addonCard.open ? modelData.name : modelData.name + "  " + modelData.version
                    color: addonCard.ink
                    font.pixelSize: Theme.big ? Theme.s(17) : addonsPage.brief ? Theme.s(16) : Theme.bodySize
                    font.weight: addonsPage.brief ? Font.Bold : Font.DemiBold
                    elide: Text.ElideRight
                }
                Muted { width: parent.width; text: modelData.description; visible: text !== ""; maximumLineCount: 2; elide: Text.ElideRight; color: addonCard.lit ? Theme.mix(Theme.canvas, Theme.text, 0.65) : Theme.muted; font.pixelSize: Theme.big ? Theme.s(15) : Theme.smallSize + 1 }
                Muted { width: parent.width; visible: !addonsPage.brief || addonCard.open; text: "Protocol: " + modelData.protocol; color: addonCard.lit ? Theme.mix(Theme.canvas, Theme.text, 0.65) : Theme.muted }
                Muted { width: parent.width; visible: !addonsPage.brief || addonCard.open || !modelData.enabled; text: modelData.enabled ? "Offers: " + modelData.offers : "Switched off: gives no lists, details or streams"; color: addonCard.lit ? Theme.mix(Theme.canvas, Theme.text, 0.65) : Theme.muted }
                Muted { width: parent.width; visible: modelData.error !== ""; color: Theme.error; text: "Last request failed: " + modelData.error }
                Muted { width: parent.width; visible: modelData.cached === true; text: "Showing cached results (" + modelData.cachedIn + "): this source did not answer." }
                // Which of its lists show up in Home, Discover and search.
                Text {
                    id: listsToggle
                    objectName: "listsToggle-" + modelData.id
                    visible: modelData.enabled && modelData.catalogs.length > 1 && (!addonsPage.brief || addonCard.open)
                    property bool expanded: false
                    readonly property int shown: modelData.catalogs.filter(c => c.enabled).length
                    textFormat: Text.PlainText
                    text: (expanded ? "Hide the list of lists" : "Lists shown: " + shown + " of " + modelData.catalogs.length + "  ·  choose")
                    color: Theme.link
                    font.underline: true
                    font.weight: Font.DemiBold
                    font.pixelSize: Theme.smallSize + 1
                    // Reachable by Tab, opened with Space or Enter, and named for screen readers.
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Button
                    Accessible.name: text
                    Accessible.onPressAction: expanded = !expanded
                    Keys.onSpacePressed: expanded = !expanded
                    Keys.onReturnPressed: expanded = !expanded
                    Keys.onEnterPressed: expanded = !expanded
                    Rectangle {
                        anchors { fill: parent; margins: -Theme.s(3) }
                        visible: listsToggle.activeFocus
                        color: "transparent"
                        radius: Theme.s(3)
                        border.width: Theme.s(2)
                        border.color: Theme.accent
                    }
                    TapHandler { onTapped: listsToggle.expanded = !listsToggle.expanded }
                }
                Row {
                    visible: addonsPage.brief && addonCard.open
                    spacing: Theme.s(4)
                    IconButton { iconName: "up"; iconColor: addonCard.ink; takesFocus: true; enabled: index > 0; tip: "Move Up"; onClicked: browser.moveAddon(modelData.id, -1) }
                    IconButton { iconName: "down"; iconColor: addonCard.ink; takesFocus: true; enabled: index < browser.addons.length - 1; tip: "Move Down"; onClicked: browser.moveAddon(modelData.id, 1) }
                    AppButton { text: "Remove"; onClicked: browser.removeAddon(modelData.id) }
                }
                Column {
                    width: parent.width
                    visible: listsToggle.visible && listsToggle.expanded
                    spacing: Theme.s(2)
                    Repeater {
                        model: modelData.catalogs
                        Row {
                            required property var modelData
                            spacing: Theme.s(8)
                            AppSwitch {
                                objectName: "catalogSwitch-" + parent.modelData.id + "-" + parent.modelData.type
                                anchors.verticalCenter: parent.verticalCenter
                                checked: parent.modelData.enabled
                                Accessible.name: (checked ? "Hide " : "Show ") + parent.modelData.name
                                onToggled: browser.setCatalogEnabled(addonCard.modelData.id, parent.modelData.type, parent.modelData.id, checked)
                            }
                            Muted { anchors.verticalCenter: parent.verticalCenter; text: parent.modelData.name }
                        }
                    }
                }
            }
            Row {
                id: addonButtons
                anchors { right: parent.right; verticalCenter: parent.verticalCenter; margins: Theme.s(12) }
                spacing: Theme.s(4)
                AppSwitch {
                    objectName: "addonSwitch-" + modelData.id
                    anchors.verticalCenter: parent.verticalCenter
                    checked: modelData.enabled
                    Accessible.name: (modelData.enabled ? "Switch off " : "Switch on ") + modelData.name
                    ToolTip.visible: Theme.tips && hovered
                    ToolTip.delay: 500
                    ToolTip.text: modelData.enabled ? "On: switch off without removing" : "Off: switch on"
                    onToggled: browser.setAddonEnabled(modelData.id, checked)
                }
                IconButton { visible: !addonsPage.brief; iconName: "up"; takesFocus: true; enabled: index > 0; tip: "Move Up"; onClicked: browser.moveAddon(modelData.id, -1) }
                IconButton { visible: !addonsPage.brief; iconName: "down"; takesFocus: true; enabled: index < browser.addons.length - 1; tip: "Move Down"; onClicked: browser.moveAddon(modelData.id, 1) }
                AppButton { visible: !addonsPage.brief; text: "Remove"; onClicked: browser.removeAddon(modelData.id) }
                // A TV (mock-up 09): the gear shows the add-on's order,
                // Remove and its lists in the card.
                IconButton {
                    objectName: "addonOptions-" + modelData.id
                    visible: addonsPage.brief && !addonsPage.narrow
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "gear"
                    iconColor: addonCard.ink
                    tip: addonCard.open ? "Hide options" : "Options"
                    takesFocus: true
                    active: addonCard.open
                    onClicked: addonCard.open = !addonCard.open
                }
            }
        }
    }
}
