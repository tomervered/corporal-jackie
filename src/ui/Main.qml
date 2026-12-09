import QtQuick
import QtQuick.Window
import QtQuick.Controls.Basic
import QtQuick.Dialogs
import CorporalJackie.Player   // VideoSurface, Session and the Playback enums, from C++
import "Format.js" as Format
import "Notices.js" as Notices

// The main window. It binds only to `session` (the Playback Session) and never
// to the player behind it, so a Cast target can replace it later.
Window {
    id: root
    // 1280 x 720, or less where the screen's free area is smaller (a 14 inch
    // laptop at 150% has 1280 x 720 in all, before the taskbar and the title
    // bar), placed in the middle of it. Was a fixed 1280 x 720 at the
    // system's chosen spot, which ran under the taskbar on such screens.
    // Set once when the window is made, so it keeps the size it is dragged to.
    width: 1280
    height: 720
    // Android: the system sizes the window to the screen and turns it with
    // the phone. A size set here, or the desktop's 640 x 360 minimum, made it
    // wider than a phone in portrait and cut the pages off on the right
    // (2026-12-07).
    readonly property bool onAndroid: Qt.platform.os === "android"
    Component.onCompleted: {
        if (onAndroid) { showMaximized(); settleScale(); return }
        const freeWidth = Math.min(Screen.desktopAvailableWidth, Screen.width)
        const freeHeight = Math.min(Screen.desktopAvailableHeight, Screen.height)
        if (freeWidth <= 0 || freeHeight <= 0) return   // no screen known (tests)
        width = Math.max(minimumWidth, Math.min(1280, freeWidth - 40))
        height = Math.max(minimumHeight, Math.min(720, freeHeight - 80))
        x = Screen.virtualX + Math.max(0, (freeWidth - width) / 2)
        y = Screen.virtualY + Math.max(0, (freeHeight - height) / 2)
        settleScale()   // the first size is used at once
    }
    // A phone: Android with a short side under 500 (phones are 360 to 480
    // wide; a tablet or an Android TV, 540 and more, keeps the desktop
    // layout). The pages get a bottom tab bar when upright and a slim rail
    // sideways; the player is full screen, opens sideways and takes taps,
    // double taps and pinches (Tomer, 2026-12-07). Tests set it.
    property bool phoneLayout: onAndroid && Math.min(width, height) < 500
    // A phone player: the system bars hide while a video shows, and the
    // picture turns with the phone ("auto"), unless the lock button holds it
    // the way it is ("landscape" or "portrait"; Tomer, 2026-12-07).
    readonly property bool phonePlaying: phoneLayout && session.hasMedia && !pagesVisible
    property string playWay: "auto"
    function toggleRotationLock() {
        playWay = playWay !== "auto" ? "auto" : width > height ? "landscape" : "portrait"
        osd(playWay === "auto" ? "Turns with the phone" : "Locked " + playWay)
    }
    function applyPlayWay() {
        if (typeof deviceScreen !== "undefined") deviceScreen.requestOrientation(phonePlaying ? playWay : "")
    }
    onPhonePlayingChanged: { session.fullScreen = phonePlaying; applyPlayWay() }
    onPlayWayChanged: applyPlayWay()
    minimumWidth: onAndroid ? 0 : 640
    minimumHeight: onAndroid ? 0 : 360
    // The parts of the window under the status bar, the navigation bar and a
    // camera cut-out (Android draws the app behind them). main.cpp sets them
    // from QWindow::safeAreaMargins (Qt 6.9 and newer); 0 on the desktop.
    property real safeLeft: 0
    property real safeRight: 0
    property real safeTop: 0
    property real safeBottom: 0
    visible: true
    // Behind the pages, the pages' own colour: a window dragged bigger shows
    // its new edge before the pages are drawn there, and that strip was
    // black on a light look.
    color: root.pagesVisible && !session.hasMedia && !session.loading ? Theme.background : "black"

    // The look: Theme follows the saved choice, and Qt's own controls (menus,
    // tooltips, scroll bars, dialogs' parts) take their colours from it.
    Binding {
        target: Theme
        property: "selection"
        value: ({ mode: preferences.colorMode, edits: preferences.colorEdits })
    }
    Binding { target: Theme; property: "playerHalo"; value: preferences.playerHalo }
    // Interface size (docs/GUI_SCALING.md). Auto: 1 in a 1280 x 720 window,
    // the size everything was drawn for; smaller in smaller windows (down to
    // 0.85, below which body text gets under 13 px) and larger in larger ones
    // (up to 2, growing at 60% of the window's pace, so a big screen shows
    // more, not only bigger; 2 is reached by a 3840 x 2160 window, a 4K
    // screen at 100%).
    // The smaller of the width and height ratios wins, so the pages fit both
    // ways. Steps of 0.05: dragging the window's edge relays the pages out
    // now and then, not on every pixel. Settings can fix it at a percent.
    readonly property real fitScale: {
        const ratio = Math.min(width / 1280, height / 720)
        const grown = ratio > 1 ? 1 + (ratio - 1) * 0.6 : ratio
        return Math.max(0.85, Math.min(2, Math.round(grown * 20) / 20))
    }
    // The screen's diagonal in inches, from the size it reports (Windows
    // reads it from the screen's EDID). 0 when it reports none.
    readonly property real screenInches: Screen.pixelDensity > 0
        ? Math.sqrt(Screen.width * Screen.width + Screen.height * Screen.height) / Screen.pixelDensity / 25.4 : 0
    // A TV is watched from 2 to 4 m, a desk monitor from about 0.6 m. On a
    // TV the page is laid out as at 1280 x 720 and stretched to fill the
    // screen: the window's ratio without Auto's 60% damping (1.5 on a 1080p
    // TV, 3 on a 4K TV at 100%). Everything is then the same share of the
    // screen on any TV. (Until 2026-11-30 the TV size was 1.6 times Auto,
    // 2.0 on a 1080p TV: the header and hero filled the screen and the
    // poster rows started below it.)
    // Auto does this on a screen that says it is 45 inch or more; "tv" in
    // Settings does it on any screen, for a TV that reports no size or a
    // small one. Capped at 3.
    readonly property bool tvDistance: preferences.interfaceSize === "tv"
        || (preferences.interfaceSize === "auto" && screenInches >= 45)
    readonly property real tvScale:
        Math.max(0.85, Math.min(3, Math.round(Math.min(width / 1280, height / 720) * 20) / 20))
    readonly property bool followsWindow: preferences.interfaceSize === "auto" || preferences.interfaceSize === "tv"
    readonly property real wantedScale: followsWindow
        ? (tvDistance ? tvScale : fitScale)
        : Number(preferences.interfaceSize) / 100
    // While the window's edge is dragged, the size Auto wants changes many
    // times a second, and every change lays all the pages out again: the
    // poster rows jumped and the window shook (Tomer's recording,
    // 2026-11-30). The size in use waits until the window has kept still
    // for a moment; the pages only stretch meanwhile. A size picked in
    // Settings, maximizing and full screen take effect at once.
    property real shownScale: wantedScale
    // The pages' size waits the same way (0.4.3): each step of a drag laid
    // every row and grid out again at the new width, and on Windows a drag
    // ran at about 16 frames a second. Now the pages keep their size while
    // the edge moves (a window dragged bigger shows Theme.background past
    // them, a smaller one cuts them off) and are laid out once at the end.
    property real pagesWidth: width
    property real pagesHeight: height
    function settleScale() {
        scaleSettle.stop()
        shownScale = wantedScale
        pagesWidth = width
        pagesHeight = height
    }
    Timer { id: scaleSettle; interval: 200; onTriggered: root.settleScale() }
    function sizeChanged() {
        if (!visible || visibility !== Window.Windowed) settleScale()
        else scaleSettle.restart()
    }
    onWantedScaleChanged: {
        if (!followsWindow) settleScale()
        else sizeChanged()
    }
    onWidthChanged: sizeChanged()
    onHeightChanged: sizeChanged()
    Connections {
        target: preferences
        function onInterfaceSizeChanged() { root.settleScale() }
    }
    Binding { target: Theme; property: "scale"; value: root.shownScale }

    palette {
        window: Theme.panel
        windowText: Theme.text
        base: Theme.panel
        text: Theme.text
        button: Theme.panel
        buttonText: Theme.text
        brightText: Theme.text
        highlight: Theme.accent
        highlightedText: Theme.accentText
        light: Theme.raised
        midlight: Theme.pressed
        mid: Theme.line
        dark: Theme.line
        shadow: "#000000"
        placeholderText: Theme.muted
        toolTipBase: Theme.panel
        toolTipText: Theme.text
    }
    title: (session.hasMedia || session.loading) && session.title !== "" ? session.title + " - Corporal Jackie" : "Corporal Jackie"

    property bool controlsVisible: true
    property bool statsVisible: false
    property bool browseVisible: false
    // The pages fill the window when nothing plays, and cover the video on B.
    readonly property bool pagesVisible: browseVisible || settingsVisible || (!session.hasMedia && !session.loading)
    property bool settingsVisible: false
    property bool episodesVisible: false
    property int windowedVisibility: Window.Windowed
    property string errorText: ""
    property string osdText: ""
    // How far the last jump in the video went ("+0:05", "-1:00"): jumps
    // within a second of each other add up. -1 = no position seen yet.
    property real lastPosition: -1
    property real jumpTotal: 0
    property string jumpText: ""
    function noteJump(delta) {
        jumpTotal = jumpTimer.running ? jumpTotal + delta : delta
        const s = Math.round(Math.abs(jumpTotal))
        if (s === 0) { jumpText = ""; return }
        const h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60, sec = s % 60
        jumpText = (jumpTotal < 0 ? "-" : "+") + (h > 0 ? h + ":" + String(m).padStart(2, "0") : m)
                   + ":" + String(sec).padStart(2, "0")
        jumpTimer.restart()
        showControls()
    }
    // When the pages close by themselves (a video started from them), the
    // keys go to the player again.
    onPagesVisibleChanged: if (!pagesVisible && !settingsVisible) inputLayer.forceActiveFocus()

    // --- Helpers -----------------------------------------------------------

    // What a torrent is doing, in words, while the player waits for it.
    readonly property bool streaming: session.streamPhase !== Playback.Inactive
    readonly property string streamText: {
        const peers = session.streamPeers === 1 ? "1 peer" : session.streamPeers + " peers"
        switch (session.streamPhase) {
        case Playback.FindingPeers: return "Looking for peers…"
        case Playback.FetchingMetadata: return "Getting the file list from " + peers + "…"
        case Playback.Stalled:
            return session.streamPeers === 0 ? "Waiting for peers… still trying"
                 : "Waiting for the next part… " + peers + " connected, " + Format.rate(session.streamRate)
        case Playback.Buffering:
            return "Buffering " + session.streamPercent + "% · " + peers + " · " + Format.rate(session.streamRate)
        default:
            return "Buffering " + session.bufferPercent + "% · " + peers + " · " + Format.rate(session.streamRate)
        }
    }

    // Opens what was pasted or typed: a magnet link, an info hash, a web link
    // or a file path. Returns false if it is empty.
    function openText(text) {
        text = (text || "").trim()
        if (text === "") return false
        session.openPath(text)
        return true
    }

    // A link from outside: the command line, or another copy of the app
    // (a magnet or stremio:// link clicked in the browser). Arrives after
    // the first-run answer.
    function openFromOutside(link) {
        if (/^stremio:\/\//i.test(link)) {
            if (session.hasMedia || session.loading) root.browseVisible = true
            root.settingsVisible = false
            pagesView.offerAddon(link)
            return
        }
        openText(link)
    }
    function bringToFront() {
        if (root.visibility === Window.Minimized) root.showNormal()
        root.raise()
        root.requestActivate()
    }
    Connections {
        target: inbox
        function onLinkArrived(link) { root.openFromOutside(link) }
        function onRaiseRequested() { root.bringToFront() }
    }

    function osd(text) {
        root.osdText = text
        osdTimer.restart()
    }

    function toggleBrowse() {
        if (!session.hasMedia && !session.loading) { pagesView.goTop("home"); pagesView.show(); return }
        root.browseVisible = !root.browseVisible
        if (!root.browseVisible) inputLayer.forceActiveFocus()
    }

    // Settings is a page: over a video it shows the pages, and closing it
    // goes back to where it was opened from.
    function toggleSettings() {
        root.settingsVisible = !root.settingsVisible
        if (root.pagesVisible) pagesView.focusPage()
        else inputLayer.forceActiveFocus()
    }

    function toggleEpisodes() {
        root.episodesVisible = !root.episodesVisible && browser.playingEpisodes.length > 0
        if (root.episodesVisible) { root.browseVisible = false; controlBar.closePanel() }
        else inputLayer.forceActiveFocus()
    }

    // Use the same window transition for keyboard, pointer and session events.
    function toggleFullscreen() { session.fullScreen = !session.fullScreen }
    onVisibilityChanged: {
        Qt.callLater(root.settleScale)
        if (root.visibility === Window.Windowed || root.visibility === Window.Maximized) {
            root.windowedVisibility = root.visibility
            session.fullScreen = false
        } else if (root.visibility === Window.FullScreen) {
            session.fullScreen = true
        }
    }

    // A phone's pinch: fill the screen (the picture's overflowing sides are
    // cut) or show all of it.
    function fillScreen(fill) {
        if (!session.supports("Crop")) return
        session.setScreenFit(fill ? "crop" : "")
        osd(fill ? "Crop to screen" : "Original")
    }
    // A short buzz on a phone: "tick" or "press". Android plays it only when
    // the phone's own touch vibration is on, so there is no setting of ours
    // (Tomer, 2026-12-07).
    function buzz(kind) {
        if (root.phoneLayout && typeof deviceScreen !== "undefined")
            deviceScreen.haptic(kind)
    }
    // A double tap (and each quick tap after it) on one side: 10 s more that
    // way, the side lit with the total so far and a ripple from the finger.
    property int tapTotal: 0
    property point tapPoint
    function seekTap(side, point) {
        tapTotal = side === tapSide && tapCueTimer.running ? tapTotal + 10 : 10
        session.seekRelative(10 * side)
        tapSide = side
        tapPoint = point
        tapCueTimer.restart()
        if (phonePlaying) (side < 0 ? backSkip : forwardSkip).turn()
        buzz("tick")
    }
    property int tapSide: 0   // the side of the last double tap: -1 left, 1 right
    // A phone, Netflix style: while double taps seek, only the skip mark
    // shows; the rest of the controls step aside and come back as they were.
    readonly property bool tapSeeking: phonePlaying && tapSide !== 0
    Timer { id: tapCueTimer; interval: 800; onTriggered: { root.tapSide = 0; root.tapTotal = 0 } }

    function showControls() {
        root.controlsVisible = true
        hideTimer.restart()
    }

    // --- Session events ---------------------------------------------------

    Connections {
        target: session
        function onErrorOccurred(error, message) {
            root.errorText = error === Playback.UnsupportedFile
                ? "This file isn't a video or audio format the player understands."
                : error === Playback.LoadFailed
                    ? "The file couldn't be opened. It may have moved, or it may be damaged."
                    : error === Playback.TargetUnavailable
                        ? "The playback device stopped responding."
                    : error === Playback.NoPeers
                        ? "Nobody sharing this torrent was found. Try again later, or pick another source."
                    : error === Playback.StreamFailed
                        ? "The torrent stopped with an error (a full disk, maybe). The log has details."
                    : error === Playback.TorrentsOff
                        ? Notices.torrentsOff
                        : "Something went wrong inside the player (" + message + "). The log has details."
            errorTimer.restart()
        }
        function onStateChanged() {
            if (session.hasMedia) root.errorText = ""
            else { root.lastPosition = -1; root.jumpText = ""; root.playWay = "auto" }
        }
        // Playing moves the position by about the speed, once or twice a
        // second; anything bigger is a jump, and the person sees by how much.
        function onPositionChanged() {
            const now = session.position
            if (root.lastPosition >= 0) {
                const delta = now - root.lastPosition
                if (Math.abs(delta) > 1.5 * Math.max(1, session.speed) + 0.5)
                    root.noteJump(delta)
            }
            root.lastPosition = now
        }
        function onScreenshotSaved(path) { root.osd("Screenshot saved to Pictures › Corporal Jackie") }
        function onFullScreenChanged() {
            if ((root.visibility === Window.FullScreen) !== session.fullScreen)
                root.visibility = session.fullScreen ? Window.FullScreen : root.windowedVisibility
        }
        // mpv's I key: mpv's own stats need a script, so the app shows its own.
        // B: the pages (Main Menu), as the corner's Back button does.
        function onAppActionRequested(action) {
            if (action === "stats") root.statsVisible = !root.statsVisible
            else if (action === "browse") { controlBar.closePanel(); root.toggleBrowse() }
        }
    }

    Timer { id: errorTimer; interval: 8000; onTriggered: root.errorText = "" }
    Timer { id: jumpTimer; interval: 1200; onTriggered: root.jumpText = "" }
    Timer { id: osdTimer; interval: 1600; onTriggered: root.osdText = "" }
    Timer {
        id: hideTimer
        interval: 2500
        onTriggered: if (session.hasMedia && !session.paused && !controlBar.inUse && !cornerHover.hovered && !root.episodesVisible) root.controlsVisible = false
    }

    // Android: leaving the app (home, another app, the screen off) pauses
    // the video; it does not play on unseen (Tomer, 2026-12-07).
    Connections {
        target: Qt.application
        enabled: root.onAndroid
        function onStateChanged() {
            if ((Qt.application.state === Qt.ApplicationHidden || Qt.application.state === Qt.ApplicationSuspended)
                    && session.hasMedia && !session.paused)
                session.pause()
        }
    }

    // --- Video --------------------------------------------------------------

    VideoSurface {
        objectName: "videoSurface"
        // Keep the render bridge alive after playback, but release the
        // window-sized framebuffer while browsing with no video loaded.
        width: session.loading || session.hasMedia ? root.width : 1
        height: session.loading || session.hasMedia ? root.height : 1
        covered: root.pagesVisible
        playbackSession: session  // not "session:", which would bind to itself
        // A phone's pinch: the picture follows the fingers until they let go.
        scale: pinch.active ? Math.max(0.85, Math.min(1.35, pinch.activeScale)) : 1
        Behavior on scale { enabled: !pinch.active; NumberAnimation { duration: 150 } }
    }
    // A phone: the picture dims while the controls show, so they read on
    // any picture (the desktop's bar has its own fade instead).
    Rectangle {
        anchors.fill: parent
        color: "black"
        visible: root.phonePlaying
        opacity: root.controlsVisible && !root.tapSeeking ? 0.4 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
    }

    FileDialog {
        id: openDialog
        title: "Open a video"
        nameFilters: ["Videos (*.mkv *.mp4 *.m4v *.avi *.mov *.webm *.ts *.m2ts *.wmv *.flv)", "All files (*)"]
        onAccepted: session.open(selectedFile)
    }

    LinkPopup {
        id: linkPopup
        anchors.centerIn: parent
        width: Math.min(Theme.s(560), root.width - Theme.s(48))
        onOpenRequested: text => { if (root.openText(text)) linkPopup.close() }
        onClosed: inputLayer.forceActiveFocus()
    }

    FileDialog {
        id: audioDialog
        title: "Load an audio track"
        nameFilters: ["Audio (*.mka *.m4a *.aac *.ac3 *.eac3 *.dts *.flac *.mp3 *.ogg *.opus *.wav)", "All files (*)"]
        onAccepted: session.addExternalAudio(selectedFile)
    }

    FileDialog {
        id: subtitleDialog
        title: "Load a subtitle file"
        nameFilters: ["Subtitles (*.srt *.ass *.ssa *.vtt *.sub *.sup)", "All files (*)"]
        onAccepted: session.addExternalSubtitle(selectedFile)
    }

    // --- Keyboard and mouse ------------------------------------------------

    Item {
        id: inputLayer
        anchors.fill: parent
        focus: true
        property bool escapeHandled: false

        // Handle window commands immediately. mpv handles playback keys and
        // repeats held keys itself, so Qt's repeats are dropped.
        Keys.onPressed: event => {
            event.accepted = true
            if (event.isAutoRepeat) return
            // Shift+F belongs to mpv (subtitle size).
            if (event.key === Qt.Key_F && event.modifiers === Qt.NoModifier) {
                root.toggleFullscreen()
                return
            }
            // Esc closes the open panel before it leaves full screen.
            if (event.key === Qt.Key_Escape) {
                inputLayer.escapeHandled = controlBar.openPanel !== "" || session.fullScreen
                if (controlBar.openPanel !== "") controlBar.closePanel()
                else if (session.fullScreen) session.fullScreen = false
                if (inputLayer.escapeHandled) return
            }
            // mpv's own screenshot keys, when the Misc switch has them off.
            if (!preferences.screenshots && event.key === Qt.Key_S)
                return
            session.keyEvent(event.key, event.modifiers, event.text, true)
        }
        Keys.onReleased: event => {
            event.accepted = true
            if (event.isAutoRepeat) return
            if (event.key === Qt.Key_Escape && inputLayer.escapeHandled) {
                inputLayer.escapeHandled = false
                return
            }
            session.keyEvent(event.key, event.modifiers, event.text, false)
        }
        // A key held while a panel opens is never released here: stop mpv
        // repeating it.
        onActiveFocusChanged: if (!activeFocus) session.keyEvent(0, 0, "", false)

        MouseArea {
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: root.controlsVisible || !session.hasMedia ? Qt.ArrowCursor : Qt.BlankCursor
            onPositionChanged: if (!root.phoneLayout) root.showControls()
            // With a panel open, a click on the picture closes it instead.
            // A phone uses the tap and pinch handlers below instead: this
            // area would take the first finger and leave pinch nothing.
            enabled: !root.phoneLayout
            onClicked: {
                inputLayer.forceActiveFocus()
                if (controlBar.openPanel !== "") controlBar.closePanel()
                else if (session.hasMedia) session.togglePause()
            }
            onDoubleClicked: root.toggleFullscreen()
        }
        // A phone: a tap shows or hides the controls (pause is the big
        // button in the middle); a double tap on the left or right third
        // jumps 10 s back or forward, and each quick tap after it 10 more.
        TapHandler {
            enabled: root.phoneLayout
            onSingleTapped: {
                inputLayer.forceActiveFocus()
                // The tap after a double tap's run is part of it, not a
                // tap to show or hide the controls (they flashed, 2026-12-08).
                if (tapCueTimer.running) return
                if (controlBar.openPanel !== "") controlBar.closePanel()
                else if (root.controlsVisible) root.controlsVisible = false
                else root.showControls()
            }
            onTapped: eventPoint => {
                if (tapCount < 2 || !session.hasMedia || controlBar.openPanel !== "") return
                const x = eventPoint.position.x, w = inputLayer.width
                const side = x < w / 3 ? -1 : x > w * 2 / 3 ? 1 : 0
                if (side !== 0) root.seekTap(side, eventPoint.position)
                else if (tapCount === 2) session.togglePause()
            }
        }
        // A phone: pinch out crops the picture to the screen, pinch in shows
        // all of it. The picture follows the fingers, a label says what
        // letting go will do, and it buzzes as it passes either mark.
        PinchHandler {
            id: pinch
            target: null
            enabled: root.phonePlaying
            property real lastScale: 1
            property int zone: 0   // -1 fit, 0 nothing, 1 crop
            onActiveScaleChanged: {
                lastScale = activeScale
                const z = activeScale > 1.12 ? 1 : activeScale < 0.9 ? -1 : 0
                if (z !== zone) { zone = z; if (z !== 0) root.buzz("tick") }
            }
            onActiveChanged: {
                if (active) { lastScale = 1; zone = 0; return }
                if (zone > 0) root.fillScreen(true)
                else if (zone < 0) root.fillScreen(false)
                zone = 0
            }
        }

        DropArea {
            anchors.fill: parent
            enabled: preferences.privacyChosen   // nothing opens before the first-run answer
            onDropped: drop => {
                // A magnet link dragged from a browser arrives as text.
                if (!drop.hasUrls) { if (drop.hasText) root.openText(drop.text); return }
                const url = drop.urls[0].toString()
                if (/^magnet:/i.test(url)) { root.openText(url); return }
                // A subtitle file dropped on a playing video is added to it.
                if (session.hasMedia && /\.(srt|ass|ssa|vtt|sub|sup)$/i.test(url)) session.addExternalSubtitle(drop.urls[0])
                else session.open(drop.urls[0])
            }
        }
    }

    // --- Empty state -------------------------------------------------------

    // While a new item loads, the last frame of the old one may still be on
    // screen: dim it, and show only what the loading is doing.
    Rectangle {
        anchors.fill: parent
        visible: session.loading && !session.hasMedia
        color: "#c0000000"
    }
    Toast {
        anchors.centerIn: parent
        visible: session.loading && !session.hasMedia
        text: root.streaming ? root.streamText : "Opening…"
    }

    // --- Pages: home, discover, details, library... (press B while playing) -----

    // A phone: the pages keep clear of the status bar and the cutout, so
    // fill that room too, or the paused picture shows through it after
    // going back from a video (Tomer, 2026-12-07). Sideways, the side bar's
    // colour runs on under the cutout.
    Rectangle {
        anchors.fill: parent
        visible: root.phoneLayout && root.pagesVisible
        color: Theme.background
        Rectangle {
            visible: !pagesView.tabBarShown
            anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
            width: root.safeLeft
            color: Theme.panel
        }
    }
    Pages {
        id: pagesView
        objectName: "pages"
        visible: root.pagesVisible
        // Keep the library state while watching without relaying out its
        // hidden pages at every step of a native window resize.
        x: root.safeLeft
        y: root.safeTop
        Binding on width { when: root.pagesVisible; value: root.pagesWidth - root.safeLeft - root.safeRight; restoreMode: Binding.RestoreNone }
        Binding on height { when: root.pagesVisible; value: root.pagesHeight - root.safeTop - root.safeBottom; restoreMode: Binding.RestoreNone }
        settingsOpen: root.settingsVisible
        phone: root.phoneLayout
        onCloseRequested: { root.browseVisible = false; root.settingsVisible = false; inputLayer.forceActiveFocus() }
        onSettingsRequested: root.toggleSettings()
        onOpenFileRequested: openDialog.open()
        onOpenLinkRequested: linkPopup.open()
        onMessage: (text, isError) => { if (isError) { root.errorText = text; errorTimer.restart() } else root.osd(text) }
    }

    // --- Episodes of the series that is playing ---------------------------------

    EpisodesPanel {
        id: episodesPanel
        objectName: "episodesPanel"
        visible: root.episodesVisible && !root.pagesVisible && session.hasMedia
        anchors { top: parent.top; bottom: parent.bottom; right: parent.right; margins: Theme.s(16) }
        // Under Back and Close, so they never cover its own ×.
        anchors.topMargin: corner.y + corner.height + Theme.s(10)
        // Above the control bar, which stays usable while it is open.
        anchors.bottomMargin: Theme.s(72)
        width: Math.min(Theme.s(440), parent.width - Theme.s(32))
        onCloseRequested: root.toggleEpisodes()
        onStreamPicked: { root.episodesVisible = false; inputLayer.forceActiveFocus() }
    }
    // A movie, a file or a link has no episodes.
    Connections {
        target: browser
        function onPlayingShowChanged() { if (browser.playingEpisodes.length === 0) root.episodesVisible = false }
    }

    // --- Overlays ------------------------------------------------------------

    // Short messages, top centre
    Toast {
        anchors { top: parent.top; horizontalCenter: parent.horizontalCenter; topMargin: Theme.s(24) }
        visible: root.osdText !== "" && root.errorText === ""
        text: root.osdText
        fontSize: Theme.s(16)
    }

    // What the upscaler is doing ("NVIDIA VSR on · 720p → 1440p"), top left:
    // for a few seconds each time that changes, and whenever the controls
    // show. Green: running; grey: idle or starting; amber: it could not run.
    Rectangle {
        id: upscalerBadge
        objectName: "upscalerBadge"
        anchors { top: parent.top; left: parent.left; margins: Theme.s(16) }
        // A phone: under the top row (Back, X and the title), clear of the
        // status bar and the cutout (Tomer, 2026-12-07: it sat on them).
        anchors.topMargin: root.phonePlaying ? phoneTopBar.y + phoneTopBar.height + Theme.s(4) : Theme.s(16)
        anchors.leftMargin: root.phonePlaying ? root.safeLeft + Theme.s(16) : Theme.s(16)
        visible: preferences.showUpscalerBadge && session.hasMedia && session.upscalerStatus !== "" && !root.pagesVisible
                 && (upscalerBadgeTimer.running || root.controlsVisible)
        width: badgeRow.implicitWidth + Theme.s(24)
        height: badgeRow.implicitHeight + Theme.s(12)
        radius: height / 2
        color: "#a0000000"
        Row {
            id: badgeRow
            anchors.centerIn: parent
            spacing: Theme.s(8)
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: Theme.s(10); height: Theme.s(10); radius: Theme.s(5)
                color: session.upscalerProblem ? "#f0a030"
                     : session.upscalerStatus.indexOf(" on · ") >= 0 ? "#40c060" : "#909090"
            }
            Text {
                textFormat: Text.PlainText
                text: session.upscalerStatus
                color: Theme.pText
                font.pixelSize: Theme.s(14)
            }
        }
        Timer { id: upscalerBadgeTimer; interval: 5000 }
        Connections {
            target: session
            function onUpscalerStatusChanged() { if (session.upscalerStatus !== "") upscalerBadgeTimer.restart() }
        }
    }

    // Buffering. A torrent that stalls mid-play shows here too, even before
    // mpv's own buffer runs out.
    Toast {
        anchors.centerIn: parent
        visible: session.hasMedia
                 && (session.buffering || session.streamPhase === Playback.Stalled)
        text: root.streaming ? root.streamText : "Buffering… " + session.bufferPercent + "%"
    }

    // Error banner
    Rectangle {
        anchors { top: parent.top; horizontalCenter: parent.horizontalCenter; topMargin: Theme.s(16) }
        visible: root.errorText !== ""
        width: Math.min(parent.width - Theme.s(32), errorLabel.implicitWidth + Theme.s(32))
        height: errorLabel.implicitHeight + Theme.s(20)
        radius: Theme.s(8)
        color: "#cc3b2a2a"
        border.color: "#e06c5a"
        Text {
            textFormat: Text.PlainText
            id: errorLabel
            anchors.centerIn: parent
            width: Math.min(implicitWidth, root.width - Theme.s(64))
            wrapMode: Text.WordWrap
            text: root.errorText
            color: Theme.text
            font.pixelSize: Theme.s(14)
        }
    }

    // Over the video only: the pages hide it, and it comes back with the video.
    StatsOverlay {
        anchors { top: parent.top; left: parent.left; margins: Theme.s(12) }
        visible: root.statsVisible && !root.pagesVisible
        streaming: root.streaming
    }

    // Keyboard help replaces the playback settings panel and stays centered.
    ShortcutsOverlay {
        objectName: "shortcutsSheet"
        anchors.centerIn: parent
        anchors.verticalCenterOffset: -Theme.s(20)
        visible: controlBar.openPanel === "shortcuts" && !root.pagesVisible
        onCloseRequested: { controlBar.closePanel(); inputLayer.forceActiveFocus() }
    }

    // --- Back and Close, top right ---------------------------------------------

    // Back shows the pages (the video keeps its place to come back to);
    // Close stops the video and lets go of it (Q does the same).
    Rectangle {
        id: corner
        objectName: "playerCorner"
        anchors { top: parent.top; right: parent.right; topMargin: Theme.s(16); rightMargin: Theme.s(16) }
        // Also while a stream is still opening ("Looking for peers…"), when
        // there is no media yet: that is when a way out matters most.
        readonly property bool opening: !session.hasMedia && (session.loading || root.streaming)
        visible: (session.hasMedia || opening) && !root.pagesVisible
                 && !root.phoneLayout   // a phone has its own top row
        opacity: root.controlsVisible || opening ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        width: cornerRow.implicitWidth + Theme.s(8)
        height: cornerRow.implicitHeight + Theme.s(8)
        radius: height / 2
        color: Qt.rgba(Theme.pPanel.r, Theme.pPanel.g, Theme.pPanel.b, 0.86)
        border.color: Qt.rgba(Theme.pText.r, Theme.pText.g, Theme.pText.b, 0.14)
        HoverHandler { id: cornerHover }
        MouseArea { anchors.fill: parent; enabled: root.controlsVisible || corner.opening }
        Row {
            id: cornerRow
            anchors.centerIn: parent
            spacing: Theme.s(2)
            IconButton {
                onPlayer: true
                objectName: "backToPages"
                enabled: root.controlsVisible || corner.opening
                iconName: "arrowLeft"
                tip: "Main Menu (B)"
                onClicked: { controlBar.closePanel(); root.toggleBrowse() }
            }
            IconButton {
                onPlayer: true
                objectName: "closeVideo"
                enabled: root.controlsVisible || corner.opening
                iconName: "close"
                tip: "Close Video (Q)"
                onClicked: { controlBar.closePanel(); session.stop() }
            }
        }
    }

    // --- A phone: the double tap's mark, and big buttons in the middle ---------

    // While pinching: only the name of what letting go picks.
    Rectangle {
        objectName: "pinchCue"
        visible: pinch.active && pinch.zone !== 0
        anchors { horizontalCenter: parent.horizontalCenter; top: parent.top; topMargin: root.safeTop + Theme.s(18) }
        width: pinchText.implicitWidth + Theme.s(32); height: Theme.s(36); radius: height / 2
        color: Qt.rgba(Theme.pPanel.r, Theme.pPanel.g, Theme.pPanel.b, 0.92)
        Text {
            id: pinchText
            anchors.centerIn: parent
            textFormat: Text.PlainText
            text: pinch.zone > 0 ? "Crop to screen" : "Original"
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
                  leftMargin: root.safeLeft + Theme.s(8); rightMargin: root.safeRight + Theme.s(8); topMargin: root.safeTop + Theme.s(8) }
        height: Theme.s(52)
        // Also while a stream is still opening: Back and X only, in the same
        // place (Tomer, 2026-12-09: the desktop's corner pill sat under the
        // status bar there).
        readonly property bool opening: root.phoneLayout && corner.opening && !root.pagesVisible
        visible: (root.phonePlaying || opening) && opacity > 0 && controlBar.openPanel === ""
        opacity: opening || (root.controlsVisible && !root.tapSeeking) ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        component TopButton: IconButton {
            onPlayer: true
            width: Theme.s(48); height: Theme.s(48)
            iconSize: Theme.s(24)
            enabled: root.controlsVisible || phoneTopBar.opening
            scale: down ? 0.88 : 1
            Behavior on scale { NumberAnimation { duration: 90 } }
            onPressed: root.buzz("press")
        }
        TopButton {
            id: phoneBack
            objectName: "phoneBack"
            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
            iconName: "arrowLeft"
            tip: "Back to the library (pauses)"
            onClicked: { controlBar.closePanel(); root.toggleBrowse() }
        }
        TopButton {
            id: phoneClose
            objectName: "phoneClose"
            anchors { left: phoneBack.right; verticalCenter: parent.verticalCenter }
            iconName: "close"
            tip: "Close the video"
            onClicked: { controlBar.closePanel(); session.stop() }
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
            TopButton { objectName: "phoneCaptions"; iconName: "captions"; tip: "Audio and subtitles"; onClicked: controlBar.togglePanel("tracks") }
            TopButton { objectName: "phoneSettingsButton"; iconName: "gear"; tip: "Playback settings"; onClicked: controlBar.togglePanel("settings") }
            TopButton {
                objectName: "rotateButton"
                iconName: root.playWay === "auto" ? "rotate" : "lock"
                active: root.playWay !== "auto"
                tip: root.playWay === "auto" ? "Lock the way it is" : "Turn with the phone"
                onClicked: { controlBar.closePanel(); root.toggleRotationLock() }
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
        visible: root.phonePlaying && opacity > 0 && controlBar.openPanel === ""
        opacity: root.controlsVisible || root.tapSeeking ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }
        spacing: Theme.s(56)
        component BigButton: IconButton {
            onPlayer: true
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.s(64); height: Theme.s(64)
            iconSize: Theme.s(38)
            enabled: root.controlsVisible || root.tapSeeking
            // One even disc on each (a touch can leave a button "hovered").
            background: Rectangle { radius: width / 2; color: "#73000000" }
            scale: down ? 0.9 : 1
            Behavior on scale { NumberAnimation { duration: 90 } }
            Behavior on opacity { NumberAnimation { duration: 150 } }
            onPressed: root.buzz("press")
        }
        component SkipButton: BigButton {
            id: skip
            property int side: 1
            iconName: side < 0 ? "back10" : "forward10"
            tip: side < 0 ? "Back 10 seconds" : "Forward 10 seconds"
            opacity: root.tapSeeking && root.tapSide !== side ? 0 : 1
            // The seconds so far, upright while the button turns.
            Text {
                objectName: skip.side > 0 ? "tapTotal" : "tapTotalBack"
                visible: root.tapSide === skip.side
                anchors.centerIn: parent
                anchors.verticalCenterOffset: Theme.s(1)
                rotation: -skip.rotation
                textFormat: Text.PlainText
                text: root.tapTotal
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
            onClicked: { root.seekTap(side, Qt.point(x, y)); root.showControls() }
        }
        SkipButton { id: backSkip; side: -1 }
        BigButton {
            objectName: "phonePlayPause"
            width: Theme.s(80); height: Theme.s(80)
            iconSize: Theme.s(40)
            enabled: root.controlsVisible && !root.tapSeeking
            opacity: root.tapSeeking ? 0 : 1
            iconName: session.paused || session.state === Playback.Ended ? "play" : "pause"
            tip: session.paused || session.state === Playback.Ended ? "Play" : "Pause"
            onClicked: { session.togglePause(); root.showControls() }
        }
        SkipButton { id: forwardSkip; side: 1 }
    }

    // --- Controls bar ---------------------------------------------------------

    ControlBar {
        id: controlBar
        objectName: "controlBar"
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom
                  leftMargin: root.safeLeft; rightMargin: root.safeRight; bottomMargin: root.safeBottom }
        bleedLeft: root.safeLeft
        bleedRight: root.safeRight
        bleedBottom: root.safeBottom
        onTouched: kind => root.buzz(kind)
        // The pages have their own way back to the video. Faded out it leaves
        // the scene too: its time and seek bar follow the position, and a
        // change to an item still in the scene asks for a new window frame
        // even at opacity 0 (docs/PERFORMANCE.md, 7 December 2026).
        visible: session.hasMedia && !root.pagesVisible && (opacity > 0 || openPanel !== "")
        shown: root.controlsVisible && !root.tapSeeking
        fullScreen: root.visibility === Window.FullScreen
        statsShown: root.statsVisible
        jumpCue: root.jumpText
        onCueShown: root.showControls()
        onStatsRequested: root.statsVisible = !root.statsVisible
        onSubtitleFileRequested: subtitleDialog.open()
        onAudioFileRequested: audioDialog.open()
        onSettingsRequested: root.toggleSettings()
        onFullScreenRequested: root.toggleFullscreen()
        onEpisodesRequested: root.toggleEpisodes()
        phone: root.phoneLayout
        onRotateRequested: root.toggleRotationLock()
        onOpenPanelChanged: if (openPanel !== "") root.episodesVisible = false
    }

    // --- First run: what may be contacted -----------------------------------

    PrivacyScreen {
        id: privacyScreen
        anchors { fill: parent; leftMargin: root.safeLeft; rightMargin: root.safeRight; topMargin: root.safeTop; bottomMargin: root.safeBottom }
        visible: !preferences.privacyChosen
        onVisibleChanged: if (visible) forceActiveFocus(); else if (root.pagesVisible) pagesView.focusPage(); else inputLayer.forceActiveFocus()
        Component.onCompleted: if (visible) forceActiveFocus()
    }
}
