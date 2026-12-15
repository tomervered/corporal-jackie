import QtQuick
import QtQuick.Controls.Basic

// The ways to play the chosen movie or episode: how to sort them, which
// add-ons to show them from, and the list. The sort and the hidden add-ons
// are kept on the Pages, so they stay the same from one video to the next.
Column {
    id: streamPane
    required property Item nav   // the Pages: streamSort, hiddenProviders
    function takeFocus() { streamList.forceActiveFocus() }

    spacing: Theme.s(8)

    readonly property var sorts: [
        { key: "best", label: "Best" },
        { key: "seeders", label: "Most seeders" },
        { key: "largest", label: "Largest" },
        { key: "smallest", label: "Smallest" }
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
        nav.message(error !== "" ? error : "Downloading. Open Downloads in the side bar to see it.", error !== "")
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
    Item {
        width: parent.width
        height: Math.max(countHeading.implicitHeight, sortBox.visible ? sortBox.height : 0)
        Heading {
            id: countHeading
            anchors { left: parent.left; right: sortBox.visible ? sortBox.left : parent.right; rightMargin: Theme.s(12); verticalCenter: parent.verticalCenter }
            elide: Text.ElideRight
            text: browser.streamsLoading ? "Asking your add-ons… " + browser.streams.length + " found so far"
                : browser.streams.length === 0 ? "No streams"
                : "Streams · " + browser.streams.length + " found"
        }
        AppCombo {
            id: sortBox
            objectName: "streamSort"
            visible: browser.streams.length > 1
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            width: Theme.s(210)
            label: "Sort"
            model: streamPane.sorts.map(s => s.label)
            currentIndex: Math.max(0, streamPane.sorts.findIndex(s => s.key === nav.streamSort))
            onActivated: index => nav.streamSort = streamPane.sorts[index].key
        }
    }
    Muted {
        width: parent.width
        visible: text !== ""
        text: (!browser.streamsLoading && browser.streams.length === 0 ? "None of your add-ons listed a way to play this." : "")
            + (streamPane.hiddenCount > 0 ? streamPane.hiddenCount + " hidden by the add-on filter." : "")
    }
    Muted {
        width: parent.width
        visible: browser.streamProblems.length > 0
        color: Theme.error
        text: "Didn't answer: " + browser.streamProblems.join("; ")
    }
    Flow {
        width: parent.width
        spacing: Theme.s(6)
        // Shown when there is a choice, or when a filter hides something.
        visible: streamPane.providers.length > 1 || streamPane.hiddenCount > 0
        Muted { text: "Add-ons"; height: Theme.s(40); verticalAlignment: Text.AlignVCenter; rightPadding: Theme.s(4) }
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
            text: "Show all"
            onClicked: nav.hiddenProviders = []
        }
    }
    ListView {
        id: streamList
        x: -Theme.rowLiftRoom
        width: parent.width + Theme.rowLiftRoom * 2
        height: Math.max(0, parent.height - y)
        clip: true
        activeFocusOnTab: true
        keyNavigationEnabled: true
        model: streamPane.shown
        ScrollBar.vertical: ScrollBar {}
        // Quality groups only make sense in the best-first order.
        section.property: nav.streamSort === "best" ? "group" : ""
        section.delegate: SectionLabel { leftPadding: Theme.rowLiftRoom }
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
            rightPadding: (canSave ? Theme.s(64) : Theme.s(12)) + (playWord ? Theme.s(74) : 0)
            Row {
                visible: streamRow.playWord
                anchors { right: parent.right; rightMargin: (streamRow.canSave ? Theme.s(64) : Theme.s(12)) + Theme.s(8); verticalCenter: parent.verticalCenter }
                spacing: Theme.s(8)
                Icon { anchors.verticalCenter: parent.verticalCenter; name: "play"; size: Theme.s(Theme.tenFoot ? 20 : 18); color: streamRow.ink }
                Text {
                    textFormat: Text.PlainText
                    anchors.verticalCenter: parent.verticalCenter
                    text: "Play"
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
                tip: "Download"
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
