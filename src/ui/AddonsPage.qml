import QtQuick
import QtQuick.Window
import "Format.js" as Format
import "Notices.js" as Notices

// Add-ons: install by link, order, remove. Installing asks first: the
// add-on is contacted only after the person agrees to the notice.
Column {
    id: addonsPage
    objectName: "addonsPage"
    required property Item nav   // the Pages: go(), back(), openItem() and the picked types
    // A phone: not the field, which would bring up the keyboard.
    function takeFocus() {
        if (storeShown) store.item?.takeFocus()
        else if (!nav.phone) addonField.forceActiveFocus()
    }
    // The installed add-ons, or the store to find more.
    property bool storeShown: false
    // The install question for a link, over whichever of the two shows.
    function ask(link) { pendingLink = link; Qt.callLater(consentInstall.forceActiveFocus) }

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
    Row {
        width: addonsPage.inner
        spacing: Theme.s(6)
        Chip {
            objectName: "addonsInstalledTab"
            text: qsTr("Installed · %1").arg(browser.addons.length)
            selected: !addonsPage.storeShown
            onClicked: addonsPage.storeShown = false
        }
        Chip {
            objectName: "addonsStoreTab"
            text: qsTr("Add-on store")
            selected: addonsPage.storeShown
            onClicked: addonsPage.storeShown = true
        }
    }
    Muted {
        width: addonsPage.inner
        visible: !addonsPage.brief && !addonsPage.storeShown
        text: qsTr("Add-ons provide catalogs, media details and streams. To install an add-on, paste its manifest.json URL. The order of add-ons determines their request priority and the order of their catalogs on Home.")
    }
    Grid {
        visible: !addonsPage.storeShown
        width: addonsPage.inner
        columns: addonsPage.narrow ? 1 : 2
        spacing: Theme.s(8)
        AppField {
            id: addonField
            width: addonsPage.narrow ? parent.width : parent.width - installButton.width - Theme.s(8)
            // A TV and a phone: a link mark and the mock-ups' words (09).
            iconName: Theme.big ? "link" : ""
            placeholderText: Theme.big ? qsTr("Paste an add-on link") : addonsPage.brief ? qsTr("Paste an add-on link (manifest.json)") : "https://…/manifest.json"
            onAccepted: installButton.clicked()
        }
        AppButton {
            id: installButton
            primary: true
            width: addonsPage.narrow ? parent.width : implicitWidth
            centered: addonsPage.narrow
            iconName: "plus"
            text: browser.installing ? qsTr("Installing…") : qsTr("Install")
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
            PlainText {
                width: parent.width
                text: Notices.addonConsent(addonsPage.siteOf(addonsPage.pendingLink))
                color: Theme.text
                font.pixelSize: Theme.s(13)
                wrapMode: Text.WordWrap
            }
            Row {
                anchors.left: parent.left
                spacing: Theme.s(8)
                AppButton {
                    id: consentInstall
                    primary: true
                    objectName: "addonConsentInstall"
                    text: qsTr("Install")
                    onClicked: { browser.installAddon(addonsPage.pendingLink); addonsPage.pendingLink = "" }
                }
                AppButton {
                    objectName: "addonConsentCancel"
                    text: qsTr("Cancel")
                    onClicked: addonsPage.pendingLink = ""
                }
            }
        }
    }
    Muted {
        width: addonsPage.inner
        visible: addonsPage.brief && !addonsPage.storeShown
        text: qsTr("Add-ons are made by other people. Only use add-ons for media you have the rights to.")
    }
    Loader {
        id: store
        active: addonsPage.storeShown || item !== null
        visible: addonsPage.storeShown
        width: addonsPage.inner
        height: visible ? parent.height - y : 0
        sourceComponent: AddonStoreList { page: addonsPage; visible: addonsPage.storeShown }
    }
    ListView {
        visible: !addonsPage.storeShown
        // A TV: room at the sides for the focused card's growth, so the
        // clip does not cut its round corners (Theme.rowLiftRoom).
        width: addonsPage.inner + Theme.rowLiftRoom * 2
        transform: Translate { x: -Theme.rowLiftRoom }
        height: parent.height - y
        clip: true
        model: browser.addons
        spacing: Theme.s(6)
        ScrollBar.vertical: ScrollBar {}
        delegate: ListCard {
            id: addonCard
            required property var modelData
            required property int index
            transform: Translate { x: Theme.rowLiftRoom }   // the list sets x
            width: ListView.view.width - Theme.rowLiftRoom * 2
            property bool open: false
            height: Math.max(addonsPage.brief ? Theme.s(76) : 0, addonText.implicitHeight + Theme.s(28))
            TapHandler { enabled: addonsPage.narrow; onTapped: addonCard.open = !addonCard.open }
            function holds(item) { for (let i = item; i; i = i.parent) if (i === addonCard) return true; return false }
            lit: Theme.tenFoot && holds(addonCard.Window.activeFocusItem)
            // The add-on's two letters (Gallery mock-ups 09).
            Rectangle {
                id: addonBadge
                visible: addonsPage.brief
                anchors { left: parent.left; leftMargin: Theme.s(17); top: parent.top; topMargin: Theme.s(12) }
                width: Theme.s(Theme.big ? 50 : 44); height: width
                radius: Theme.s(13)
                color: Theme.mix(Theme.accent, addonCard.lit ? Theme.text : Theme.canvas, 0.25)
                PlainText {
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
                PlainText {
                    width: parent.width
                    text: addonsPage.brief && !addonCard.open ? modelData.name : modelData.name + "  " + modelData.version
                    color: addonCard.ink
                    font.pixelSize: Theme.big ? Theme.s(17) : addonsPage.brief ? Theme.s(16) : Theme.bodySize
                    font.weight: addonsPage.brief ? Font.Bold : Font.DemiBold
                    elide: Text.ElideRight
                }
                Muted { width: parent.width; text: modelData.description; visible: text !== ""; maximumLineCount: 2; elide: Text.ElideRight; color: addonCard.dim; font.pixelSize: Theme.big ? Theme.s(15) : Theme.smallSize + 1 }
                Muted { width: parent.width; visible: !addonsPage.brief || addonCard.open; text: qsTr("Protocol: %1").arg(modelData.protocol); color: addonCard.dim }
                Muted { width: parent.width; visible: !addonsPage.brief || addonCard.open || !modelData.enabled; text: modelData.enabled ? qsTr("Offers: %1").arg(modelData.offers) : qsTr("Switched off: gives no lists, details or streams"); color: addonCard.dim }
                Muted { width: parent.width; visible: modelData.error !== ""; color: Theme.error; text: qsTr("Last request failed: %1").arg(Format.reason(modelData.error)) }
                Muted { width: parent.width; visible: modelData.cached === true; text: qsTr("Showing cached results (%1): this source did not answer.").arg(modelData.cachedIn) }
                // Which of its lists show up in Home, Discover and search.
                PlainText {
                    id: listsToggle
                    anchors.left: parent.left
                    objectName: "listsToggle-" + modelData.id
                    visible: modelData.enabled && modelData.catalogs.length > 1 && (!addonsPage.brief || addonCard.open)
                    property bool expanded: false
                    readonly property int shown: modelData.catalogs.filter(c => c.enabled).length
                    text: (expanded ? qsTr("Hide the list of lists") : qsTr("Lists shown: %1 of %2  ·  choose").arg(shown).arg(modelData.catalogs.length))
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
                    anchors.left: parent.left
                    visible: addonsPage.brief && addonCard.open
                    spacing: Theme.s(4)
                    IconButton { iconName: "up"; iconColor: addonCard.ink; takesFocus: true; enabled: index > 0; tip: qsTr("Move Up"); onClicked: browser.moveAddon(modelData.id, -1) }
                    IconButton { iconName: "down"; iconColor: addonCard.ink; takesFocus: true; enabled: index < browser.addons.length - 1; tip: qsTr("Move Down"); onClicked: browser.moveAddon(modelData.id, 1) }
                    AppButton { visible: modelData.configureUrl !== ""; text: qsTr("Configure"); onClicked: addonsPage.nav.openAddonSetup(modelData.name, modelData.configureUrl) }
                    AppButton { text: qsTr("Remove"); onClicked: browser.removeAddon(modelData.id) }
                }
                Column {
                    width: parent.width
                    visible: listsToggle.visible && listsToggle.expanded
                    spacing: Theme.s(2)
                    Repeater {
                        model: modelData.catalogs
                        Row {
                            anchors.left: parent.left
                            required property var modelData
                            spacing: Theme.s(8)
                            AppSwitch {
                                objectName: "catalogSwitch-" + parent.modelData.id + "-" + parent.modelData.type
                                anchors.verticalCenter: parent.verticalCenter
                                checked: parent.modelData.enabled
                                Accessible.name: (checked ? qsTr("Hide %1") : qsTr("Show %1")).arg(parent.modelData.name)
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
                    Accessible.name: (modelData.enabled ? qsTr("Switch off %1") : qsTr("Switch on %1")).arg(modelData.name)
                    Tip { shown: parent.hovered; text: modelData.enabled ? qsTr("On: switch off without removing") : qsTr("Off: switch on") }
                    onToggled: browser.setAddonEnabled(modelData.id, checked)
                }
                IconButton { visible: !addonsPage.brief; iconName: "up"; takesFocus: true; enabled: index > 0; tip: qsTr("Move Up"); onClicked: browser.moveAddon(modelData.id, -1) }
                IconButton { visible: !addonsPage.brief; iconName: "down"; takesFocus: true; enabled: index < browser.addons.length - 1; tip: qsTr("Move Down"); onClicked: browser.moveAddon(modelData.id, 1) }
                AppButton {
                    objectName: "addonConfigure-" + modelData.id
                    visible: !addonsPage.brief && modelData.configureUrl !== ""
                    text: qsTr("Configure")
                    onClicked: addonsPage.nav.openAddonSetup(modelData.name, modelData.configureUrl)
                }
                AppButton { visible: !addonsPage.brief; text: qsTr("Remove"); onClicked: browser.removeAddon(modelData.id) }
                // A TV (mock-up 09): the gear shows the add-on's order,
                // Remove and its lists in the card.
                IconButton {
                    objectName: "addonOptions-" + modelData.id
                    visible: addonsPage.brief && !addonsPage.narrow
                    anchors.verticalCenter: parent.verticalCenter
                    iconName: "gear"
                    iconColor: addonCard.ink
                    tip: addonCard.open ? qsTr("Hide options") : qsTr("Options")
                    takesFocus: true
                    active: addonCard.open
                    onClicked: addonCard.open = !addonCard.open
                }
            }
        }
    }
}
