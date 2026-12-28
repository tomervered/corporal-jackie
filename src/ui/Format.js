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
    return left >= 3600 ? Math.floor(left / 3600) + " h " + Math.round((left % 3600) / 60) + " min left"
                        : Math.max(1, Math.round(left / 60)) + " min left"
}

// How far a jump went: "+0:05", "-1:00".
function jump(seconds) { return (seconds < 0 ? "-" : "+") + time(Math.round(Math.abs(seconds))) }

function rate(bytesPerSecond) {
    const mb = bytesPerSecond / (1024 * 1024)
    return mb >= 1 ? mb.toFixed(1) + " MB/s" : Math.round(bytesPerSecond / 1024) + " KB/s"
}

function signedMs(seconds) {
    const ms = Math.round(seconds * 1000)
    return (ms > 0 ? "+" : "") + ms + " ms"
}

// The upscalers by their Session names, and the heights they can aim for.
function upscalerLabel(name) {
    return ({ off: "Off", sgsr: "Snapdragon GSR (light)", cas: "AMD CAS (light)", fsr: "AMD FSR",
        anime4k: "Anime4K (cartoons)", nvidia: "NVIDIA VSR", intel: "Intel VSR", metalfx: "Apple MetalFX" })[name] || name
}
var upscaleTargets = [[0, "Screen size"], [1080, "1080p"], [1440, "1440p"], [2160, "4K"]]

// Subtitle looks, the same in Settings and in the player's Style tab:
// [value, label] pairs.
var subtitleSizes = [[0.75, "Small"], [1.0, "Normal"], [1.25, "Large"], [1.5, "Larger"], [2.0, "Huge"]]
var subtitleColors = [["#FFFFFF", "White"], ["#FFE14D", "Yellow"], ["#C8C8C8", "Grey"]]
var subtitleOutlines = [[0, "None"], [1.5, "Thin"], [3, "Normal"], [5, "Thick"]]
var subtitleBackgrounds = [[0, "None"], [40, "Light"], [70, "Dark"], [100, "Solid"]]

// Named colors offered when a palette color is changed: [hex, name].
var colorPresets = [
    ["#A0B583", "Olive"], ["#5CC8B8", "Teal"], ["#7AA2F7", "Sky blue"], ["#2F6DB3", "Blue"],
    ["#C59BE0", "Lilac"], ["#9B6BD3", "Violet"], ["#E88AA6", "Rose"], ["#D94F6B", "Raspberry"],
    ["#E8915A", "Amber"], ["#E5B95C", "Gold"], ["#8A5A2B", "Brown"], ["#B0B0B0", "Silver"],
    ["#FFFFFF", "White"], ["#F6F4EF", "Paper"], ["#EAEEE5", "Mist"], ["#24262A", "Charcoal"],
    ["#171B16", "Forest night"], ["#000000", "Black"]
]
// The name of a preset color, or "" when the color is not one.
function colorName(hex) {
    const h = String(hex).toLowerCase()
    for (const p of colorPresets)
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
    if (gb >= 100) return Math.round(gb) + " GB"
    if (gb >= 1) return gb.toFixed(1) + " GB"
    return Math.max(0, Math.round(bytes / (1024 * 1024))) + " MB"
}

// The player's speed as it is said on screen: "2× speed", "1.25× speed".
function speedLabel(factor) {
    return (Math.round(factor * 100) / 100) + "× speed"
}

// The screen fits, as the Picture chips name them.
function screenFitLabel(fit) {
    return fit === "crop" ? "Crop to screen" : fit === "stretch" ? "Fit to screen" : "Original"
}
