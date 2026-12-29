pragma Singleton
import QtQuick

// The app's colours, type sizes and spacing, in one place. Four looks:
// olive dark (the default), OLED black, bright and custom (the person's
// own palette, which can go to a file and come back). Each starts from four
// colours (accent, canvas, panel, text) that Settings > Appearance can
// change; the rest are mixed from those four. Main.qml supplies the saved
// selection as one value so a preset switch applies both parts together.
QtObject {
    id: theme

    property var selection: ({ mode: "dark", edits: {} })

    // Touch feedback, Android only: Main.qml hands over the device helper.
    // A short buzz, "press" or "tick", only on a real tap. Android plays it
    // only when the phone's own touch vibration is on, and our Settings ›
    // Misc › Vibration switch (`vibrate`, Tomer 2026-12-14) can turn it off.
    // Elsewhere `device` stays null and nothing happens.
    property var device: null
    property bool vibrate: true
    // The Android TV layout (Main.tvLayout): Settings rows show their value
    // as words and a focused row lights up, as the TV mock-ups (2026-12-13).
    property bool tenFoot: false
    // What a TV box has little power for (Tomer, 2026-12-25): gone from the
    // light version (LightVersion.h), switches in Settings, off at first, on
    // any other Android TV, on everywhere else. Main.qml sets them.
    property bool animations: true
    property bool posterEffects: true    // round corners, glow, light
    property bool upscaling: true   // the upscalers in the player and Settings
    property bool lightVersion: false
    // A TV: the player control under the remote's ring (ControlBar sets
    // it). Every player control lights up the same way there: white with
    // dark words or icon, as the bar's discs and PR B's pages (Tomer,
    // 2026-12-15: a ring in the cards, white on the bar, didn't match).
    property Item playerFocus: null
    // A phone's layout (Main.phoneLayout).
    property bool phone: false
    // The pages read from the right (Hebrew). LayoutMirroring turns anchors,
    // rows and lists; what places itself with x asks here.
    property bool rtl: false
    // The TV's and the phone's controls and rows are the mock-ups' size
    // (Gallery mock-ups 2026-12-13: their pills, fields and rows measure
    // the same in s() units on both).
    readonly property bool big: tenFoot || phone
    // The last input was a gamepad, a remote or arrow keys (input.focusMode,
    // Main.qml). A phone shows no focus marks on its lists otherwise: a
    // touch screen has no keyboard focus to show (phone mock-ups).
    property bool focusMode: true
    readonly property bool quietFocus: phone && !focusMode
    function buzz(kind) { if (device && vibrate) device.haptic(kind) }
    // Hover tooltips only where there is a mouse to hover: on Android a tap
    // leaves "hovered" on, and the tip stayed over the next page (Tomer,
    // 2026-12-14).
    readonly property bool tips: Qt.platform.os !== "android" && Qt.platform.os !== "ios"
    readonly property string mode: selection.mode

    readonly property var presets: ({
        dark:   { canvas: "#171b16", panel: "#20251e", text: "#eaeee5", accent: "#a0b583" },
        oled:   { canvas: "#000000", panel: "#000000", text: "#e1e6dc", accent: "#96ad78" },
        bright: { canvas: "#f7f8f3", panel: "#ffffff", text: "#222a20", accent: "#526b3d" },
        custom: { canvas: "#171b16", panel: "#20251e", text: "#eaeee5", accent: "#a0b583" }
    })
    // Color Palettes in Settings: [name, {canvas, panel, text, accent}, mode].
    // The first two are modes of their own; the rest set the Custom mode.
    readonly property var palettes: [
        [QT_TR_NOOP("Commando Jackie"), presets.dark, "dark"],
        [QT_TR_NOOP("OLED black"), { canvas: "#000000", panel: "#000000", text: "#e1e6dc", accent: "#96ad78" }, "oled"],
        [QT_TR_NOOP("Midnight"),  { canvas: "#11151d", panel: "#1a2030", text: "#e4e9f2", accent: "#7aa2f7" }, "custom"],
        [QT_TR_NOOP("Graphite"),  { canvas: "#161616", panel: "#212121", text: "#ececec", accent: "#b0b0b0" }, "custom"],
        [QT_TR_NOOP("Teal"),      { canvas: "#0e1b1b", panel: "#162627", text: "#e1f0ee", accent: "#52d2bf" }, "custom"],
        [QT_TR_NOOP("Plum"),      { canvas: "#1a1321", panel: "#251a2f", text: "#efe5f4", accent: "#c695e6" }, "custom"],
        [QT_TR_NOOP("Ember"),     { canvas: "#1c1411", panel: "#281c18", text: "#f3e8e1", accent: "#f58e4d" }, "custom"],
        [QT_TR_NOOP("Rose"),      { canvas: "#1d1317", panel: "#2a1c22", text: "#f5e6eb", accent: "#f082a3" }, "custom"],
        [QT_TR_NOOP("Paper"),     { canvas: "#f6f4ef", panel: "#ffffff", text: "#2a2723", accent: "#8a5a2b" }, "custom"],
        [QT_TR_NOOP("Sky"),       { canvas: "#f2f6fa", panel: "#ffffff", text: "#1f2a36", accent: "#2f6db3" }, "custom"],
        [QT_TR_NOOP("Mint"),      { canvas: "#f0f7f3", panel: "#ffffff", text: "#1e2d26", accent: "#2b8c68" }, "custom"],
        [QT_TR_NOOP("Blush"),     { canvas: "#fbf2f4", panel: "#ffffff", text: "#2d2226", accent: "#c0436a" }, "custom"]
    ]
    // The four colours of the current look, with the person's changes.
    function base(key) {
        const selected = selection
        const own = (selected.edits || {})[selected.mode] || {}
        if (selected.mode === "oled" && (key === "canvas" || key === "panel")) return "#000000"
        return own[key] || (presets[selected.mode] || presets.dark)[key]
    }
    // `amount` of a, the rest b.
    // A colour seen through.
    function fade(c, opacity) { return Qt.rgba(c.r, c.g, c.b, opacity) }
    function mix(a, b, amount) {
        return Qt.rgba(a.r * amount + b.r * (1 - amount), a.g * amount + b.g * (1 - amount),
                       a.b * amount + b.b * (1 - amount), 1)
    }

    // Light looks get darker error text. Custom is light when its background is.
    readonly property bool light: mode === "bright"
        || (mode === "custom" && 0.2126 * canvas.r + 0.7152 * canvas.g + 0.0722 * canvas.b > 0.5)
    readonly property color canvas: base("canvas")
    readonly property color panel: base("panel")
    readonly property color text: base("text")
    readonly property color accent: base("accent")
    // Black or white, whichever reads better on the accent. (Not named
    // "onAccent": QML takes on<Name> for a handler of a change of <name>.)
    readonly property real accentLuminance: 0.2126 * Math.pow((accent.r + 0.055) / 1.055, 2.4)
                                          + 0.7152 * Math.pow((accent.g + 0.055) / 1.055, 2.4)
                                          + 0.0722 * Math.pow((accent.b + 0.055) / 1.055, 2.4)
    readonly property color accentText: accentLuminance > 0.179 ? "#000000" : "#ffffff"
    // The accent for words and thin icons: the accent itself when it reads
    // against the panel (contrast 4.5), else pulled toward the text colour.
    function luminanceOf(c) {
        return 0.2126 * Math.pow((c.r + 0.055) / 1.055, 2.4) + 0.7152 * Math.pow((c.g + 0.055) / 1.055, 2.4)
             + 0.0722 * Math.pow((c.b + 0.055) / 1.055, 2.4)
    }
    readonly property real accentContrast: (Math.max(accentLuminance, luminanceOf(panel)) + 0.05)
                                         / (Math.min(accentLuminance, luminanceOf(panel)) + 0.05)
    readonly property color link: accentContrast >= 4.5 ? accent : mix(text, accent, 0.7)
    readonly property color line: mix(text, panel, 0.41)
    readonly property color muted: mix(text, panel, 0.78)
    readonly property color faint: mix(text, panel, 0.5)
    readonly property color raised: mix(accent, panel, 0.15)
    readonly property color hover: mix(text, panel, 0.08)
    readonly property color pressed: mix(text, panel, 0.16)
    readonly property color divider: mix(text, panel, 0.16)
    // Gallery look (2026-12-13): filled pills with no outline, a card a
    // shade above the page, and the picked pill in the text colour.
    readonly property color fill: mix(text, canvas, 0.13)
    readonly property color fillHover: mix(text, canvas, 0.2)
    readonly property color fillPressed: mix(text, canvas, 0.26)
    readonly property color card: mix(text, canvas, 0.06)
    readonly property color error: light ? "#a12d22" : "#e09080"
    // Boxes over the video (pop-ups, the episodes list, messages).
    readonly property color overlay: fade(panel, 0.94)
    readonly property color scrim: "#a0000000"
    // The player's controls. With white or near-white panels they turn
    // charcoal with light words and icons (bright controls over a video look
    // washed out). Other panel colours are used as they are.
    readonly property real panelLuminance: 0.2126 * panel.r + 0.7152 * panel.g + 0.0722 * panel.b
    readonly property bool playerCharcoal: panelLuminance > 0.82
    // How strong the fade behind the bar's controls is, in any colour
    // (Settings: full, half, little, off). Main.qml sets playerHalo.
    property string playerHalo: "full"
    readonly property real haloStrength: ({ full: 1, half: 0.5, little: 0.25, off: 0 })[playerHalo] ?? 1
    readonly property color pPanel: playerCharcoal ? "#24262a" : panel
    readonly property color pText: playerCharcoal ? "#eceeea" : text
    readonly property color pCanvas: playerCharcoal ? "#18191c" : canvas
    readonly property color pLine: mix(pText, pPanel, 0.41)
    readonly property color pMuted: mix(pText, pPanel, 0.78)
    readonly property color pRaised: mix(accent, pPanel, 0.15)
    readonly property color pHover: mix(pText, pPanel, 0.08)
    readonly property color pPressed: mix(pText, pPanel, 0.16)
    // The dark disc of a button on the video (a phone's and a TV's).
    readonly property color pDiscSolid: mix(pText, pCanvas, 0.14)
    readonly property color pDisc: fade(pDiscSolid, 0.92)
    readonly property color pDiscHover: mix(pText, pCanvas, 0.22)
    readonly property color pDiscPressed: mix(pText, pCanvas, 0.3)
    readonly property color pDivider: mix(pText, pPanel, 0.16)
    readonly property color pOverlay: fade(pPanel, 0.94)

    // Old names, kept for the pieces that use them.
    readonly property color background: canvas

    // Interface size. Every size in the UI is written for a 1280 x 720
    // window (logical pixels, after the system's display scaling) and
    // goes through s(), so the whole interface grows and shrinks together.
    // Main.qml sets `scale` from the window size, or from Settings >
    // Appearance > Interface size. 1 = the sizes as written. See
    // docs/GUI_SCALING.md.
    property real scale: 1
    function s(n) { return Math.round(n * scale) }

    // Type
    readonly property int pageTitleSize: s(34)
    readonly property int headingSize: s(19)
    readonly property int bodySize: s(15)
    readonly property int smallSize: s(13)
    // Shapes and spacing (a 4 px grid)
    readonly property int radius: s(6)
    readonly property int posterRadius: s(12)
    readonly property int posterGlowSpread: s(14)
    readonly property int posterGlowGutter: posterGlowSpread + s(2)
    // A TV's focused list row grows 2 %: room at its sides so the list's
    // clip does not cut its round corners square (Tomer, 2026-12-14).
    readonly property int rowLiftRoom: tenFoot ? s(10) : 0
    readonly property int controlHeight: s(38)
    readonly property int cardRadius: s(14)
    readonly property int sideBarWidth: s(184)
    readonly property int posterWidth: s(150)
    readonly property int posterGap: s(15)
}
