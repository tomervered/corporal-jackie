import QtQuick
import CorporalJackie.Player   // KeyedList
import "Format.js" as Format

// The add-on store: community add-ons from a public directory, to search
// and install. The directory is asked for when the page opens; the search
// runs on this computer. Install goes through the page's usual question.
Item {
    id: storeList
    objectName: "addonStore"
    required property Item page   // the AddonsPage: initials(), brief, nav, pendingLink
    readonly property var store: browser.store
    readonly property bool brief: page.brief
    function takeFocus() { if (list.count > 0) list.forceActiveFocus(); else storeSearch.forceActiveFocus() }
    onVisibleChanged: if (visible) store.open()
    Component.onCompleted: if (visible) store.open()

    // What an add-on gives, in words.
    function offerWord(name) {
        return name === "catalog" ? qsTr("Lists") : name === "meta" ? qsTr("Details") : name === "stream" ? qsTr("Streams")
             : name === "subtitles" ? qsTr("Subtitles") : ""
    }
    readonly property var kinds: ["", "catalog", "meta", "stream", "subtitles"]

    Column {
        id: storeTop
        width: parent.width
        spacing: Theme.s(10)
        Muted {
            width: parent.width
            text: qsTr("Made by other people and listed by %1. Nobody has checked them for you: install only add-ons you trust, for media you have the rights to.").arg(storeList.store.host)
        }
        AppField {
            id: storeSearch
            objectName: "storeSearch"
            width: parent.width
            search: true
            placeholderText: qsTr("Search the store")
            text: storeList.store.search
            onTextChanged: storeList.store.search = text
            Keys.onDownPressed: storeList.takeFocus()
        }
        Flow {
            width: parent.width
            spacing: Theme.s(6)
            Repeater {
                model: storeList.kinds
                Chip {
                    required property string modelData
                    objectName: "storeKind-" + modelData
                    text: modelData === "" ? qsTr("All") : storeList.offerWord(modelData)
                    selected: storeList.store.kind === modelData
                    onClicked: storeList.store.kind = modelData
                }
            }
        }
        Row {
            visible: storeList.store.error !== ""
            width: parent.width
            spacing: Theme.s(10)
            Muted {
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, parent.width - retryButton.width - parent.spacing)
                color: Theme.error
                text: qsTr("The store could not be reached: %1").arg(Format.reason(storeList.store.error))
            }
            AppButton { id: retryButton; objectName: "storeRetry"; text: qsTr("Try again"); onClicked: storeList.store.reload() }
        }
        Muted {
            anchors.left: parent.left
            visible: storeList.store.error === "" && list.count === 0
            text: storeList.store.loading ? qsTr("Loading…") : qsTr("No add-on matches.")
        }
    }
    ListView {
        id: list
        objectName: "storeEntries"
        anchors { left: parent.left; right: parent.right; top: storeTop.bottom; bottom: parent.bottom; topMargin: Theme.s(12)
                  leftMargin: -Theme.rowLiftRoom; rightMargin: -Theme.rowLiftRoom }
        clip: true
        spacing: Theme.s(6)
        activeFocusOnTab: true
        keyNavigationEnabled: true
        boundsBehavior: Flickable.StopAtBounds
        bottomMargin: Theme.s(16)
        ScrollBar.vertical: ScrollBar {}
        model: KeyedList { values: storeList.store.entries }
        Keys.onReturnPressed: currentItem?.act()
        Keys.onEnterPressed: currentItem?.act()
        delegate: Item {
            id: row
            required property var entry
            required property int index
            readonly property bool current: ListView.isCurrentItem && list.activeFocus
            width: ListView.view.width
            height: card.height
            function act() {
                list.currentIndex = index
                if (entry.installed) return
                if (entry.setupFirst) storeList.page.nav.openAddonSetup(entry.name, entry.configureUrl)
                else storeList.page.ask(entry.link)
            }
            ListCard {
                id: card
                x: Theme.rowLiftRoom
                width: parent.width - Theme.rowLiftRoom * 2
                height: Math.max(Theme.s(76), words.implicitHeight + Theme.s(26))
                lit: Theme.tenFoot && row.current
                ringed: row.current
                Rectangle {
                    id: badge
                    anchors { left: parent.left; leftMargin: Theme.s(14); top: parent.top; topMargin: Theme.s(13) }
                    width: Theme.s(Theme.big ? 50 : 44); height: width
                    radius: Theme.s(13)
                    color: Theme.mix(Theme.accent, card.lit ? Theme.text : Theme.canvas, 0.25)
                    PlainText {
                        anchors.centerIn: parent
                        visible: logo.status !== Image.Ready
                        text: storeList.page.initials(row.entry.name)
                        color: card.ink
                        font.pixelSize: Theme.s(15)
                        font.weight: Font.Black
                    }
                    Image {
                        id: logo
                        anchors { fill: parent; margins: Theme.s(4) }
                        source: row.entry.logo
                        asynchronous: true
                        fillMode: Image.PreserveAspectFit
                        sourceSize: Qt.size(96, 96)
                    }
                }
                Column {
                    id: words
                    anchors { left: badge.right; leftMargin: Theme.s(14); right: installButton.left; rightMargin: Theme.s(12); verticalCenter: parent.verticalCenter }
                    spacing: Theme.s(3)
                    PlainText {
                        width: parent.width
                        text: row.entry.name
                        color: card.ink
                        font.pixelSize: Theme.big ? Theme.s(17) : Theme.bodySize
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }
                    Muted {
                        width: parent.width
                        visible: text !== ""
                        text: row.entry.description
                        maximumLineCount: 2
                        elide: Text.ElideRight
                        color: card.dim
                    }
                    Muted {
                        width: parent.width
                        text: row.entry.offers.map(storeList.offerWord).filter(w => w !== "")
                                .concat(row.entry.torrents ? [qsTr("Uses torrents")] : [], row.entry.setupFirst ? [qsTr("Needs setting up")] : []).join(" · ")
                        visible: text !== ""
                        color: card.dim
                        font.pixelSize: Theme.smallSize
                    }
                }
                AppButton {
                    id: installButton
                    objectName: "storeInstall-" + row.entry.key
                    anchors { right: parent.right; rightMargin: Theme.s(12); verticalCenter: parent.verticalCenter }
                    focusPolicy: Qt.NoFocus   // Enter on the row does it
                    enabled: !row.entry.installed && !browser.installing
                    iconName: row.entry.installed ? "check" : ""
                    text: row.entry.installed ? qsTr("Installed") : row.entry.setupFirst ? qsTr("Set up") : qsTr("Install")
                    onClicked: row.act()
                }
            }
        }
    }
}
