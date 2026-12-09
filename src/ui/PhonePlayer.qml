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
    // A phone's top row: back on the left with the title, subtitles,
    // settings and Rotate on the right (Netflix and YouTube put them there).
    Item {
        id: phoneTopBar
        objectName: "phoneTopBar"
        anchors { left: parent.left; right: parent.right; top: parent.top
                  leftMargin: player.safeLeft + Theme.s(8); rightMargin: player.safeRight + Theme.s(8); topMargin: player.safeTop + Theme.s(8) }
        height: Theme.s(52)
        // Also while a stream is still opening: Back and X only, in the same
        // place (Tomer, 2026-12-09: the desktop's corner pill sat under the
        // status bar there).
        readonly property bool opening: player.phoneLayout && player.streamOpening && !player.pagesVisible
        visible: (player.phonePlaying || opening) && opacity > 0 && bar.openPanel === ""
        opacity: opening || (player.controlsVisible && !player.tapSeeking) ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        component TopButton: IconButton {
            onPlayer: true
            touch: true
            width: Theme.s(48); height: Theme.s(48)
            iconSize: Theme.s(24)
            enabled: player.controlsVisible || phoneTopBar.opening
        }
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
            anchors { left: phoneBack.right; verticalCenter: parent.verticalCenter }
            iconName: "close"
            tip: "Close the video"
            onClicked: { bar.closePanel(); session.stop() }
        }
        Text {
            anchors { left: phoneClose.right; leftMargin: Theme.s(6); right: phoneTools.left; rightMargin: Theme.s(8); verticalCenter: parent.verticalCenter }
            textFormat: Text.PlainText
            text: session.title
            color: Theme.pText
            font.pixelSize: Theme.s(16)
            font.weight: Font.Medium
            elide: Text.ElideRight
        }
        Row {
            id: phoneTools
            visible: session.hasMedia
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            TopButton { objectName: "phoneCaptions"; iconName: "captions"; tip: "Audio and subtitles"; onClicked: bar.togglePanel("tracks") }
            TopButton { objectName: "phoneSettingsButton"; iconName: "gear"; tip: "Playback settings"; onClicked: bar.togglePanel("settings") }
            TopButton {
                objectName: "rotateButton"
                iconName: player.playWay === "auto" ? "rotate" : "lock"
                active: player.playWay !== "auto"
                tip: player.playWay === "auto" ? "Lock the way it is" : "Turn with the phone"
                onClicked: { bar.closePanel(); player.toggleRotationLock() }
            }
        }
    }
    // The big buttons. A double tap's mark is the skip button itself
    // (Tomer, 2026-12-09): while the taps seek, that button alone stays,
    // turns once per tap and shows the seconds so far; a press on it does
    // the same as a double tap on that side.
    Row {
        objectName: "phoneCenterControls"
        anchors.centerIn: parent
        visible: player.phonePlaying && opacity > 0 && bar.openPanel === ""
        opacity: player.controlsVisible || player.tapSeeking ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        spacing: Theme.s(56)
        component BigButton: IconButton {
            onPlayer: true
            touch: true
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.s(64); height: Theme.s(64)
            iconSize: Theme.s(38)
            enabled: player.controlsVisible || player.tapSeeking
            // One even disc on each (a touch can leave a button "hovered").
            background: Rectangle { radius: width / 2; color: "#73000000" }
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
                font.pixelSize: Theme.s(14)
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
            width: Theme.s(80); height: Theme.s(80)
            iconSize: Theme.s(40)
            enabled: player.controlsVisible && !player.tapSeeking
            opacity: player.tapSeeking ? 0 : 1
            iconName: session.paused || session.state === Playback.Ended ? "play" : "pause"
            tip: session.paused || session.state === Playback.Ended ? "Play" : "Pause"
            onClicked: { session.togglePause(); player.showControls() }
        }
        SkipButton { id: forwardSkip; side: 1 }
    }

}
