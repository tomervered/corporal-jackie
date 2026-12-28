.pragma library
// Times, rates and offsets in words, for the player's labels.

function time(seconds) {
    if (!isFinite(seconds) || seconds < 0) seconds = 0
    const s = Math.floor(seconds % 60), m = Math.floor(seconds / 60) % 60, h = Math.floor(seconds / 3600)
    const pad = n => (n < 10 ? "0" : "") + n
    return h > 0 ? h + ":" + pad(m) + ":" + pad(s) : m + ":" + pad(s)
}

// What is left of a video that was started.
function remaining(item) {
    const left = Math.max(0, item.duration - item.position)
    return left >= 3600 ? qsTr("%1 h %2 min left").arg(Math.floor(left / 3600)).arg(Math.round((left % 3600) / 60))
                        : qsTr("%1 min left").arg(Math.max(1, Math.round(left / 60)))
}

// How far a jump went: "+0:05", "-1:00".
function jump(seconds) { return (seconds < 0 ? "-" : "+") + time(Math.round(Math.abs(seconds))) }

function rate(bytesPerSecond) {
    const mb = bytesPerSecond / (1024 * 1024)
    return mb >= 1 ? qsTr("%1 MB/s").arg(mb.toFixed(1)) : qsTr("%1 KB/s").arg(Math.round(bytesPerSecond / 1024))
}

function signedMs(seconds) {
    const ms = Math.round(seconds * 1000)
    return qsTr("%1 ms").arg((ms > 0 ? "+" : "") + ms)
}

// The upscalers by their Session names, and the heights they can aim for.
function upscalerLabel(name) {
    return ({ off: qsTr("Off"), sgsr: qsTr("Snapdragon GSR (light)"), cas: qsTr("AMD CAS (light)"), fsr: qsTr("AMD FSR"),
        anime4k: qsTr("Anime4K (cartoons)"), nvidia: qsTr("NVIDIA VSR"), intel: qsTr("Intel VSR"), metalfx: qsTr("Apple MetalFX") })[name] || name
}
function upscaleTargets() { return [[0, qsTr("Screen size")], [1080, "1080p"], [1440, "1440p"], [2160, "4K"]] }

// Subtitle looks, the same in Settings and in the player's Style tab:
// [value, label] pairs.
function subtitleSizes() { return [[0.75, qsTr("Small")], [1.0, qsTr("Normal")], [1.25, qsTr("Large")], [1.5, qsTr("Larger")], [2.0, qsTr("Huge")]] }
function subtitleColors() { return [["#FFFFFF", qsTr("White")], ["#FFE14D", qsTr("Yellow")], ["#C8C8C8", qsTr("Grey")]] }
function subtitleOutlines() { return [[0, qsTr("None")], [1.5, qsTr("Thin")], [3, qsTr("Normal")], [5, qsTr("Thick")]] }
function subtitleBackgrounds() { return [[0, qsTr("None")], [40, qsTr("Light")], [70, qsTr("Dark")], [100, qsTr("Solid")]] }

// Named colors offered when a palette color is changed: [hex, name].
function colorPresets() { return [
    ["#A0B583", QT_TR_NOOP("Olive")], ["#5CC8B8", QT_TR_NOOP("Teal")], ["#7AA2F7", QT_TR_NOOP("Sky blue")], ["#2F6DB3", QT_TR_NOOP("Blue")],
    ["#C59BE0", QT_TR_NOOP("Lilac")], ["#9B6BD3", QT_TR_NOOP("Violet")], ["#E88AA6", QT_TR_NOOP("Rose")], ["#D94F6B", QT_TR_NOOP("Raspberry")],
    ["#E8915A", QT_TR_NOOP("Amber")], ["#E5B95C", QT_TR_NOOP("Gold")], ["#8A5A2B", QT_TR_NOOP("Brown")], ["#B0B0B0", QT_TR_NOOP("Silver")],
    ["#FFFFFF", QT_TR_NOOP("White")], ["#F6F4EF", QT_TR_NOOP("Paper")], ["#EAEEE5", QT_TR_NOOP("Mist")], ["#24262A", QT_TR_NOOP("Charcoal")],
    ["#171B16", QT_TR_NOOP("Forest night")], ["#000000", QT_TR_NOOP("Black")]
] }
// The name of a preset color, or "" when the color is not one.
function colorName(hex) {
    const h = String(hex).toLowerCase()
    for (const p of colorPresets())
        if (p[0].toLowerCase() === h) return p[1]
    return ""
}

// An add-on's two letters: "WikiMaze" -> "WM", "Public Domain Movies" ->
// "PD", "Torrentio" -> "TO".
function initials(name) {
    const words = (name || "").split(/[\s\-_.]+/).filter(w => w !== "")
    if (words.length === 0) return ""
    if (words.length > 1) return (words[0][0] + words[1][0]).toUpperCase()
    const caps = words[0].replace(/[^A-Z]/g, "")
    return caps.length >= 2 ? caps.slice(0, 2) : words[0].slice(0, 2).toUpperCase()
}

// A size in bytes in words: "182 GB", "4.1 GB", "880 MB".
function size(bytes) {
    const gb = bytes / (1024 * 1024 * 1024)
    if (gb >= 100) return qsTr("%1 GB").arg(Math.round(gb))
    if (gb >= 1) return qsTr("%1 GB").arg(gb.toFixed(1))
    return qsTr("%1 MB").arg(Math.max(0, Math.round(bytes / (1024 * 1024))))
}

// The player's speed as it is said on screen: "2× speed", "1.25× speed".
function speedLabel(factor) {
    return qsTr("%1× speed").arg(Math.round(factor * 100) / 100)
}

// The screen fits, as the Picture chips name them.
function screenFitLabel(fit) {
    return fit === "crop" ? qsTr("Crop to screen") : fit === "stretch" ? qsTr("Fit to screen") : qsTr("Original")
}

// Why an add-on's answer failed, in the app's language. The network code
// names the common reasons in English (sources/JsonFetcher.h); anything else
// ("HTTP 404") reads the same everywhere.
const reasons = [QT_TR_NOOP("timed out"), QT_TR_NOOP("too many requests"), QT_TR_NOOP("the answer was too large"),
    QT_TR_NOOP("the answer was not JSON"), QT_TR_NOOP("not JSON"), QT_TR_NOOP("address not allowed"),
    QT_TR_NOOP("redirect not allowed"), QT_TR_NOOP("too many redirects"), QT_TR_NOOP("no answer"),
    QT_TR_NOOP("not a Stremio add-on manifest (no id or name)"),
    QT_TR_NOOP("not a Jackie source manifest (no id or name)"), QT_TR_NOOP("its manifest changed id"),
    QT_TR_NOOP("a Jackie source has to use https")]
function reason(error) { return qsTr(error) }
