import QtQuick
import QtQuick.Controls.Basic
import "Format.js" as Format

// The episodes of the series that is playing (mock-up 16): one season at a
// time, each episode with its still, "1. Fog Bank" and its length, the one
// playing filled. A computer shows it as a card over the bar's Episodes
// button, with the season on the right of the title; a phone and a TV as a
// sheet from the left, the season in the title ("Tidewater · Season 2 ⌄").
// Picking an episode lists its ways to play here; picking one plays it.
// Binds to `browser` (playingEpisodes, streams) and the ControlBar.
PlayerPanel {
    id: panel
    required property Item bar
    signal streamPicked()

    // "episodes", "seasons" (the season picker) or "streams".
    property string view: "episodes"
    property int pickedEpisode: -1
    property int season: 0
    readonly property var all: bar.episodeList
    // The seasons in their order, as [number, name].
    readonly property var seasons: {
        const out = []
        for (let i = 0; i < all.length; ++i)
            if (!out.some(s => s[0] === all[i].seasonNumber)) out.push([all[i].seasonNumber, all[i].season])
        return out
    }
    readonly property string seasonName: (seasons.find(s => s[0] === season) || [0, ""])[1]
    // The season's episodes, each with its place in the whole list.
    readonly property var shown: {
        const out = []
        for (let i = 0; i < all.length; ++i)
            if (all[i].seasonNumber === season) out.push({ entry: all[i], index: i })
        return out
    }

    // Opened: the playing episode's season, the list.
    function reset() {
        view = "episodes"
        pickedEpisode = -1
        const playing = bar.episodeIndex >= 0 ? all[bar.episodeIndex] : null
        season = playing ? playing.seasonNumber : seasons.length > 0 ? seasons[0][0] : 0
    }
    function pick(index) {
        if (index < 0 || index >= all.length) return
        pickedEpisode = index
        season = all[index].seasonNumber
        browser.openPlayingEpisode(index)
        view = "streams"
    }
    function play(index) {
        if (index < 0) return
        browser.play(index)
        panel.streamPicked()
    }

    title: view === "streams" ? browser.streamsTitle
         : view === "seasons" ? browser.playingShowName
         : sheet && seasonName !== "" ? browser.playingShowName + " · " + seasonName : browser.playingShowName
    canGoBack: view !== "episodes"
    onBackRequested: view = "episodes"

    // The season: beside the title (a sheet) or at the right (a card). Only
    // when there is more than one to choose from.
    headerRight: AbstractButton {
        id: seasonButton
        objectName: "seasonButton"
        readonly property bool tvLook: Theme.tenFoot
        readonly property bool tvLit: Theme.playerFocus === seasonButton
        visible: panel.view === "episodes" && panel.seasons.length > 1 && !panel.sheet
        focusPolicy: Qt.NoFocus
        hoverEnabled: Theme.tips
        height: Theme.s(30)
        leftPadding: Theme.s(6)
        rightPadding: Theme.s(6)
        onClicked: panel.view = "seasons"
        Accessible.name: "Season: " + panel.seasonName
        contentItem: Row {
            spacing: Theme.s(4)
            Text {
                anchors.verticalCenter: parent.verticalCenter
                textFormat: Text.PlainText
                text: panel.seasonName
                color: seasonButton.tvLit ? Theme.pCanvas : seasonButton.hovered ? Theme.pText : Theme.mix(Theme.pText, Theme.pPanel, 0.65)
                font.pixelSize: Theme.s(15)
            }
            Icon {
                anchors.verticalCenter: parent.verticalCenter
                name: "chevronDown"
                size: Theme.s(12)
                color: seasonButton.tvLit ? Theme.pCanvas : Theme.mix(Theme.pText, Theme.pPanel, 0.65)
            }
        }
        background: Rectangle { radius: Theme.s(6); color: seasonButton.tvLit ? Theme.pText : seasonButton.hovered ? Theme.pHover : "transparent" }
    }
    // A sheet: the arrow after "Tidewater · Season 2" opens the seasons.
    IconButton {
        objectName: "seasonArrow"
        parent: panel
        visible: panel.sheet && panel.view === "episodes" && panel.seasons.length > 1
        onPlayer: true
        x: Math.min(panel.width - width - Theme.s(8), Theme.s(17) + titleWidth.advanceWidth + Theme.s(2))
        y: Theme.s(13)
        width: Theme.s(32); height: Theme.s(32)
        iconName: "chevronDown"
        iconSize: Theme.s(16)
        tip: "Seasons"
        onClicked: panel.view = "seasons"
        TextMetrics { id: titleWidth; font.pixelSize: Theme.s(19); font.weight: Font.DemiBold; text: panel.title }
    }

    // --- The episodes -------------------------------------------------------

    component EpisodeRow: AbstractButton {
        id: row
        required property var entry
        required property int index
        readonly property bool playing: index === browser.playingEpisodeIndex
        // A TV: the ring is the row itself, white (mock-up 16).
        readonly property bool tvButton: Theme.tenFoot
        readonly property bool ringed: tvButton && panel.bar.padItem === row
        focusPolicy: Qt.NoFocus
        hoverEnabled: Theme.tips
        width: parent ? parent.width : Theme.s(300)
        height: panel.sheet ? Theme.s(74) : Theme.s(62)
        leftPadding: panel.sheet ? Theme.s(14) : Theme.s(8)
        rightPadding: Theme.s(10)
        Accessible.name: entry.label + (playing ? ", playing" : "")
        onClicked: panel.pick(index)
        scale: ringed ? 1.02 : 1
        Behavior on scale { NumberAnimation { duration: 110 } }
        readonly property color words: ringed ? Theme.pCanvas : Theme.pText
        // "52 min"; the one playing: what is left of it.
        readonly property string length: {
            const r = String(entry.runtime || "")
            return /^\d+$/.test(r) ? r + " min" : r
        }
        readonly property string minutesLeft: Math.max(1, Math.round((session.duration - session.position) / 60)) + " min left"
        contentItem: Item {
            Rectangle {
                id: still
                anchors { left: parent.left; verticalCenter: parent.verticalCenter }
                width: panel.sheet ? Theme.s(96) : Theme.s(86)
                height: Math.round(width * 9 / 16)
                radius: Theme.s(6)
                color: Theme.mix(Theme.pText, Theme.pPanel, 0.12)
                Text {
                    anchors.centerIn: parent
                    visible: !row.entry.thumbnail
                    textFormat: Text.PlainText
                    text: row.entry.episode > 0 ? row.entry.episode : ""
                    color: Theme.pMuted
                    font.pixelSize: Theme.s(18)
                    font.weight: Font.DemiBold
                }
                RoundedArtwork {
                    anchors.fill: parent
                    visible: !!row.entry.thumbnail
                    radius: Theme.s(6)
                    source: row.entry.thumbnail || ""
                }
            }
            Column {
                anchors { left: still.right; leftMargin: Theme.s(12); right: parent.right; verticalCenter: parent.verticalCenter }
                spacing: Theme.s(1)
                Text {
                    width: parent.width
                    textFormat: Text.PlainText
                    text: row.entry.label
                    color: row.words
                    font.pixelSize: panel.sheet ? Theme.s(17) : Theme.s(14)
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Text {
                    width: parent.width
                    visible: text !== ""
                    textFormat: Text.PlainText
                    text: row.playing ? (panel.sheet ? "Playing" : "Playing · " + row.minutesLeft) : row.length
                    color: row.ringed ? Theme.mix(Theme.pCanvas, Theme.pText, 0.7) : Theme.mix(Theme.pText, Theme.pPanel, 0.65)
                    font.pixelSize: panel.sheet ? Theme.s(14) : Theme.s(12)
                    elide: Text.ElideRight
                }
            }
        }
        background: Rectangle {
            radius: panel.sheet ? Theme.s(14) : Theme.s(8)
            color: row.ringed ? Theme.pText
                 : row.playing && !panel.sheet ? Theme.mix(Theme.accent, Theme.pPanel, 0.22)
                 : row.down ? Theme.pPressed
                 : row.hovered ? Theme.pHover
                 : panel.sheet ? Theme.mix(Theme.pText, Theme.pPanel, 0.07) : "transparent"
        }
    }
    Column {
        objectName: "episodeList"
        visible: panel.view === "episodes"
        width: parent ? parent.width : Theme.s(300)
        spacing: panel.sheet ? Theme.s(10) : Theme.s(4)
        Repeater {
            model: panel.visible && panel.view === "episodes" ? panel.shown : []
            EpisodeRow {
                required property var modelData
                entry: modelData.entry
                index: modelData.index
            }
        }
    }

    // --- The seasons ----------------------------------------------------------

    Repeater {
        model: panel.visible && panel.view === "seasons" ? panel.seasons : []
        PanelRow {
            required property var modelData
            label: modelData[1]
            selected: modelData[0] === panel.season
            onClicked: { panel.season = modelData[0]; panel.view = "episodes" }
        }
    }

    // --- The picked episode's ways to play ---------------------------------------

    Muted {
        visible: panel.view === "streams"
        color: Theme.pMuted
        width: parent ? parent.width : implicitWidth
        leftPadding: Theme.s(10)
        rightPadding: Theme.s(10)
        bottomPadding: Theme.s(6)
        wrapMode: Text.WordWrap
        text: browser.streamsLoading ? "Asking your add-ons… (" + browser.streams.length + " found so far)"
            : browser.streams.length === 0 ? "No way to play this episode was found."
            : browser.streams.length === 1 ? "1 way to play." : browser.streams.length + " ways to play. The best is first."
    }
    Column {
        objectName: "episodeStreamList"
        visible: panel.view === "streams"
        width: parent ? parent.width : Theme.s(300)
        Repeater {
            model: panel.visible && panel.view === "streams" ? browser.streams : []
            PanelRow {
                required property var modelData
                required property int index
                label: modelData.provider + " · " + modelData.name
                detail: modelData.facts || ""
                onClicked: panel.play(index)
            }
        }
    }
}
