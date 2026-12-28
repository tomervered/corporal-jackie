.pragma library
// The icons of Icon.qml, shared by all of them: name: [SVG path data on a
// 24 x 24 grid, filled (true) or drawn as lines, and optionally a second
// path that is always filled (a play mark inside a line icon)].
// The player bar's icons follow Tomer's icon set (2026-11-19).
var paths = {
    // Settings' categories (Gallery look, 2026-12-13).
    palette: ["M12 3a9 9 0 0 0 0 18c1.5 0 2-1 2-2s-1-1.5-1-2.5 1-1.5 2-1.5h2a4 4 0 0 0 4-4c0-4.5-4-8-9-8zM6.5 11.5a1 1 0 1 0 2 0a1 1 0 1 0-2 0zM9.5 7.5a1 1 0 1 0 2 0a1 1 0 1 0-2 0zM14 7.5a1 1 0 1 0 2 0a1 1 0 1 0-2 0z", false],
    picture: ["M3 5h18v14H3zM3 16l5-5 4 4 3-3 6 6M15 8.5a1.5 1.5 0 1 0 3 0a1.5 1.5 0 1 0-3 0z", false],
    gamepad: ["M7 8h10a4 4 0 0 1 4 4v1a3 3 0 0 1-5.4 1.8L14.5 14h-5l-1.1 1.8A3 3 0 0 1 3 13v-1a4 4 0 0 1 4-4zM8 10.5v3M6.5 12h3M15.5 11h.01M17.5 13h.01", false],
    shield: ["M12 3l8 3v6c0 4.5-3.5 8-8 9-4.5-1-8-4.5-8-9V6z", false],
    calendar: ["M4 6h16v14H4zM4 10.5h16M8 3.5v4M16 3.5v4M8 14.5h.01M12 14.5h.01M16 14.5h.01", false],
    film: ["M4 5h16v14H4zM8 5v14M16 5v14M4 9.5h4M4 14.5h4M16 9.5h4M16 14.5h4", false],
    history: ["M4 12a8 8 0 1 0 2.4-5.7M3.5 3.5v4h4M12 8v4l3 2", false],
    info: ["M3 12a9 9 0 1 0 18 0a9 9 0 1 0-18 0zM12 11v6M12 7.5v.5", false],
    magnet: ["M6 3v9a6 6 0 0 0 12 0V3h-4v9a2 2 0 0 1-4 0V3zM6 7h4m4 0h4", false],
    drive: ["M3 14l3-9h12l3 9v5H3zM3 14h18M17 16.5h.01", false],
    filters: ["M4 7h10m4 0h2M4 17h4m4 0h8M14 7a2 2 0 1 0 4 0a2 2 0 1 0-4 0zM8 17a2 2 0 1 0 4 0a2 2 0 1 0-4 0z", false],
    home: ["m3 10 9-7 9 7v10h-6v-7H9v7H3z", false],
    discover: ["M3 12a9 9 0 1 0 18 0a9 9 0 1 0-18 0zM16 8l-3 6-5 2 3-6z", false],
    library: ["M4 4v16m5-16v16m5-16v16m3-15 4 14", false],
    addons: ["M4 5h6a3 3 0 1 1 6 0h4v6a3 3 0 1 0 0 6v3H4z", false],
    local: ["M3 6h7l2 3h9v11H3z", false],
    settings: ["M3 7h3m6 0h9M3 17h10m6 0h2M6 7a3 3 0 1 0 6 0a3 3 0 1 0-6 0zM13 17a3 3 0 1 0 6 0a3 3 0 1 0-6 0z", false],
    search: ["M4 11a7 7 0 1 0 14 0a7 7 0 1 0-14 0zm12 5 5 5", false],
    // Every point spelled out: an Android TV drew no triangle (Tomer, 2026-12-15).
    play: ["M5 3.5L20 12L5 20.5L5 3.5Z", true],
    pause: ["M6 4h4v16H6zM14 4h4v16h-4z", true],
    next: ["M18 5v14", false, "m5 5 11 7-11 7z"],
    chapters: ["M3 4h3v16H3zM10 5h11M10 12h11M10 19h11", false],
    // The outer wave stays inside the 24 grid with its stroke (it ran to
    // x 24.4, and the speaker's right edge was cut off; Tomer, 2026-12-13).
    volume: ["M2 9h4l5-4v14l-5-4H2z M14 9q3 3 0 6M17 6q5 6 0 12M19.5 4q6 8 0 16", false],
    volume0: ["M2 9h4l5-4v14l-5-4H2z", false],
    volume1: ["M2 9h4l5-4v14l-5-4H2z M14 9q3 3 0 6", false],
    volume2: ["M2 9h4l5-4v14l-5-4H2z M14 9q3 3 0 6M17 6q5 6 0 12", false],
    volume3: ["M2 9h4l5-4v14l-5-4H2z M14 9q3 3 0 6M17 6q5 6 0 12M19.5 4q6 8 0 16", false],
    muted: ["M2 9h4l5-4v14l-5-4H2z M15 9l6 6m0-6-6 6", false],
    captions: ["M4.5 5h15a2.5 2.5 0 0 1 2.5 2.5v9a2.5 2.5 0 0 1-2.5 2.5h-15A2.5 2.5 0 0 1 2 16.5v-9A2.5 2.5 0 0 1 4.5 5zM10 10a2.5 2.5 0 1 0 0 4m7-4a2.5 2.5 0 1 0 0 4", false],
    gear: ["m9.5 4 .6-1h3.8l.7 2.4 1.7 1 2.4-.5 1.9 3.2-1.7 1.9v2l1.7 1.9-1.9 3.3-2.4-.5-1.7 1-.7 2.4h-3.8l-.7-2.4-1.7-1-2.4.5-1.9-3.3 1.7-1.9v-2L3.4 9.1l1.9-3.2 2.4.5 1.7-1zM9 12a3 3 0 1 0 6 0a3 3 0 1 0-6 0z", false],
    fullscreen: ["M3 9V3h6m6 0h6v6m0 6v6h-6m-6 0H3v-6", false],
    windowed: ["M9 3v6H3m12-6v6h6m0 6h-6v6M3 15h6v6", false],
    more: ["M5.25 10.25a1.75 1.75 0 1 1 0 3.5a1.75 1.75 0 1 1 0-3.5zM12 10.25a1.75 1.75 0 1 1 0 3.5a1.75 1.75 0 1 1 0-3.5zM18.75 10.25a1.75 1.75 0 1 1 0 3.5a1.75 1.75 0 1 1 0-3.5z", true],
    // Phone player: back and forward 10 seconds, and turn the phone.
    back10: ["M4 12a8 8 0 1 0 2.4-5.7M3.5 3.5v4h4", false],
    forward10: ["M20 12a8 8 0 1 1-2.4-5.7M20.5 3.5v4h-4", false],
    lock: ["M7 11V8a5 5 0 0 1 10 0v3M6 11h12v9H6z", false],
    // The phone player's Rotate button (Tomer, 2026-12-13): turns with the
    // phone (Material Icons' "screen_rotation", Apache License 2.0, see
    // packaging/THIRD_PARTY_NOTICES.txt), fixed sideways, fixed upright.
    screenRotation: ["M16.48 2.52c3.27 1.55 5.61 4.72 5.97 8.48h1.5C23.44 4.84 18.29 0 12 0l-.66.03 3.81 3.81 1.33-1.32zm-6.25-.77c-.59-.59-1.54-.59-2.12 0L1.75 8.11c-.59.59-.59 1.54 0 2.12l12.02 12.02c.59.59 1.54.59 2.12 0l6.36-6.36c.59-.59.59-1.54 0-2.12L10.23 1.75zm4.6 19.44L2.81 9.17l6.36-6.36 12.02 12.02-6.36 6.36zm-7.31.29C4.25 19.94 1.91 16.76 1.55 13H.05C.56 19.16 5.71 24 12 24l.66-.03-3.81-3.81-1.33 1.32z", true],
    phoneLandscape: ["M3.5 7h17A1.5 1.5 0 0 1 22 8.5v7a1.5 1.5 0 0 1-1.5 1.5h-17A1.5 1.5 0 0 1 2 15.5v-7A1.5 1.5 0 0 1 3.5 7zM18.5 10.5v3", false],
    phonePortrait: ["M8.5 2h7A1.5 1.5 0 0 1 17 3.5v17a1.5 1.5 0 0 1-1.5 1.5h-7A1.5 1.5 0 0 1 7 20.5v-17A1.5 1.5 0 0 1 8.5 2zM10.5 18.5h3", false],
    rotate: ["M9 3h6a1 1 0 0 1 1 1v16a1 1 0 0 1-1 1H9a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1zM3 9v6M21 9v6", false],
    arrowLeft: ["M20 12H5m6-6-6 6 6 6", false],
    close: ["M6 6l12 12M18 6 6 18", false],
    episodes: ["M6.5 4h12a2.5 2.5 0 0 1 2.5 2.5v9M4.9 7.5h10.7a2.4 2.4 0 0 1 2.4 2.4v7.2a2.4 2.4 0 0 1-2.4 2.4H4.9a2.4 2.4 0 0 1-2.4-2.4V9.9a2.4 2.4 0 0 1 2.4-2.4z", false, "m8.7 10.5 4.6 3-4.6 3z"],
    link: ["M10 14a4 4 0 0 0 5.7 0l3-3a4 4 0 0 0-5.7-5.7l-1 1M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1", false],
    file: ["M6 3h8l5 5v13H6zM14 3v5h5", false],
    back: ["M15 5l-7 7 7 7", false],
    chevronRight: ["M9 5l7 7-7 7", false],
    chevronDown: ["M5 9l7 7 7-7", false],
    plus: ["M12 5v14M5 12h14", false],
    check: ["M5 12l5 5 9-10", false],
    eye: ["M2 12q10-12 20 0q-10 12-20 0zM9 12a3 3 0 1 0 6 0a3 3 0 1 0-6 0z", false],
    up: ["M6 15l6-6 6 6", false],
    down: ["M6 9l6 6 6-6", false],
    trash: ["M4 7h16M9 7V4h6v3M6 7l1 13h10l1-13", false],
    refresh: ["M20 12a8 8 0 1 1-2.3-5.7M20 4v5h-5", false],
    download: ["M3 12a9 9 0 1 0 18 0a9 9 0 1 0-18 0zM12 7v9m-4-4 4 4 4-4", false],
    downloads: ["M12 3v12m-5-5 5 5 5-5M4 16v4h16v-4", false],
    // A corporal's two stripes, turned on their side: the side bar's fold
    // button (left folds it, right opens it).
    stripesLeft: ["M3 12 11 4.5h3.5L7 12l7.5 7.5H11zM10 12l8-7.5h3.5L14 12l7.5 7.5H18z", true],
    stripesRight: ["M21 12 13 4.5H9.5L17 12l-7.5 7.5H13zM14 12 6 4.5H2.5L10 12l-7.5 7.5H6z", true],
    folder: ["M3 6h7l2 3h9v11H3z", false],
    // A TV with its aerial: Live TV.
    live: ["M3 8h18v12H3zM8 3l4 5 4-5", false],
    // A screen with waves from its corner: Cast.
    cast: ["M2 8V6a2 2 0 0 1 2-2h16a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2h-6M2 12a8 8 0 0 1 8 8M2 16a4 4 0 0 1 4 4", false, "M2 19a1 1 0 1 0 2 0a1 1 0 1 0-2 0z"]
};
