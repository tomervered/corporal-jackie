import QtQuick

// The ways to play the chosen movie or episode: how to sort them, which
// add-ons to show them from, and the list. The sort and the hidden add-ons
// are kept on the Pages, so they stay the same from one video to the next.
//
// Two ways to scroll: the rows on their own under the bar (a TV, a PC, an
// episode's page), or, with pageScroll, one long page that starts with the
// details in headSlot; the bar with the sort then sticks to the top.
Item {
    id: streamPane
    required property Item nav   // the Pages: streamSort, hiddenProviders
    property bool asked: true        // false: only what is in headSlot shows
    property bool pageScroll: false
    property real topRoom: 0         // pageScroll: the height kept for headSlot
    property real footRoom: 0        // room under the last row (the phone's tab bar)
    readonly property Item headSlot: streamList.headerItem
    // How far down the page or the list is.
    readonly property real scroll: streamList.contentY - streamList.originY
    function scrollTo(y) {
        streamList.contentY = streamList.originY
            + Math.max(0, Math.min(y, streamList.contentHeight + streamList.bottomMargin - streamList.height))
        if (headSlot) headSlot.atTop = scroll < 1
    }
    // The keyboard goes to the rows; the page stays where it is.
    function takeFocus() { streamList.steady = true; streamList.forceActiveFocus(); streamList.steady = false }

    // The add-ons answer one after the other, and each answer gives a new
    // list: the page stays where the person scrolled to. Another order or
    // filter starts at the first row.
    property string order: ""
    function refresh() {
        const now = nav.streamSort + "|" + nav.hiddenProviders.join("|")
        const at = now !== order ? Math.min(scroll, topRoom) : scroll
        const row = now !== order ? 0 : streamList.currentIndex
        order = now
        streamList.steady = true
        streamList.model = shown
        streamList.currentIndex = Math.min(Math.max(0, row), shown.length - 1)
        streamList.forceLayout()
        scrollTo(at)
        streamList.steady = false
    }
    onShownChanged: refresh()
    Component.onCompleted: refresh()

    readonly property real gap: Theme.s(8)
    readonly property var sorts: [
        { key: "best", label: qsTr("Best") },
        { key: "seeders", label: qsTr("Most seeders") },
        { key: "largest", label: qsTr("Largest") },
        { key: "smallest", label: qsTr("Smallest") }
    ]
    // The add-ons that found something, in the order they rank, with how many.
    readonly property var providers: {
        const counts = {}
        const order = []
        for (const s of browser.streams) {
            if (counts[s.provider] === undefined) { counts[s.provider] = 0; order.push(s.provider) }
            counts[s.provider]++
        }
        return order.map(name => ({ name: name, count: counts[name] }))
    }
    // The streams to list: the hidden add-ons left out, in the chosen order.
    // browser.streams comes best first; ties keep that order.
    readonly property var shown: {
        const hidden = nav.hiddenProviders
        const list = browser.streams.filter(s => hidden.indexOf(s.provider) < 0)
        const known = v => v > 0
        let compare = null
        switch (nav.streamSort) {
        case "seeders": compare = (a, b) => b.seeders - a.seeders; break
        case "largest": compare = (a, b) => b.sizeBytes - a.sizeBytes; break
        case "smallest": compare = (a, b) => known(a.sizeBytes) !== known(b.sizeBytes) ? (known(a.sizeBytes) ? -1 : 1)
                                           : a.sizeBytes - b.sizeBytes; break
        }
        if (compare) list.sort((a, b) => compare(a, b) || a.index - b.index)
        return list
    }
    readonly property int hiddenCount: browser.streams.length - shown.length

    // Starts a download and says so; Downloads in the side bar shows it.
    function download(index) {
        const error = downloads.downloadStream(index)
        nav.message(error !== "" ? error : qsTr("Downloading. Open Downloads in the side bar to see it."), error !== "")
    }

    // "WikiMaze" -> "WM", "Public Domain Movies" -> "PD", "Torrentio" -> "TO".
    function initials(name) {
        const words = (name || "").split(/[\s\-_.]+/).filter(w => w !== "")
        if (words.length === 0) return ""
        if (words.length > 1) return (words[0][0] + words[1][0]).toUpperCase()
        const caps = words[0].replace(/[^A-Z]/g, "")
        return caps.length >= 2 ? caps.slice(0, 2) : words[0].slice(0, 2).toUpperCase()
    }
    function toggleProvider(name) {
        const hidden = nav.hiddenProviders
        nav.hiddenProviders = hidden.indexOf(name) < 0 ? hidden.concat([name]) : hidden.filter(p => p !== name)
    }

    // "Streams · 4 found" and the sort, on one line (Gallery mock-ups 05).
    // On a long page it stays at the top while the rows go by under it.
    Item {
        id: bar
        z: 2
        visible: streamPane.asked
        y: streamPane.pageScroll ? Math.max(0, streamPane.topRoom - streamPane.scroll) : 0
        readonly property bool stuck: streamPane.pageScroll && streamPane.scroll > streamPane.topRoom
        Rectangle {
            objectName: "streamBarBack"
            visible: bar.stuck
            x: -nav.bleedSide
            width: parent.width + nav.bleedSide * 2
            height: parent.height + Theme.s(10)
            color: Theme.background
            Rectangle { anchors { left: parent.left; right: parent.right; bottom: parent.bottom } height: 1; color: Theme.divider }
        }
        width: parent.width
        height: Math.max(countHeading.implicitHeight, sortBox.visible ? sortBox.height : 0)
        Heading {
            id: countHeading
            anchors { left: parent.left; right: sortBox.visible ? sortBox.left : parent.right; rightMargin: Theme.s(12); verticalCenter: parent.verticalCenter }
            elide: Text.ElideRight
            text: browser.streamsLoading ? qsTr("Asking your add-ons… (%1 found so far)").arg(browser.streams.length)
                : browser.streams.length === 0 ? qsTr("No streams")
                : qsTr("Streams · %1 found").arg(browser.streams.length)
        }
        AppCombo {
            id: sortBox
            objectName: "streamSort"
            visible: browser.streams.length > 1
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            width: Theme.s(210)
            label: qsTr("Sort")
            model: streamPane.sorts.map(s => s.label)
            currentIndex: Math.max(0, streamPane.sorts.findIndex(s => s.key === nav.streamSort))
            onActivated: index => nav.streamSort = streamPane.sorts[index].key
        }
    }
    Column {
        id: notes
        parent: streamPane.pageScroll && streamPane.headSlot ? streamPane.headSlot : streamPane
        visible: streamPane.asked
        x: parent === streamPane ? 0 : Theme.rowLiftRoom
        y: (streamPane.pageScroll ? streamPane.topRoom : 0) + bar.height + streamPane.gap
        width: streamPane.width
        spacing: streamPane.gap
        Muted {
            objectName: "streamRights"
            width: parent.width
            text: qsTr("Play only what you have the right to watch.")
            font.pixelSize: Theme.smallSize
        }
        Muted {
            width: parent.width
            visible: text !== ""
            text: (!browser.streamsLoading && browser.streams.length === 0 ? qsTr("None of your add-ons listed a way to play this.") : "")
                + (streamPane.hiddenCount > 0 ? qsTr("%1 hidden by the add-on filter.").arg(streamPane.hiddenCount) : "")
        }
        Muted {
            width: parent.width
            visible: browser.streamProblems.length > 0
            color: Theme.error
            text: qsTr("Didn't answer: %1").arg(browser.streamProblems.join("; "))
        }
        Flow {
            width: parent.width
            spacing: Theme.s(6)
            // Shown when there is a choice, or when a filter hides something.
            visible: streamPane.providers.length > 1 || streamPane.hiddenCount > 0
            Muted { text: qsTr("Add-ons"); height: Theme.s(40); verticalAlignment: Text.AlignVCenter }
            Repeater {
                model: streamPane.providers
                Chip {
                    required property var modelData
                    text: modelData.name + " (" + modelData.count + ")"
                    selected: nav.hiddenProviders.indexOf(modelData.name) < 0
                    onClicked: streamPane.toggleProvider(modelData.name)
                }
            }
            Chip {
                visible: nav.hiddenProviders.length > 0
                text: qsTr("Show all")
                onClicked: nav.hiddenProviders = []
            }
        }
    }
    ListView {
        id: streamList
        objectName: "streamRows"
        x: -Theme.rowLiftRoom
        y: streamPane.pageScroll ? 0 : notes.y + notes.height + streamPane.gap
        width: parent.width + Theme.rowLiftRoom * 2
        height: Math.max(0, parent.height - y)
        // A long page runs on behind the header and the tab bar.
        clip: !streamPane.pageScroll
        bottomMargin: streamPane.footRoom
        boundsBehavior: streamPane.pageScroll ? Flickable.StopAtBounds : Flickable.DragAndOvershootBounds
        header: Item {
            width: ListView.view ? ListView.view.width : 0
            height: !streamPane.pageScroll ? 0
                  : streamPane.topRoom + (streamPane.asked ? bar.height + streamPane.gap + notes.height : 0)
            // The details arrived or a button wrapped: a page at its top
            // stays there.
            property bool atTop: true
            onHeightChanged: if (atTop) Qt.callLater(streamPane.scrollTo, 0)
            Connections {
                target: streamList
                function onMovementStarted() { streamList.headerItem.atTop = false }
                function onMovementEnded() { streamList.headerItem.atTop = streamPane.scroll < 1 }
            }
        }
        // On a long page the row picked with the keys is brought between the
        // bar and the foot here; the list itself knows nothing of the bar.
        property bool steady: false
        highlightFollowsCurrentItem: !streamPane.pageScroll
        function showRow() {
            if (!streamPane.pageScroll || steady || Theme.quietFocus || !activeFocus || !currentItem) return
            const top = currentItem.y - originY
            const room = bar.height + Theme.s(18)
            // The first row: as much of the details as fits shows over it, so
            // Up goes on to the sort and to Play, not past them.
            if (currentIndex === 0) streamPane.scrollTo(top + currentItem.height - height + streamPane.footRoom)
            else if (top - streamPane.scroll < room) streamPane.scrollTo(top - room)
            else if (top + currentItem.height - streamPane.scroll > height - streamPane.footRoom)
                streamPane.scrollTo(top + currentItem.height - height + streamPane.footRoom)
        }
        onCurrentItemChanged: showRow()
        onActiveFocusChanged: showRow()
        activeFocusOnTab: true
        keyNavigationEnabled: true
        ScrollBar.vertical: ScrollBar { visible: !streamPane.pageScroll }
        // Quality groups only make sense in the best-first order.
        section.property: nav.streamSort === "best" ? "group" : ""
        section.delegate: SectionLabel { width: ListView.view ? ListView.view.width : 0; leftPadding: Theme.rowLiftRoom; rightPadding: leftPadding }
        delegate: RowItem {
            id: streamRow
            required property var modelData
            readonly property bool canSave: downloads.canDownloadStream(modelData.index)
            primary: modelData.provider + " · " + modelData.name
            secondary: (modelData.description ? modelData.description.replace(/\n/g, "  ") + "\n" : "") + modelData.facts
            // The add-on's two letters at the left, and "Play" at the right
            // (Gallery mock-ups 05).
            badge: streamPane.initials(modelData.provider)
            badgeStrength: streamPane.providers.length > 0 && modelData.provider === streamPane.providers[0].name ? 0.3 : 0.14
            readonly property bool playWord: streamList.width >= Theme.s(560)
            endRoom: (canSave ? Theme.s(64) : Theme.s(12)) + (playWord ? Theme.s(74) : 0) - room
            Row {
                visible: streamRow.playWord
                anchors { right: parent.right; rightMargin: (streamRow.canSave ? Theme.s(64) : Theme.s(12)) + Theme.s(8); verticalCenter: parent.verticalCenter }
                spacing: Theme.s(8)
                Icon { anchors.verticalCenter: parent.verticalCenter; name: "play"; size: Theme.s(Theme.tenFoot ? 20 : 18); color: streamRow.ink }
                PlainText {
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("Play")
                    color: streamRow.inkMuted
                    font.pixelSize: Theme.s(Theme.tenFoot ? 15 : 14)
                }
            }
            onClicked: browser.play(modelData.index)
            // Save it to the download folder instead of playing it.
            IconButton {
                objectName: "downloadButton"
                visible: streamRow.canSave
                anchors { right: parent.right; rightMargin: Theme.s(12); verticalCenter: parent.verticalCenter }
                iconName: "download"
                iconSize: Theme.s(26)
                iconColor: streamRow.ink
                implicitWidth: Theme.s(44)
                implicitHeight: Theme.s(44)
                tip: qsTr("Download")
                takesFocus: true
                onClicked: streamPane.download(streamRow.modelData.index)
            }
        }
        Keys.onReturnPressed: playCurrent()
        Keys.onEnterPressed: playCurrent()
        function playCurrent() {
            const s = streamPane.shown[currentIndex]
            if (s) browser.play(s.index)
        }
    }
}
