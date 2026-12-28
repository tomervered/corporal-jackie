import QtQuick

// Near the end of an episode (Stremio's "next episode" card): the next
// one's still and name, Watch now and Dismiss. With "Play next episode by
// itself" on it counts down 10 seconds and plays it; off, it waits. The
// next episode's streams are asked for only when it plays, by Watch now or
// the countdown (Tomer's rule since 2026-11-15: no stream search unless the
// person asks, or switched it on).
Rectangle {
    id: card
    objectName: "upNextCard"
    property var episode: null     // a browser.playingEpisodes entry
    property bool countdown: false
    property int seconds: 10
    property int remaining: seconds
    signal watchNow()
    signal dismissed()

    width: Math.min(Theme.s(360), parent ? parent.width - Theme.s(24) : Theme.s(360))
    height: content.implicitHeight + Theme.s(24)
    radius: Theme.s(12)
    // The look of the player's cards (PlayerPanel), in every palette.
    color: Theme.pPanel
    border.color: Theme.fade(Theme.pText, 0.17)

    // Counts down while shown; a fresh card starts at 10 again.
    onVisibleChanged: { remaining = seconds; if (visible && countdown) tick.start(); else tick.stop() }
    onCountdownChanged: { remaining = seconds; if (visible && countdown) tick.start(); else tick.stop() }
    Timer {
        id: tick
        interval: 1000
        repeat: true
        onTriggered: {
            card.remaining -= 1
            if (card.remaining <= 0) { stop(); card.watchNow() }
        }
    }

    Column {
        id: content
        x: Theme.s(12); y: Theme.s(12)
        width: parent.width - Theme.s(24)
        spacing: Theme.s(10)
        Row {
            width: parent.width
            spacing: Theme.s(12)
            Item {
                id: still
                width: Theme.s(112); height: Theme.s(63)
                Rectangle { anchors.fill: parent; radius: Theme.s(6); color: Theme.pRaised }
                RoundedArtwork {
                    anchors.fill: parent
                    visible: !!card.episode?.thumbnail
                    radius: Theme.s(6)
                    source: card.episode?.thumbnail || ""
                }
            }
            Column {
                width: parent.width - still.width - parent.spacing
                anchors.verticalCenter: parent.verticalCenter
                spacing: Theme.s(3)
                PlainText {
                    textFormat: Text.PlainText
                    text: card.countdown ? "Next episode in " + card.remaining : "Next episode"
                    color: Theme.pMuted
                    font.pixelSize: Theme.s(12)
                }
                PlainText {
                    objectName: "upNextTitle"
                    textFormat: Text.PlainText
                    width: parent.width
                    text: card.episode ? (card.episode.seasonNumber > 0 ? "S" + card.episode.seasonNumber + " E" + card.episode.episode + " · " : "") + card.episode.title : ""
                    color: Theme.pText
                    font.pixelSize: Theme.s(15)
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                    maximumLineCount: 2
                    wrapMode: Text.WordWrap
                }
            }
        }
        Row {
            spacing: Theme.s(8)
            AppButton {
                objectName: "upNextWatch"
                primary: true
                iconName: "play"
                text: "Watch now"
                onClicked: card.watchNow()
            }
            AppButton {
                objectName: "upNextDismiss"
                text: "Dismiss"
                onClicked: card.dismissed()
            }
        }
    }
}
