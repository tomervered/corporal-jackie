import QtQuick
import QtQuick.Window
import CorporalJackie.Player   // VideoSurface, Session and the Playback enums, from C++
import "Format.js" as Format
import "Notices.js" as Notices

// The main window. It binds only to `session` (the Playback Session) and never
// to the player behind it, so a Cast target can replace it later.
Window {
    id: root
    // Hebrew reads from the right: the pages, the pop-ups and the sheets are
    // turned. What is over the video is not (each turns it off for itself):
    // time runs to the right on every player's bar.
    LayoutMirroring.enabled: Theme.rtl
    LayoutMirroring.childrenInherit: true
    Binding { target: Theme; property: "rtl"; value: languages.rightToLeft }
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
    // The gamepad and remote, and Android's screen; the tests have neither.
    readonly property var pad: typeof input !== "undefined" ? input : null
    // Android: the video's own layer under this window (docs/NATIVE_VIDEO.md).
    readonly property var videoLayer: typeof androidVideo !== "undefined" ? androidVideo : null
    flags: Qt.Window | (videoLayer !== null ? Qt.WindowStaysOnTopHint : 0)
    // A TV's file window (FileList); the tests have none.
    readonly property var files: typeof fileList !== "undefined" ? fileList : null
    readonly property var phoneScreen: typeof deviceScreen !== "undefined" ? deviceScreen : null
    Component.onCompleted: {
        // Gamepads, TV remotes and focus mode (docs/CONTROLLERS.md).
        pad?.attach(root)
        if (onAndroid) {
            Theme.device = phoneScreen
            showMaximized()
            settleScale()
            return
        }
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
    // An Android TV: the pages get tabs at the top (the Gallery look picked
    // 2026-12-13) and the TV size. A PC on a TV keeps its side bar (Tomer:
    // the desktop's side bar never turns into tabs). Tests set it.
    readonly property bool tvDevice: pad !== null && pad.tvDevice
    property bool tvLayout: tvDevice && !phoneLayout
    Binding { target: Theme; property: "tenFoot"; value: root.tvLayout }
    readonly property bool light: typeof lightVersion !== "undefined" && lightVersion
    Binding { target: Theme; property: "lightVersion"; value: root.light }
    Binding { target: Theme; property: "animations"; value: !root.light && (!root.tvDevice || preferences.tvAnimations) }
    Binding { target: Theme; property: "posterEffects"; value: !root.light && (!root.tvDevice || preferences.tvPosterEffects) }
    Binding { target: Theme; property: "upscaling"; value: !root.light && (!root.tvDevice || preferences.tvUpscaling) }
    Binding { target: Theme; property: "phone"; value: root.phoneLayout }
    Binding { target: Theme; property: "focusMode"; value: root.pad ? root.pad.focusMode : true }
    // A phone player: the system bars hide while a video shows, and the
    // picture turns with the phone ("auto"). The Rotate button goes round:
    // turns with the phone, fixed sideways, fixed upright (Tomer, 2026-12-13).
    readonly property bool phonePlaying: phoneLayout && session.hasMedia && !pagesVisible
    // Upright: the picture at the top, the controls under it (mock-up 13d).
    readonly property bool phoneUpright: phonePlaying && height > width
    property string playWay: "auto"
    function toggleRotationLock() {
        playWay = playWay === "auto" ? "landscape" : playWay === "landscape" ? "portrait" : "auto"
        osd(playWay === "auto" ? qsTr("Turns with the phone") : playWay === "landscape" ? qsTr("Fixed landscape") : qsTr("Fixed portrait"))
    }
    function applyPlayWay() {
        phoneScreen?.requestOrientation(phonePlaying ? playWay : "")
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
    color: root.pagesVisible && !session.hasMedia && !session.loading ? Theme.background
         : nativeVideo && !root.pagesVisible && (root.videoLayer === null || root.videoLayer.showing) ? "transparent"   // the video is in a window below (docs/NATIVE_VIDEO.md)
         : "black"

    // The look: Theme follows the saved choice, and Qt's own controls (menus,
    // tooltips, scroll bars, dialogs' parts) take their colours from it.
    Binding {
        target: Theme
        property: "selection"
        value: ({ mode: preferences.colorMode, edits: preferences.colorEdits })
    }
    Binding { target: Theme; property: "playerHalo"; value: preferences.playerHalo }
    Binding { target: Theme; property: "vibrate"; value: preferences.vibration }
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
        || (preferences.interfaceSize === "auto" && (screenInches >= 45 || tvDevice))
    // An Android TV reports a 1080p screen as 960 x 540 (density 2): the
    // 1280 x 720 page is shrunk to 0.75 to fit, not cut off at 0.85.
    readonly property real tvScale:
        Math.max(tvDevice ? 0.5 : 0.85, Math.min(3, Math.round(Math.min(width / 1280, height / 720) * 20) / 20))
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

    title: (session.hasMedia || session.loading) && session.title !== "" ? session.title + " - Corporal Jackie" : qsTr("Corporal Jackie")

    property bool controlsVisible: true
    // A TV remote's left and right are jumping the time (see onAction).
    property bool remoteJumping: false
    onControlsVisibleChanged: if (!controlsVisible) remoteJumping = false
    property bool statsVisible: false
    property bool browseVisible: false
    // The pages fill the window when nothing plays, and cover the video on B.
    readonly property bool pagesVisible: browseVisible || settingsVisible || (!session.hasMedia && !session.loading)
    property bool settingsVisible: false
    // The Episodes card is one of the bar's cards (ControlBar.qml).
    // The bar, the phone controls and the first-run screen are made on
    // demand (Loaders at the end of this file); null until then.
    readonly property Item controlBar: controlBarLoader.item ? controlBarLoader.item.bar : null
    readonly property Item phonePlayer: phonePlayerLoader.item ? phonePlayerLoader.item.phone : null
    readonly property Item privacyScreen: privacyLoader.item ? privacyLoader.item.screen : null
    readonly property string barPanel: controlBar ? controlBar.openPanel : ""
    // True once the window's first frame is up: what is not needed to show
    // it is made then (the controls bar).
    property bool warm: false
    // What a TV seldom or never opens (the link window, the list of
    // keyboard shortcuts) is made there when it is asked for.
    readonly property bool warmExtras: warm && !tvDevice
    onFrameSwapped: if (!warm) Qt.callLater(() => { root.warm = true })
    readonly property bool episodesVisible: barPanel === "episodes"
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
        const peers = qsTr("%n peer(s)", "", session.streamPeers)
        switch (session.streamPhase) {
        case Playback.FindingPeers: return qsTr("Looking for peers…")
        case Playback.FetchingMetadata: return qsTr("Getting the file list from %1…").arg(peers)
        case Playback.Stalled:
            return session.streamPeers === 0 ? qsTr("Waiting for peers… still trying")
                 : qsTr("Waiting for the next part… %1 connected, %2").arg(peers).arg(Format.rate(session.streamRate))
        case Playback.Buffering:
            return qsTr("Buffering %1%").arg(session.streamPercent) + " · " + peers + " · " + Format.rate(session.streamRate)
        default:
            return qsTr("Buffering %1%").arg(session.bufferPercent) + " · " + peers + " · " + Format.rate(session.streamRate)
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
        // Nothing plays unseen on Android (Tomer, 2026-12-07 and 2026-12-25).
        else if (root.onAndroid) session.pause()
    }

    // The remote's Back out of the player. On a TV the video is over: it went
    // on playing under the pages, and Back there led into it again, so there
    // was no way out of a movie (Tomer, 2026-12-25). Continue watching has the
    // place it stopped at.
    function leavePlayer() {
        if (root.tvDevice && (session.hasMedia || session.loading)) session.stop()
        else root.toggleBrowse()
    }

    // Settings is a page: over a video it shows the pages, and closing it
    // goes back to where it was opened from.
    function toggleSettings() {
        root.settingsVisible = !root.settingsVisible
        if (root.pagesVisible) pagesView.focusPage()
        else inputLayer.forceActiveFocus()
    }

    function toggleEpisodes() {
        if (browser.playingEpisodes.length === 0) { if (root.episodesVisible) controlBar?.closePanel(); return }
        if (!root.episodesVisible) { root.browseVisible = false; root.showControls() }
        controlBar?.togglePanel("episodes")
        if (!root.episodesVisible) inputLayer.forceActiveFocus()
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
        if (!session.capabilities.includes("Crop")) return
        session.setScreenFit(fill ? "crop" : "")
        osd(fill ? qsTr("Crop to screen") : qsTr("Original"))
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
        if (phonePlaying) phonePlayer?.turnSkip(side)
        Theme.buzz("tick")
    }
    property int tapSide: 0   // the side of the last double tap: -1 left, 1 right
    // A phone, Netflix style: while double taps seek, only the skip mark
    // shows; the rest of the controls step aside and come back as they were.
    readonly property bool tapSeeking: phonePlaying && tapSide !== 0
    // For PhonePlayer.qml: a stream still opening, and the pinch.
    readonly property bool streamOpening: corner.opening
    readonly property var pinchHandler: pinch
    Timer { id: tapCueTimer; interval: 800; onTriggered: { root.tapSide = 0; root.tapTotal = 0 } }

    // The next-episode card: the last 30 seconds of an episode that has a
    // next one (and once it has ended), until dismissed. Not over the
    // pages or the Episodes sheet.
    property bool upNextDismissed: false
    readonly property var nextEpisode: controlBar && controlBar.hasNextEpisode ? browser.playingEpisodes[controlBar.episodeIndex + 1] : null
    readonly property bool upNextShown: nextEpisode !== null && !upNextDismissed && session.hasMedia
        && session.duration > 60 && (session.duration - session.position <= 30 || session.state === Playback.Ended)
        && !root.browseVisible && !root.episodesVisible
    // Watch now (or the countdown): the next episode's ways to play, in the
    // Episodes sheet; the same release plays from there when it turns up.
    function playNextEpisode() {
        if (!controlBar || !controlBar.hasNextEpisode) return
        root.upNextDismissed = true
        browser.followBinge()
        root.showControls()
        controlBar.openNextEpisode()
    }

    function showControls() {
        root.controlsVisible = true
        hideTimer.restart()
    }

    // --- Session events ---------------------------------------------------

    readonly property var errorWords: ({
        [Playback.UnsupportedFile]: qsTr("This file isn't a video or audio format the player understands."),
        [Playback.LoadFailed]: qsTr("The file couldn't be opened. It may have moved, or it may be damaged."),
        [Playback.TargetUnavailable]: qsTr("The playback device stopped responding."),
        [Playback.NoPeers]: qsTr("Nobody sharing this torrent was found. Try again later, or pick another source."),
        [Playback.StreamFailed]: qsTr("The torrent stopped with an error (a full disk, maybe). The log has details."),
        [Playback.TorrentsOff]: Notices.torrentsOff(),
        [Playback.TooHeavy]: qsTr("This device has no chip for this 4K format. Pick another version: HEVC (H.265) 4K, or 1080p.")
    })

    Connections {
        target: session
        function onErrorOccurred(error, message) {
            root.errorText = root.errorWords[error]
                || qsTr("Something went wrong inside the player (%1). The log has details.").arg(message)
            errorTimer.restart()
        }
        function onStateChanged() {
            // A trailer's end goes back to the page it was opened from.
            if (session.state === Playback.Ended && browser.trailerPlaying) { Qt.callLater(session.stop); return }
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
        function onScreenshotSaved(path) { root.osd(qsTr("Screenshot saved to Pictures › Corporal Jackie")) }
        function onSourceChanged() { root.upNextDismissed = false }
        function onFullScreenChanged() {
            if ((root.visibility === Window.FullScreen) !== session.fullScreen)
                root.visibility = session.fullScreen ? Window.FullScreen : root.windowedVisibility
        }
        // mpv's I key: mpv's own stats need a script, so the app shows its own.
        // B: the pages (Main Menu), as the corner's Back button does.
        function onAppActionRequested(action) {
            if (action === "stats") root.statsVisible = !root.statsVisible
            else if (action === "browse") { controlBar?.closePanel(); root.toggleBrowse() }
        }
    }

    Timer { id: errorTimer; interval: 8000; onTriggered: root.errorText = "" }
    Timer { id: jumpTimer; interval: 1200; onTriggered: root.jumpText = "" }
    Timer { id: osdTimer; interval: 1600; onTriggered: root.osdText = "" }
    Timer {
        id: hideTimer
        interval: 2500
        onTriggered: if (session.hasMedia && !session.paused && !controlBar?.inUse && !cornerHover.hovered && !root.episodesVisible) root.controlsVisible = false
    }

    // Android: leaving the app (home, another app, the screen off) pauses
    // the video; it does not play on unseen (Tomer, 2026-12-07).
    Connections {
        target: Qt.application
        enabled: root.onAndroid
        function onStateChanged() { root.pauseUnseen() }
    }
    // A video that was still opening then starts later, unseen.
    Connections {
        target: session
        enabled: root.onAndroid
        function onStateChanged() { root.pauseUnseen() }
    }
    function pauseUnseen() {
        if ((Qt.application.state === Qt.ApplicationHidden || Qt.application.state === Qt.ApplicationSuspended)
                && session.hasMedia && !session.paused)
            session.pause()
    }

    // --- Video --------------------------------------------------------------

    // A phone held upright: the app's own dark colour around the strip.
    Rectangle {
        anchors.fill: parent
        visible: root.phoneUpright
        color: Theme.pCanvas
    }
    VideoSurface {
        id: videoSurface
        objectName: "videoSurface"
        // Keep the render bridge alive after playback, but release the
        // window-sized framebuffer while browsing with no video loaded.
        // A phone held upright: a 16:9 strip under the top row (mock-up 13d).
        y: root.phoneUpright ? (phonePlayer?.uprightVideoTop ?? 0) : 0
        width: session.loading || session.hasMedia ? root.width : 1
        height: !(session.loading || session.hasMedia) ? 1
              : root.phoneUpright ? Math.round(root.width * 9 / 16) : root.height
        covered: root.pagesVisible
        visible: !nativeVideo   // mpv draws in its own window instead
        playbackSession: session  // not "session:", which would bind to itself
        // A phone's pinch: the picture follows the fingers until they let go.
        scale: pinch.active ? Math.max(0.85, Math.min(1.35, pinch.activeScale)) : 1
        Behavior on scale { enabled: Theme.animations && !pinch.active; NumberAnimation { duration: 150 } }
    }
    // The decoder draws straight to the video's layer there, so the app
    // draws the black round the picture and the subtitles on it.
    Loader {
        anchors.fill: parent
        active: root.videoLayer !== null
        Binding {
            when: root.videoLayer !== null
            target: root.videoLayer
            property: "area"
            value: Qt.rect(videoSurface.x + videoSurface.width * (1 - videoSurface.scale) / 2,
                           videoSurface.y + videoSurface.height * (1 - videoSurface.scale) / 2,
                           videoSurface.width * videoSurface.scale, videoSurface.height * videoSurface.scale)
        }
        visible: active && root.videoLayer.showing && !root.pagesVisible
        sourceComponent: Item {
            readonly property rect picture: root.videoLayer.picture
            Rectangle { color: "black"; width: parent.width; height: Math.max(0, parent.picture.y) }
            Rectangle { color: "black"; width: parent.width; y: parent.picture.y + parent.picture.height; height: Math.max(0, parent.height - y) }
            Rectangle { color: "black"; height: parent.height; width: Math.max(0, parent.picture.x) }
            Rectangle { color: "black"; height: parent.height; x: parent.picture.x + parent.picture.width; width: Math.max(0, parent.width - x) }
            SubtitleLine {
                picture: parent.picture
                text: root.videoLayer.subtitle
            }
        }
    }
    // A phone: the picture dims while the controls show, so they read on
    // any picture (the desktop's bar has its own fade instead).
    Rectangle {
        anchors.fill: parent
        color: "black"
        visible: root.phonePlaying
        opacity: root.controlsVisible && !root.tapSeeking ? 0.4 : 0
        Behavior on opacity { enabled: Theme.animations; NumberAnimation { duration: 200 } }
    }

    FilePicker {
        id: openDialog
        title: qsTr("Open a video")
        nameFilters: [qsTr("Videos (*.mkv *.mp4 *.m4v *.avi *.mov *.webm *.ts *.m2ts *.wmv *.flv)"), qsTr("All files (*)")]
        onAccepted: session.open(selected)
    }

    Loader {
        id: linkPopupLoader
        anchors.fill: parent
        active: root.warmExtras
        function open() { active = true; item.popup.open() }
        sourceComponent: Item {
            readonly property var popup: linkPopup
            LinkPopup {
                id: linkPopup
                objectName: "linkPopup"
                anchors.centerIn: parent
                width: Math.min(Theme.s(600), root.width - Theme.s(48))
                onOpenRequested: text => { if (root.openText(text)) linkPopup.close() }
                onClosed: inputLayer.forceActiveFocus()
            }
        }
    }

    FilePicker {
        id: audioDialog
        title: qsTr("Load an audio track")
        nameFilters: [qsTr("Audio (*.mka *.m4a *.aac *.ac3 *.eac3 *.dts *.flac *.mp3 *.ogg *.opus *.wav)"), qsTr("All files (*)")]
        onAccepted: session.addExternalAudio(selected)
    }

    FilePicker {
        id: subtitleDialog
        title: qsTr("Load a subtitle file")
        nameFilters: [qsTr("Subtitles (*.srt *.ass *.ssa *.vtt *.sub *.sup)"), qsTr("All files (*)")]
        onAccepted: session.addExternalSubtitle(selected)
    }

    Loader {
        id: fileListLoader
        anchors.fill: parent
        active: (root.files?.open ?? false) || item !== null
        sourceComponent: Item {
            readonly property var popup: fileListPopup
            FileListPopup {
                id: fileListPopup
                objectName: "fileListPopup"
                files: root.files
                anchors.centerIn: parent
                width: Math.min(root.width - Theme.s(80), Theme.s(760))
                height: Math.min(root.height - Theme.s(80), Theme.s(620))
                visible: root.files !== null && root.files.open
            }
        }
    }

    // Playing on a Cast device: where it plays, in the video's place.
    CastOverlay {
        objectName: "castOverlay"
        anchors.fill: parent
        api: typeof cast !== "undefined" ? cast : null
        visible: !!api && api.active && !root.pagesVisible
    }
    Connections {
        target: typeof cast !== "undefined" ? cast : null
        function onNotice(message, isError) { if (isError) { root.errorText = message; errorTimer.restart() } else root.osd(message) }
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
            // The next-episode card: Enter plays it, Esc puts it away.
            if (root.upNextShown && root.barPanel === "" && event.modifiers === Qt.NoModifier
                && (event.key === Qt.Key_Return || event.key === Qt.Key_Enter || event.key === Qt.Key_Escape)) {
                if (event.key === Qt.Key_Escape) { root.upNextDismissed = true; inputLayer.escapeHandled = true }
                else root.playNextEpisode()
                return
            }
            // Esc closes the open panel before it leaves full screen.
            if (event.key === Qt.Key_Escape) {
                inputLayer.escapeHandled = root.barPanel !== "" || session.fullScreen
                if (root.barPanel !== "") controlBar?.closePanel()
                else if (session.fullScreen) session.fullScreen = false
                if (inputLayer.escapeHandled) return
            }
            // mpv's own screenshot keys, when the Misc switch has them off.
            if (!preferences.screenshots && event.key === Qt.Key_S)
                return
            if (event.modifiers === Qt.NoModifier && session.hasMedia) {
                // A: Original, Crop to screen, Fit to screen in turn, kept
                // for the next video.
                if (event.key === Qt.Key_A && session.capabilities.includes("Crop")) {
                    session.cycleScreenFit()
                    root.osd(Format.screenFitLabel(session.screenFit))
                    return
                }
                // Space: a tap pauses, a hold plays at 2x until let go.
                if (event.key === Qt.Key_Space) {
                    spaceHold.restart()
                    return
                }
            }
            session.keyEvent(event.key, event.modifiers, event.text, true)
        }
        Keys.onReleased: event => {
            event.accepted = true
            if (event.isAutoRepeat) return
            if (event.key === Qt.Key_Escape && inputLayer.escapeHandled) {
                inputLayer.escapeHandled = false
                return
            }
            if (event.key === Qt.Key_Space && (spaceHold.running || spaceHold.holding)) {
                spaceHold.letGo(true)
                return
            }
            session.keyEvent(event.key, event.modifiers, event.text, false)
        }
        // A key held while a panel opens is never released here: stop mpv
        // repeating it, and end a held Space's 2x.
        onActiveFocusChanged: if (!activeFocus) { session.keyEvent(0, 0, "", false); spaceHold.letGo(false) }

        // Space held past 0.3 s plays at 2x while held, like Stremio; let go,
        // the speed before comes back. A paused video just plays.
        Timer {
            id: spaceHold
            interval: 300
            property bool holding: false
            property real speedBefore: 1
            onTriggered: {
                if (session.paused || session.state === Playback.Ended) {
                    session.togglePause()
                    return
                }
                holding = true
                speedBefore = session.speed
                session.speed = 2
            }
            // tapped: the key came up (a short press pauses); otherwise focus
            // left and only the 2x ends.
            function letGo(tapped) {
                if (running) {
                    stop()
                    if (tapped) session.togglePause()
                } else if (holding) {
                    holding = false
                    session.speed = speedBefore
                }
            }
        }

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
                if (root.barPanel !== "") controlBar?.closePanel()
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
                if (root.barPanel !== "") controlBar?.closePanel()
                else if (root.controlsVisible) root.controlsVisible = false
                else root.showControls()
            }
            onTapped: eventPoint => {
                if (tapCount < 2 || !session.hasMedia || root.barPanel !== "") return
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
                if (z !== zone) { zone = z; if (z !== 0) Theme.buzz("tick") }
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
        text: root.streaming ? root.streamText : qsTr("Opening…")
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
            width: Theme.rtl ? root.safeRight : root.safeLeft   // beside the side bar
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
        tv: root.tvLayout
        onCloseRequested: { root.browseVisible = false; root.settingsVisible = false; inputLayer.forceActiveFocus() }
        onSettingsRequested: root.toggleSettings()
        onOpenFileRequested: openDialog.open()
        onOpenLinkRequested: linkPopupLoader.open()
        onLeaveRequested: root.phoneScreen?.leaveApp()
        onMessage: (text, isError) => { if (isError) { root.errorText = text; errorTimer.restart() } else root.osd(text) }
    }

    // --- Gamepad and remote (docs/CONTROLLERS.md) ----------------------------------
    //
    // InputRouter turns the pad's D-pad, A and B into keys for the pages
    // (and moves the focus to the nearest control when a list ends); the
    // rest arrives here as actions. In the player every button is an action.
    Binding {
        when: root.pad !== null
        target: root.pad
        property: "context"
        value: root.pagesVisible || root.files?.open ? "browse" : "player"
    }
    Binding {
        when: root.pad !== null
        target: root.pad
        property: "focusRoot"
        value: (root.files?.open ? fileListLoader.item?.popup.contentItem : null) ?? pagesView
    }
    Connections {
        target: root.pad
        function onAction(name, repeat) {
            // The first-run screen covers everything: Start continues
            // (mock-up start-1), the page actions wait for the answer.
            if (privacyScreen?.visible) {
                if (name === "menu") privacyScreen?.accept()
                return
            }
            switch (name) {
            // The pages.
            case "nextPage": pagesView.cyclePage(1); break
            case "prevPage": pagesView.cyclePage(-1); break
            case "pageDown": root.pad.pageMove(1); break
            case "pageUp": root.pad.pageMove(-1); break
            case "search": pagesView.focusSearch(); break
            // The player.
            case "playPause":
                root.remoteJumping = false
                // The next-episode card, with the bar hidden: A (OK) plays it.
                if (root.upNextShown && !root.controlsVisible) { root.playNextEpisode(); break }
                // A on the bar's ring presses that button; else pause or play.
                if (root.controlsVisible && controlBar?.padPress()) { root.showControls(); break }
                session.togglePause(); root.showControls(); break
            case "back":
                if (root.upNextShown && !root.controlsVisible) root.upNextDismissed = true
                else if (root.barPanel !== "") controlBar?.closePanel()
                else if (controlBar?.padItem && !root.tvDevice) controlBar?.padClear()
                else if (root.controlsVisible && session.hasMedia && !session.paused) { controlBar?.padClear(); root.controlsVisible = false }
                else root.leavePlayer()
                break
            // Held, the jumps get longer: 10 s, then 30 s a step.
            case "seekBack": session.seekRelative(repeat > 6 ? -30 : -10); break
            case "seekForward": session.seekRelative(repeat > 6 ? 30 : 10); break
            case "jumpBack": session.seekRelative(-60); break
            case "jumpForward": session.seekRelative(60); break
            case "prevChapter": session.previousChapter(); root.showControls(); break
            case "nextChapter": session.nextChapter(); root.showControls(); break
            case "audioSubtitles": root.showControls(); controlBar?.togglePanel("tracks"); break
            case "playerSettings": root.showControls(); controlBar?.togglePanel("settings"); break
            // A phone and a TV have no volume card: View steps the volume
            // button instead (muted, 100 %, 150 %).
            case "volume": root.showControls(); if (controlBar?.desktop) controlBar?.togglePanel("volume"); else controlBar?.cycleVolume(); break
            case "stats": root.statsVisible = !root.statsVisible; break
            // The right stick up and down: the volume, a step at a time, the
            // bar shown (Tomer, 2026-12-14).
            case "volumeUp":
            case "volumeDown":
                root.showControls()
                controlBar?.nudgeVolume(name === "volumeUp" ? 1 : -1)
                break
            // A TV remote's left and right: while the bar is hidden they jump
            // 10 s (held, 30 s a step); while it shows they move the ring.
            // A jump shows the bar (with the time jumped); the next presses
            // jump on until the bar hides again, or up, down or OK.
            case "remoteLeft":
            case "remoteRight":
                if (!root.controlsVisible || root.remoteJumping) {
                    root.remoteJumping = true
                    session.seekRelative((repeat > 6 ? 30 : 10) * (name === "remoteLeft" ? -1 : 1))
                    break
                }
                padWalk(name === "remoteLeft" ? "left" : "right")
                break
            // The D-pad and the left stick: the ring along the bar's buttons,
            // up to Back and Close, through an open panel's rows (or a
            // slider's steps). The first press shows the bar and the ring.
            case "barLeft": case "barRight": case "barUp": case "barDown":
                padWalk(name.slice(3).toLowerCase())
                break
            }
        }
        function padWalk(way) {
            root.remoteJumping = false
            const wasShown = root.controlsVisible
            root.showControls()
            if (!wasShown && !controlBar?.padItem) { controlBar?.padMove(way); return }
            if (!controlBar?.padSlide(way)) controlBar?.padMove(way)
        }
    }

    // A movie, a file or a link has no episodes.
    Connections {
        target: browser
        function onPlayingShowChanged() { if (browser.playingEpisodes.length === 0 && root.episodesVisible) controlBar?.closePanel() }
        // The next episode's release, found and played from the sheet.
        function onPlayStarted(title) { if (root.episodesVisible) controlBar?.closePanel() }
    }

    // --- Overlays ------------------------------------------------------------

    // Short messages, top centre. While Space is held: the 2x it plays at.
    Toast {
        objectName: "osdToast"
        anchors { top: parent.top; horizontalCenter: parent.horizontalCenter; topMargin: Theme.s(24) }
        visible: (root.osdText !== "" || spaceHold.holding) && root.errorText === ""
        text: spaceHold.holding ? Format.speedLabel(session.speed) : root.osdText
        fontSize: Theme.s(16)
    }
    UpNextCard {
        id: upNext
        LayoutMirroring.enabled: false; LayoutMirroring.childrenInherit: true
        // A phone's controls cover the middle of the picture: the card waits
        // until they hide (their own Next button is there meanwhile).
        visible: root.upNextShown && !(root.phoneLayout && root.controlsVisible)
        episode: root.nextEpisode
        countdown: preferences.autoNextEpisode
        // Over the bar when it shows, in the corner when it does not.
        anchors { right: parent.right; rightMargin: root.phoneLayout ? Theme.s(12) : Theme.s(24); bottom: parent.bottom
                  bottomMargin: root.controlsVisible && controlBar ? controlBar.height + Theme.s(24) : Theme.s(32) }
        onWatchNow: root.playNextEpisode()
        onDismissed: root.upNextDismissed = true
    }
    Connections {
        target: externalPlayer
        function onDone(message, isError) { if (isError) { root.errorText = message; errorTimer.restart() } else root.osd(message) }
    }
    // The speed, said for a moment when it changes (mpv's own [ and ] keys
    // too). The held Space shows its own.
    Connections {
        target: session
        function onSpeedChanged() { if (session.hasMedia && !spaceHold.holding) root.osd(Format.speedLabel(session.speed)) }
    }

    // What the upscaler is doing ("NVIDIA VSR on · 720p → 1440p"), top left:
    // for a few seconds each time that changes, and whenever the controls
    // show. Green: running; grey: idle or starting; amber: it could not run.
    Rectangle {
        id: upscalerBadge
        objectName: "upscalerBadge"
        LayoutMirroring.enabled: false; LayoutMirroring.childrenInherit: true
        anchors { top: parent.top; left: parent.left; margins: Theme.s(16) }
        // A phone: under the top row (Back, X and the title), clear of the
        // status bar and the cutout (Tomer, 2026-12-07: it sat on them).
        anchors.topMargin: root.phonePlaying ? (phonePlayer?.topRowBottom ?? 0) + Theme.s(4) : Theme.s(16)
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
                     : session.upscalerStatus.includes("→") ?   // 720p → 1440p: it is at work
                       "#40c060" : "#909090"
            }
            PlainText {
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
        anchors.horizontalCenter: parent.horizontalCenter
        // A phone sideways: above the round Play row, never under it;
        // upright: in the middle of the picture strip.
        y: root.phoneUpright ? (phonePlayer?.uprightVideoTop ?? 0) + (Math.round(root.width * 9 / 16) - height) / 2
           : root.phonePlaying ? (phonePlayer?.centerTop ?? 0) - height - Theme.s(14) : (parent.height - height) / 2
        visible: session.hasMedia
                 && (session.buffering || session.streamPhase === Playback.Stalled)
        text: root.streaming ? root.streamText : qsTr("Buffering… %1%").arg(session.bufferPercent)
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
        PlainText {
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
        LayoutMirroring.enabled: false; LayoutMirroring.childrenInherit: true
        anchors { top: parent.top; left: parent.left }
        // A phone: under the top row; a TV: in from the corner (mock-up 17).
        anchors.topMargin: root.phonePlaying ? (phonePlayer?.topRowBottom ?? 0) + Theme.s(8) : root.tvLayout ? Theme.s(40) : Theme.s(20)
        anchors.leftMargin: root.phonePlaying ? root.safeLeft + Theme.s(34) : root.tvLayout ? Theme.s(53) : Theme.s(20)
        visible: root.statsVisible && !root.pagesVisible
        onVisibleChanged: session.watchStats(visible)
        streaming: root.streaming
    }

    // Keyboard help replaces the playback settings panel and stays centered.
    // Made after the window's first frame (or at once when wanted).
    Loader {
        anchors.fill: parent
        active: root.warmExtras || root.barPanel === "shortcuts" || item !== null
        sourceComponent: Item {
            ShortcutsOverlay {
                objectName: "shortcutsSheet"
                anchors.centerIn: parent
                anchors.verticalCenterOffset: -Theme.s(20)
                visible: root.barPanel === "shortcuts" && !root.pagesVisible
                onCloseRequested: { controlBar?.closePanel(); inputLayer.forceActiveFocus() }
            }
        }
    }

    // --- Back and Close, top right ---------------------------------------------

    // Back shows the pages (the video keeps its place to come back to);
    // Close stops the video and lets go of it (Q does the same).
    Rectangle {
        id: corner
        objectName: "playerCorner"
        LayoutMirroring.enabled: false; LayoutMirroring.childrenInherit: true
        anchors { top: parent.top; right: parent.right }
        // Also while a stream is still opening ("Looking for peers…"), when
        // there is no media yet: that is when a way out matters most.
        readonly property bool opening: !session.hasMedia && (session.loading || root.streaming)
        visible: (session.hasMedia || opening) && !root.pagesVisible
                 && !root.phoneLayout   // a phone has its own top row
                 // A TV too: B leaves, but a remote without it, or a mouse,
                 // needs a way out (Tomer, 2026-12-15).
        opacity: root.controlsVisible || opening ? 1 : 0
        Behavior on opacity { enabled: Theme.animations; NumberAnimation { duration: 200 } }
        // A TV: X alone, a disc of the bar's kind, no pill around it
        // (Tomer, 2026-12-15: the desktop pill looked wrong there).
        anchors.topMargin: root.tvLayout ? Theme.s(28) : Theme.s(16)
        anchors.rightMargin: root.tvLayout ? Theme.s(40) : Theme.s(16)
        width: cornerRow.implicitWidth + (root.tvLayout ? 0 : Theme.s(8))
        height: cornerRow.implicitHeight + (root.tvLayout ? 0 : Theme.s(8))
        radius: height / 2
        color: root.tvLayout ? "transparent" : Theme.fade(Theme.pPanel, 0.86)
        border.width: root.tvLayout ? 0 : 1
        border.color: Theme.fade(Theme.pText, 0.14)
        HoverHandler { id: cornerHover }
        MouseArea { anchors.fill: parent; enabled: root.controlsVisible || corner.opening }
        // A TV's corner disc: dark like the bar's; under the remote's ring
        // it turns white with a dark icon and grows a little.
        component CornerButton: IconButton {
            id: cornerButton
            onPlayer: true
            readonly property bool tvButton: root.tvLayout
            readonly property bool ringed: tvButton && controlBar?.padItem === cornerButton && controlBar?.shown
            enabled: root.controlsVisible || corner.opening
            width: root.tvLayout ? Theme.s(46) : implicitWidth
            height: width
            iconSize: root.tvLayout ? Theme.s(21) : Theme.s(20)
            iconColor: ringed ? Theme.pCanvas : Theme.pText
            scale: ringed ? 1.08 : 1
            Behavior on scale { enabled: Theme.animations; NumberAnimation { duration: 110 } }
            background: Rectangle {
                radius: width / 2
                color: cornerButton.ringed ? Theme.pText
                     : root.tvLayout ? (cornerButton.hovered ? Theme.pDiscHover : Theme.pDisc)
                     : cornerButton.down ? Theme.pPressed : cornerButton.hovered ? Theme.pHover : "transparent"
            }
        }
        Row {
            id: cornerRow
            anchors.centerIn: parent
            spacing: root.tvLayout ? Theme.s(14) : Theme.s(2)
            CornerButton {
                id: backToPages
                objectName: "backToPages"
                // A TV: X alone (Tomer, 2026-12-15); the remote's Back key
                // still shows the pages.
                visible: !root.tvLayout
                iconName: "arrowLeft"
                tip: qsTr("Main Menu (B)")
                onClicked: { controlBar?.closePanel(); root.toggleBrowse() }
            }
            CornerButton {
                id: closeVideo
                objectName: "closeVideo"
                iconName: "close"
                tip: qsTr("Close Video (Q)")
                onClicked: { controlBar?.closePanel(); session.stop() }
            }
        }
    }

    // --- A phone's controls: top row, big buttons, pinch label ---------------

    // A phone's player controls, made only on a phone, after the bar they
    // open panels on.
    Loader {
        id: phonePlayerLoader
        LayoutMirroring.enabled: false; LayoutMirroring.childrenInherit: true
        anchors.fill: parent
        active: root.phoneLayout && root.controlBar !== null
        sourceComponent: Item {
            readonly property Item phone: phonePlayer
            PhonePlayer {
                id: phonePlayer
                player: root
                bar: controlBar
            }
        }
    }


    // --- Controls bar ---------------------------------------------------------

    // Made after the window's first frame, or at once when a video opens,
    // so the window shows sooner (the bar is the biggest piece of the
    // window and nothing plays at start). Its wrapper fills the window and
    // takes no input: the bar's anchors work as before.
    Loader {
        id: controlBarLoader
        LayoutMirroring.enabled: false; LayoutMirroring.childrenInherit: true
        anchors.fill: parent
        active: root.warm || session.hasMedia || session.loading
        asynchronous: !session.hasMedia && !session.loading
        sourceComponent: Item {
            readonly property Item bar: controlBar
            ControlBar {
                id: controlBar
                objectName: "controlBar"
                router: root.pad
                cornerButtons: root.phoneLayout ? (phonePlayer?.padButtons ?? []) : [backToPages, closeVideo]
                anchors { left: parent.left; right: parent.right; bottom: parent.bottom
                          leftMargin: root.safeLeft; rightMargin: root.safeRight
                          // Upright, the controls sit under the picture (mock-up 13d).
                          bottomMargin: root.phoneUpright ? Math.max(root.safeBottom, root.height - (phonePlayer?.uprightControlsBottom ?? 0)) : root.safeBottom }
                middleRoom: root.phoneUpright ? Theme.s(120) : 0
                bleedLeft: root.safeLeft
                bleedRight: root.safeRight
                bleedBottom: anchors.bottomMargin
                // Upright, a sheet rises to the picture's foot and leaves it showing.
                sheetTop: root.phoneUpright ? (phonePlayer?.uprightVideoTop ?? 0) + Math.round(root.width * 9 / 16) : 0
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
                phone: root.phoneLayout
                tv: root.tvLayout
                onOpenPanelChanged: if (openPanel !== "") { root.browseVisible = false; root.showControls() }
            }
        }
    }

    // --- First run: what may be contacted -----------------------------------

    // Made only while the question is open; once shown it stays until the
    // app closes, so its exit runs as before.
    Loader {
        id: privacyLoader
        anchors.fill: parent
        active: !preferences.privacyChosen || item !== null
        sourceComponent: Item {
            readonly property Item screen: privacyScreen
            PrivacyScreen {
                id: privacyScreen
                anchors { fill: parent; leftMargin: Theme.rtl ? root.safeRight : root.safeLeft; rightMargin: Theme.rtl ? root.safeLeft : root.safeRight; topMargin: root.safeTop; bottomMargin: root.safeBottom }
                visible: !preferences.privacyChosen
                onVisibleChanged: if (visible) forceActiveFocus(); else if (root.pagesVisible) pagesView.focusPage(); else inputLayer.forceActiveFocus()
                Component.onCompleted: if (visible) forceActiveFocus()
            }
        }
    }
}
