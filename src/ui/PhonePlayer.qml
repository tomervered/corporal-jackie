import QtQuick
import QtQuick.Controls.Basic
import CorporalJackie.Player   // the Playback enums

// A phone's player controls (Android, short side under 500): the top row
// (Back, X, the title; subtitles, settings and the rotation lock), the big
// buttons in the middle, whose skip buttons are also the double tap's mark,
// and the pinch's label. Main.qml owns the state (controlsVisible,
// tapSeeking, playWay...); this file only draws it. See docs/GUI_SCALING.md,
// "Phones (Android only)".
Item {
    id: phonePlayer
    required property var player   // Main.qml's window
    required property var bar      // the ControlBar, for its panels
    anchors.fill: parent
    visible: player.phoneLayout

    // The double tap's mark: that side's skip button turns once.
    function turnSkip(side) { (side < 0 ? backSkip : forwardSkip).turn() }
    // Where the top row ends: the upscaler badge goes under it.
    readonly property real topRowBottom: phoneTopBar.y + phoneTopBar.height
    // Top of the round Back/Play/Forward row: the buffering note sits above it.
    readonly property real centerTop: centerControls.y


    // While pinching: only the name of what letting go picks.
    Rectangle {
        objectName: "pinchCue"
        visible: player.pinchHandler.active && player.pinchHandler.zone !== 0
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: player.safeTop + Theme.s(18) }
        width: pinchText.implicitWidth + Theme.s(32); height: Theme.s(36); radius: height / 2
        color: Qt.rgba(Theme.pPanel.r, Theme.pPanel.g, Theme.pPanel.b, 0.92)
        Text {
            id: pinchText
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: player.pinchHandler.zone > 0 ? "Crop to screen" : "Original"
            color: Theme.pText
            font.pixelSize: Theme.s(14)
        }
    }
    // Upright (mock-up 13d): the picture is a 16:9 strip under the top
    // row, the seek bar, the big buttons and the volume under it.
    readonly property real uprightVideoTop: topRowBottom + Theme.s(28)
    readonly property real uprightControlsBottom: uprightVideoTop + Math.round(player.width * 9 / 16) + Theme.s(20)
                                                  + Theme.s(112) + Theme.s(120)
    // The top row's buttons, for a gamepad's ring (ControlBar.cornerButtons).
    readonly property var padButtons: [phoneBack, phoneClose, captionsButton, settingsButton, rotateButton]

    // A round button on a dark disc (mock-up 13).
    component TopButton: IconButton {
        onPlayer: true
        touch: true
        width: Theme.s(44); height: Theme.s(44)
        iconSize: Theme.s(22)
        enabled: player.controlsVisible || phoneTopBar.opening
        background: Rectangle {
            radius: width / 2
            color: parent.down ? Qt.rgba(0, 0, 0, 0.7) : Qt.rgba(Theme.pCanvas.r, Theme.pCanvas.g, Theme.pCanvas.b, 0.62)
        }
    }
    // A phone's top row: Back, X and the title on the left (with the
    // episode or chapter under it), subtitles, settings and Rotate on the
    // right, icons only (Tomer, 2026-12-13).
    Item {
        id: phoneTopBar
        objectName: "phoneTopBar"
        anchors { left: parent.left; right: parent.right; top: parent.top
                  leftMargin: player.safeLeft + Theme.s(22); rightMargin: player.safeRight + Theme.s(22); topMargin: player.safeTop + Theme.s(16) }
        height: Theme.s(48)
        // Also while a stream is still opening: Back and X only, in the same
        // place (Tomer, 2026-12-09: the desktop's corner pill sat under the
        // status bar there).
        readonly property bool opening: player.phoneLayout && player.streamOpening && !player.pagesVisible
        visible: (player.phonePlaying || opening) && opacity > 0
        opacity: opening || (player.controlsVisible && !player.tapSeeking) ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        TopButton {
            id: phoneBack
            objectName: "phoneBack"
            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
            iconName: "arrowLeft"
            tip: "Back to the library (pauses)"
            onClicked: { bar.closePanel(); player.toggleBrowse() }
        }
        TopButton {
            id: phoneClose
            objectName: "phoneClose"
            anchors { left: phoneBack.right; leftMargin: Theme.s(12); verticalCenter: parent.verticalCenter }
            iconName: "close"
            tip: "Close the video"
            onClicked: { bar.closePanel(); session.stop() }
        }
        Column {
            anchors { left: phoneClose.right; leftMargin: Theme.s(14); right: phoneTools.left; rightMargin: Theme.s(10); verticalCenter: parent.verticalCenter }
            Text {
                width: parent.width
                textFormat: Text.PlainText
                text: bar.heading
                color: Theme.pText
                font.pixelSize: Theme.s(19)
                font.weight: Font.Bold
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                visible: text !== "" && !player.phoneUpright
                textFormat: Text.PlainText
                text: bar.subheading
                color: Theme.mix(Theme.pText, Theme.pPanel, 0.78)
                font.pixelSize: Theme.s(13)
                elide: Text.ElideRight
            }
        }
        Row {
            id: phoneTools
            visible: session.hasMedia
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            spacing: Theme.s(12)
            TopButton {
                id: captionsButton
                objectName: "phoneCaptions"
                iconName: "captions"
                tip: "Audio and subtitles"
                onClicked: bar.togglePanel("tracks")
            }
            TopButton {
                id: settingsButton
                objectName: "phoneSettingsButton"
                iconName: "gear"
                tip: "Player settings"
                onClicked: bar.openPanel === "settings" || bar.openPanel === "picture" ? bar.closePanel() : bar.togglePanel("settings")
            }
            // Turns with the phone, fixed sideways, fixed upright, and round.
            TopButton {
                id: rotateButton
                objectName: "rotateButton"
                iconName: player.playWay === "landscape" ? "phoneLandscape" : player.playWay === "portrait" ? "phonePortrait" : "screenRotation"
                iconSize: player.playWay === "auto" ? Theme.s(22) : Theme.s(24)
                tip: player.playWay === "auto" ? "Turns with the phone" : player.playWay === "landscape" ? "Fixed landscape" : "Fixed portrait"
                onClicked: { bar.closePanel(); player.toggleRotationLock() }
            }
        }
    }
    // The big buttons. A double tap's mark is the skip button itself
    // (Tomer, 2026-12-09): while the taps seek, that button alone stays,
    // turns once per tap and shows the seconds so far; a press on it does
    // the same as a double tap on that side. Play is a dark disc too
    // (mock-up 13 had it white; Tomer, 2026-12-15: like the skips);
    // sideways the discs are see-through, upright dark.
    Row {
        id: centerControls
        objectName: "phoneCenterControls"
        anchors.horizontalCenter: parent.horizontalCenter
        y: player.phoneUpright ? bar.y + bar.middleTop + (bar.middleRoom - height) / 2 : (parent.height - height) / 2
        visible: player.phonePlaying && opacity > 0
        opacity: player.controlsVisible || player.tapSeeking ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        spacing: player.phoneUpright ? Theme.s(36) : Theme.s(50)
        component BigButton: IconButton {
            onPlayer: true
            touch: true
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.s(58); height: Theme.s(58)
            iconSize: Theme.s(28)
            enabled: player.controlsVisible || player.tapSeeking
            // One even disc on each (a touch can leave a button "hovered").
            background: Rectangle {
                radius: width / 2
                color: player.phoneUpright ? Theme.mix(Theme.pText, Theme.pCanvas, 0.14) : Qt.rgba(1, 1, 1, 0.2)
            }
            Behavior on opacity { NumberAnimation { duration: 150 } }
        }
        component SkipButton: BigButton {
            id: skip
            property int side: 1
            iconName: side < 0 ? "back10" : "forward10"
            tip: side < 0 ? "Back 10 seconds" : "Forward 10 seconds"
            opacity: player.tapSeeking && player.tapSide !== side ? 0 : 1
            // The seconds so far, upright while the button turns.
            Text {
                objectName: skip.side > 0 ? "tapTotal" : "tapTotalBack"
                visible: player.tapSide === skip.side
                anchors.centerIn: parent
                anchors.verticalCenterOffset: Theme.s(1)
                rotation: -skip.rotation
                textFormat: Text.PlainText
                text: player.tapTotal
                color: Theme.pText
                font.pixelSize: Theme.s(13)
                font.weight: Font.Bold
            }
            RotationAnimation on rotation {
                id: spin
                running: false
                from: 0; to: skip.side * 360
                direction: skip.side < 0 ? RotationAnimation.Counterclockwise : RotationAnimation.Clockwise
                duration: 380
                easing.type: Easing.OutCubic
            }
            function turn() { spin.restart() }
            onClicked: { player.seekTap(side, Qt.point(x, y)); player.showControls() }
        }
        SkipButton { id: backSkip; side: -1 }
        BigButton {
            objectName: "phonePlayPause"
            width: Theme.s(76); height: Theme.s(76)
            iconSize: Theme.s(34)
            enabled: player.controlsVisible && !player.tapSeeking
            opacity: player.tapSeeking ? 0 : 1
            iconName: session.paused || session.state === Playback.Ended ? "play" : "pause"
            tip: session.paused || session.state === Playback.Ended ? "Play" : "Pause"
            onClicked: { session.togglePause(); player.showControls() }
            // A dark disc like the skips, not white (Tomer, 2026-12-15).
        }
        SkipButton { id: forwardSkip; side: 1 }
    }

}
