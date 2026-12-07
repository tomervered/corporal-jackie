.pragma library
// The icons of Icon.qml, shared by all of them: name: [SVG path data on a
// 24 x 24 grid, filled (true) or drawn as lines, and optionally a second
// path that is always filled (a play mark inside a line icon)].
// The player bar's icons follow Tomer's icon set (2026-11-19).
var paths = {
    home: ["m3 10 9-7 9 7v10h-6v-7H9v7H3z", false],
    discover: ["M3 12a9 9 0 1 0 18 0a9 9 0 1 0-18 0zM16 8l-3 6-5 2 3-6z", false],
    library: ["M4 4v16m5-16v16m5-16v16m3-15 4 14", false],
    addons: ["M4 5h6a3 3 0 1 1 6 0h4v6a3 3 0 1 0 0 6v3H4z", false],
    local: ["M3 6h7l2 3h9v11H3z", false],
    settings: ["M3 7h3m6 0h9M3 17h10m6 0h2M6 7a3 3 0 1 0 6 0a3 3 0 1 0-6 0zM13 17a3 3 0 1 0 6 0a3 3 0 1 0-6 0z", false],
    search: ["M4 11a7 7 0 1 0 14 0a7 7 0 1 0-14 0zm12 5 5 5", false],
    play: ["M5 3.5 20 12 5 20.5z", true],
    pause: ["M6 4h4v16H6zM14 4h4v16h-4z", true],
    next: ["M18 5v14", false, "m5 5 11 7-11 7z"],
    chapters: ["M3 4h3v16H3zM10 5h11M10 12h11M10 19h11", false],
    volume: ["M2 9h4l5-4v14l-5-4H2z M14 9q3 3 0 6M17 6q5 6 0 12M20 3q7 9 0 18", false],
    volume0: ["M2 9h4l5-4v14l-5-4H2z", false],
    volume1: ["M2 9h4l5-4v14l-5-4H2z M14 9q3 3 0 6", false],
    volume2: ["M2 9h4l5-4v14l-5-4H2z M14 9q3 3 0 6M17 6q5 6 0 12", false],
    volume3: ["M2 9h4l5-4v14l-5-4H2z M14 9q3 3 0 6M17 6q5 6 0 12M20 3q7 9 0 18", false],
    muted: ["M2 9h4l5-4v14l-5-4H2z M15 9l6 6m0-6-6 6", false],
    captions: ["M4.5 5h15a2.5 2.5 0 0 1 2.5 2.5v9a2.5 2.5 0 0 1-2.5 2.5h-15A2.5 2.5 0 0 1 2 16.5v-9A2.5 2.5 0 0 1 4.5 5zM10 10a2.5 2.5 0 1 0 0 4m7-4a2.5 2.5 0 1 0 0 4", false],
    gear: ["m9.5 4 .6-1h3.8l.7 2.4 1.7 1 2.4-.5 1.9 3.2-1.7 1.9v2l1.7 1.9-1.9 3.3-2.4-.5-1.7 1-.7 2.4h-3.8l-.7-2.4-1.7-1-2.4.5-1.9-3.3 1.7-1.9v-2L3.4 9.1l1.9-3.2 2.4.5 1.7-1zM9 12a3 3 0 1 0 6 0a3 3 0 1 0-6 0z", false],
    fullscreen: ["M3 9V3h6m6 0h6v6m0 6v6h-6m-6 0H3v-6", false],
    windowed: ["M9 3v6H3m12-6v6h6m0 6h-6v6M3 15h6v6", false],
    more: ["M3.5 12a1.75 1.75 0 1 0 3.5 0a1.75 1.75 0 1 0-3.5 0zM10.25 12a1.75 1.75 0 1 0 3.5 0a1.75 1.75 0 1 0-3.5 0zM17 12a1.75 1.75 0 1 0 3.5 0a1.75 1.75 0 1 0-3.5 0z", true],
    // Phone player: back and forward 10 seconds, and turn the phone.
    back10: ["M4 12a8 8 0 1 0 2.4-5.7M3.5 3.5v4h4", false],
    forward10: ["M20 12a8 8 0 1 1-2.4-5.7M20.5 3.5v4h-4", false],
    lock: ["M7 11V8a5 5 0 0 1 10 0v3M6 11h12v9H6z", false],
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
    folder: ["M3 6h7l2 3h9v11H3z", false]
};
