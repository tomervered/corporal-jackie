# GUI scaling

Corporal Jackie's interface now sizes itself to the window and, on a TV, to the distance it is watched from. Text, buttons, posters, the side bar and the player's controls all grow and shrink together, between 85% and 300% of the sizes they were drawn at. In a narrow window the side bar keeps only its icons. Settings > Appearance > Interface size can pick TV or a fixed size instead.

This file records every change the work made, the values before and after, and how to undo all of it or any one part. The branch is `claude/project-thread-spdhp6`. It was built on top of PR #35 (`claude/project-thread-tsgr7m`, base commit `78dce58`).

## Why

Every size in the QML was a fixed number of logical pixels, picked for a 1280 x 720 window. Qt already multiplies logical pixels by the system's display scaling, so the app is the right physical size on a screen set to 100%, 125% or 150%. What it did not do is follow the room it has.

- A 14 inch 1920 x 1080 laptop is usually set to 150%. Its whole screen is then 1280 x 720 logical pixels. The window opened at 1280 x 720, so the title bar and the taskbar pushed the bottom of it, the player's control bar included, off the screen. Maximized, the page area is about 1280 x 640, and the Continue Watching hero plus the header took most of it.
- A 10 inch 1280 x 800 laptop at 150% has about 853 x 454 for a maximized window. The same fixed sizes left room for little more than the hero.
- A 24 inch 1920 x 1080 monitor at 100% gives a maximized window of about 1920 x 1000. The same sizes looked small, with wide empty margins.
- A TV (the app is meant to run on TVs up to 100 inch) is watched from 2 to 4 m. On a 55 inch 1080p TV seen from 2.5 m, 15 px text looks the size 8 px does on a 24 inch monitor at desk distance.

## How the size is chosen

`Theme.qml` has `scale` (1 = the sizes as drawn) and `s(n)`, which returns `Math.round(n * scale)`. Every fixed size in the QML now goes through `Theme.s(n)`, with `n` the old number. At scale 1 every size is exactly what it was.

`Main.qml` sets `Theme.scale`:

- **Auto** (the default): `ratio = min(width / 1280, height / 720)`. Below 1 the scale is the ratio. Above 1 it grows at 60% of the ratio's pace (`1 + (ratio - 1) * 0.6`), so a big screen shows more posters and not only bigger ones. The window part is held between 0.85 and 2 (2 is a 3840 x 2160 window, a 4K screen at 100%). The floor of 0.85 keeps body text at 13 px or more.
- **On a TV**, the page is laid out as in a 1280 x 720 window and stretched to fill the screen: the scale is `min(width / 1280, height / 720)` without the 60% damping (1.5 on a 1080p TV, 3 on a 4K TV at 100%). Every TV then shows the same page, the same share of the screen. A TV is a screen that reports a diagonal of 45 inch or more: `Main.qml` reads it from `Screen.pixelDensity`, which Windows takes from the screen's EDID. 45, not 40, because 43 inch desk monitors exist. Moving the window to another screen re-reads it.
- **TV** in Settings: the same on any screen, for a TV that reports no size or a wrong one.
- **A fixed percent** from Settings (90, 100, 115, 130, 150, 175, 200, 250): that scale, whatever the window. 100% gives the sizes the app had before this work.

The total is capped at 3 and rounded to steps of 0.05, so dragging the window's edge relays the pages out now and then, not on every pixel.

**While the window's edge is dragged (0.4.2).** Tomer's recording of a live resize showed the pages shaking: Auto still changed the scale several times a second, every change laid all the pages out again, the Discover grid reflowed so other posters jumped into view, and the window's fresh edge showed as a black strip on the light look. Now:

- `Main.qml` keeps two numbers: `wantedScale` (what Auto, TV or the setting asks for) and `shownScale` (what `Theme.scale` uses). While the window is dragged, `shownScale` waits until the size has kept still for 200 ms (`scaleSettle`), so the pages only stretch during the drag and are laid out once at the end. A size picked in Settings, maximizing, restoring and full screen apply at once, and so does the first size when the window opens.
- The window's own colour behind the pages is `Theme.background` (it was black, which still shows behind the video).
- Since 0.4.3 the pages' size waits too (`pagesWidth`, `pagesHeight`, set by the same `settleScale()`). Even at a fixed scale, each step of a drag laid every row and grid out again at the new width; Tomer's Windows recording ran at about 16 frames a second. While the edge moves, a window dragged bigger shows `Theme.background` past the pages and a smaller one cuts them off; 200 ms after it stops they are laid out once at the new size. `tst_ui postersStayDuringAResize` checks that the pages keep their width through the drag and fill the window afterwards. Not measured on Windows yet: part of a drag's cost there is Windows resizing the window's drawing surface, which this does not change, and the strip at a fresh edge before the first frame there is drawn by Windows, not by the app.
- Discover's grid keeps the poster at its top left at the top when its cells change size (`topIndex`, `keepTop()`).

Tests that resize the window wait for the scale with `QTRY_*` (it now arrives up to 200 ms after the resize).

**Three fixes from Tomer's hand test (2026-11-30).**

- Settings > Appearance > Color Palettes: the row was `Theme.s(440)` wide and the tiles `Theme.s(104)` with `Theme.s(8)` between them. Each is rounded on its own, so at a scale such as 1.65 four tiles (727 px) did not fit in 440 x 1.65 (726 px): the fourth fell to the next row, three to a row, with a ragged last row. The width is now `4 * Theme.s(104) + 3 * Theme.s(8)`. `tst_ui interfaceFollowsTheWindow` counts the tile columns at all 11 sizes (it gave 3 on the old width).
- The volume slider in the player: the line ran from the top of the knob to its bottom and the slider kept its own padding, so at 150% the knob stopped about 10 px short of the number. The slider has no padding now, the line runs from the knob's middle at the top to its middle at the bottom (`knobSize`), the 100 mark sits on it, and the knob grows by `scale` (not by size) while held. `tst_ui playerKeys` drags it past both ends and gets 150 and 0.
- Settings > Subtitles > Languages: the ticked languages are listed first when the list opens (the order is taken at that moment, so ticking one does not move it under the pointer). All sizes use `Theme.s()` as before.

Why the TV rule changed (`05d6d18`): the first version made a TV 1.6 times Auto, 2.0 on a 1080p TV. Tomer saw the pictures and called the TV look bad: it was the desk page zoomed, so the page header and the Continue Watching hero filled the screen and the poster rows started below it. The stretched 1280 x 720 page keeps text about 1.4 to 1.5 times its desk size on a 1080p TV (21 px body text) and shows seven posters to a row in Discover. Before this work, a TV showed the desk page at 1.0: tiny from the sofa.

What Auto picks for a maximized window (screen at its usual Windows display scaling, less a 48 px taskbar and a 31 px title bar):

| Screen | Display scaling | Window (logical px) | Scale | Body text | Side bar |
|---|---|---|---|---|---|
| 10 inch, 1280 x 800 | 150% | 853 x 454 | 0.85 (0.63, held) | 13 px | 54 px, icons only |
| 11.6 inch, 1366 x 768 | 100% | 1366 x 689 | 0.95 | 14 px | 175 px |
| 13 inch, 1920 x 1200 | 150% | 1280 x 721 | 1.00 | 15 px | 184 px |
| 14 inch, 1920 x 1080 | 150% | 1280 x 641 | 0.90 | 14 px | 166 px |
| 15.6 inch, 1920 x 1080 | 125% | 1536 x 785 | 1.05 | 16 px | 193 px |
| 24 inch, 1920 x 1080 | 100% | 1920 x 1001 | 1.25 | 19 px | 230 px |
| 27 inch, 2560 x 1440 | 100% | 2560 x 1361 | 1.55 | 23 px | 285 px |
| 32 inch, 3840 x 2160 | 100% | 3840 x 2081 | 2.00 | 30 px | 368 px |
| TV 55-100 inch, 3840 x 2160 | 300% (Windows' usual for a 4K TV) | 1280 x 641 | 0.90 (641 / 720) | 14 px (x3 on screen) | 166 px |
| TV, 1920 x 1080 | 100% | 1920 x 1001 | 1.40 (1001 / 720) | 21 px | 258 px |
| TV, 3840 x 2160 | 150% | 2560 x 1361 | 1.90 (1361 / 720) | 29 px (x1.5 on screen) | 350 px |
| The app's default window | any | 1280 x 720 | 1.00 | 15 px | 184 px |

`tst_ui`'s `interfaceFollowsTheWindow` resizes the window to each of these sizes (the TVs through the TV setting, since the test's offscreen screen reports no TV size), checks the side bar width, opens Home, Discover, Library, Add-ons, Downloads and Settings at each, and fails on any QML warning.

## What stays as it was on purpose

- The window's own size limits: `width: 1280`, `height: 720`, `minimumWidth: 640`, `minimumHeight: 360` in `Main.qml`.
- 1 px lines and borders. Only sizes of 2 px and up go through `Theme.s()`, so dividers stay crisp. 2 px focus rings do scale.
- Multipliers and ratios (`* 1.5` for poster height, `/ 2` for centering, `* 9 / 16`, `0.68` of the width). They are not sizes.
- Image decode sizes: the hero's 24 px blur source and 960 px backdrop (`HomePage.qml`), the details backdrop's 1280 px (`DetailPage.qml`). Scaling them would raise memory use for no gain at normal sizes. The side bar logo's decode size (72) does scale, since it is tiny.
- The 24 x 24 grid inside `Icon.qml`. The icon already scales that grid to its `size`, and `size` now scales.
- The subtitle sample in Settings (`SubtitlePreview.qml`): its text, outline and box are measured against the sample picture's height, the way mpv sizes subtitles against the video. Only the sample's width cap (560) and corner radius scale.
- Timings, counts and limits (`duration`, `interval`, `maximumLineCount`, `ToolTip.delay`, volume steps).
- Real subtitles and mpv's own on-screen text. mpv draws those, sized to the video.

## Changes outside plain scaling

Six changes do more than wrap a number in `Theme.s()`:

1. **The window opens inside the screen's free area** (`ccd8140`). Before: always 1280 x 720 at a spot the system picked. After: 1280 x 720, or 40 px narrower and 80 px shorter than the free area when that is smaller, centered in it. It is set once when the window is made, so a window the person resizes keeps its size.
2. **A shorter hero on short windows** (`1226c16`). Before: the Continue Watching hero was 250 px tall at any window height. After: 42% of the page's height, between `Theme.s(170)` and `Theme.s(250)`. From about 600 px of page height up it is 250 x scale, as before.
3. **`RowItem.qml` sets its padding** (`26f3016`). Qt's Basic style gave it 12 (8 top and bottom) in fixed pixels. It now sets the same numbers through `Theme.s()`.
4. **An icons-only side bar in narrow windows** (`8bcb8b6`). Under a page width of 1100 x scale (a maximized 10 inch laptop, or any window dragged narrow) the side bar is 64 x scale wide: icons only, each name as a tooltip, the app name and version hidden, and one round Back to video button in place of the now-playing card. Page margins go from 32 to 20 x scale. Before: under 760 px the side bar was 132 px with names and the margins 14 px; once sizes scaled, no window above the 640 px minimum reached that.
5. **Posters keep their picture while the window is resized** (`bd5e9e0`). Before: `RoundedArtwork` bound the image's decode width to its shown width, so every resize step (the scale changes many times a second while dragging) threw the picture away and re-decoded it, and posters flashed to their name tiles. After: two images, front and back. The shown one stays; a new decode starts only after the size has been still for 300 ms, and only if the needed width (rounded up to 32 px) is over 1.25 times or under half of the decoded one. When the new decode is ready it swaps to the front and the old one is let go. Peak memory is two decodes of one poster for a moment, then one.
6. **Discover's filters stay on one row** (`8328e78`). Before: a `Flow`, so on narrower pages "Filter this list" wrapped to a second line. After: a `Row` whose boxes (add-on 190, catalog, genre 180, year 150, filter this list 240, times scale) shrink in proportion when the page is narrower than their sum, each at least 90 x scale.

The other breakpoint (`controlBar.width > 640` for the player's total time) now compares against a scaled value, so it trips at the same layout, not the same pixel count.

Later (2026-12-21): **a movie's streams have the page's height.** Before, they were a list of their own under the details, with whatever height was left: on a phone about two rows behind the tab bar. Now `DetailPage.qml` picks one of two layouts by the page's width:

- `sideBySide`, from `Theme.s(700)` up (every PC and TV size in the table above, and a phone held sideways): the details take 40% of the width, the streams a panel at the right from 44%, the page's full height. The details scroll by themselves if they are taller than the page.
- `longPage`, narrower than that (a phone held upright, a window dragged very narrow): the details are the head of the streams' own list (`StreamList.headSlot`), so all of it scrolls as one page. The bar with the count and the sort sticks to the top, the header's strip fills in with the movie's name, and the page runs on under the tab bar (`Pages.bleedFoot`) with room after the last row.

`tst_ui streamsHaveRoom` checks both, with a gamepad and with a swipe. A series keeps its episodes under the details.

Later (PR #43, Windows only): Settings > Picture gains a "Lighter video drawing" switch (`video/nativeWindow`, off by default). It is a plain `SettingSwitch`, so it scales like the others. With it on, the video is drawn by mpv in a window under the app window (`docs/NATIVE_VIDEO.md`); the player's controls, subtitles' size and every scaled size stay as they are, since only the picture moves out of Qt.

One new setting is stored: `ui/interfaceSize` (`auto`, `tv`, `90`, `100`, `115`, `130`, `150`, `175`, `200`, `250`) in the app's local SQLite settings, next to the player halo. It holds only that choice and never leaves the computer.

## Phones (Android only)

`Main.qml`'s `phoneLayout` is true on Android when the screen's short side is under 500 px. Everything below hangs off it, so desktops and TVs are unchanged; `Theme.s()` sizes are kept throughout.

- **Upright**: no side bar. A bottom tab bar (`tabBar` in `Pages.qml`, 64 x scale): Home, Discover, Library, Downloads, More. More (`MorePage.qml`) holds Add-ons, Local, Open a link and Open a file; Settings is the gear in the page header (since PR A of the Gallery overhaul). Home's Continue Watching hero becomes a tall poster card; Discover's filters move into a bottom sheet behind one Filters button (`filtersButton`), with the chosen filters on one line under it. Inside the sheet `filterRow` wraps (it is a `Flow`); in the page bar `fit()` still shrinks the boxes so they stay on one row.
- **Sideways**: the icons-only side bar as a slim rail, no hero and no "Watch Something" box, smaller posters (96 x scale) so more fit on screen.
- **Player**: plays sideways by default (`DeviceScreen.requestOrientation`), full screen so Android hides its bars. Tap shows the controls; double tap the left or right third seeks 10 s, the middle toggles pause; pinch out crops to the screen, pinch in fits. Big back 10 / play / forward 10 in the middle. The control bar (`phone`) puts the times beside the seek bar, keeps icon-only buttons, drops volume and full screen, and adds Rotate.
- **Details**: upright, the poster sits centred over the name, and Find Streams and Add to library are full-width buttons (`AppButton.centered`) with the description under them.
- **Player, revised** (Tomer's go, 2026-12-07): the picture dims while the controls show (no bar fade on phones); a top row (`phoneTopBar`) holds back and the title on the left, subtitles, settings and the rotation lock on the right; the seek bar sits alone at the bottom with Episodes under it. The player turns with the phone (`playWay` "auto") until the lock holds the way it is. Settings open as a sheet (`phoneSettings`): speed and picture chips (Original, Crop to screen, Fit to screen via `session.setScreenFit`), then Picture adjustments, More settings (the desktop list, with a back arrow) and diagnostics. Touches buzz lightly (`deviceScreen.haptic`, Android only): Android plays it only when the phone's own touch vibration is on, and Settings › Misc › Vibration (`preferences.vibration`, on by default; Tomer 2026-12-14) can turn it off. A buzz comes on a real tap (`clicked`), never on finger-down, so a scroll that starts on a button stays quiet. Double taps ripple from the finger and count the seconds; a pinch moves the picture live and names only the mode letting go picks (Crop to screen or Original); buttons shrink a little when pressed. The top row has an X beside Back (`phoneClose`) that closes the video.
- **Back from a video** (2026-12-07): a fill in `Theme.background` lies under the pages on a phone, so the paused picture never shows in the status bar or cutout room; sideways the side bar's colour runs under the cutout. Sideways the side bar has no logo and no play button (it ran into Downloads); the way back to the video is the header's play button (`tabBackToVideo`), upright or sideways.
- **Player overlaps** (2026-12-07): with the big buttons showing, the double-tap cue sits under them; the upscaler badge sits under the top row on a phone, clear of Back, X and the title.
- **Double tap, Netflix style** (Tomer, 2026-12-08): while double taps seek (`tapSeeking`), only the skip mark shows, where Back 10 or Forward 10 sits, turning once per tap around the seconds so far; the top row, the big buttons, the seek bar and the dim step aside and come back as they were. The tap after a run is not a show/hide tap. Android also buzzes on page buttons, chips, tabs and Continue Watching's X.
- **One element, one place** (2026-12-09 clean-up): the phone player's controls live in `PhonePlayer.qml` (top row, big buttons, pinch label); Main.qml keeps the state. The double tap's mark is the skip button itself (`SkipButton`): while taps seek it alone stays, turns per tap and shows the seconds; pressing it does the same. While a stream opens, a phone shows Back and X in that top row (the desktop keeps its corner pill). Touch feedback has one entry point, `Theme.buzz(kind)` (Main.qml hands `Theme.device` the Android helper; elsewhere it does nothing); `IconButton.touch` gives the press shrink and buzz; the player sheet's chips are `Chip { onPlayer: true }`.
- **Android only**: Continue Watching's X shows always (no hover on a touch screen), and leaving the app pauses the video.
- **Player panels**: on a phone they reach up to the top of the screen, and the corner buttons and the big middle buttons hide while one is open. Pinch uses mpv's `panscan` (`session.setFillScreen`), which fills any screen shape exactly. Taps and pinches go to a `TapHandler` and a `PinchHandler`; the desktop's `MouseArea` is off on phones, since it took the first finger and left pinch nothing. The bar's fade runs under the camera cut-out (`bleedLeft`, `bleedRight`), and the window draws into the cut-out (short-edges mode).
- **Subtitles**: on Android mpv keeps them on the picture and sized to the video (`sub-use-margins=no`, `sub-scale-by-window=no`).

`tst_ui`'s `phoneSizesFitTheScreen` checks 412 x 915 and 915 x 412 with `phoneLayout` forced on.

## Right to left (Hebrew, 2026-12-28)

With a right-to-left language the pages are their own mirror image; the player is not (its bar runs left to right, as video players do everywhere, and its cards keep their side). `Theme.rtl` follows the language. `Main.qml` turns `LayoutMirroring` on for the whole window, and the player's parts turn it off for themselves. Rules for any new or changed QML:

- Place things with `anchors.left` and `anchors.right`, or in a `Row`, `Flow`, `Grid` or `ListView`: all of them turn by themselves. A plain `x:` does not turn. Where one is needed, write both: `x: Theme.rtl ? parent.width - width - n : n`. A child of a `Column` that is narrower than the column needs `anchors.left: parent.left`.
- A control's own `leftPadding` and `rightPadding` do not turn: swap them on `mirrored`.
- Text is `PlainText`, which starts at the side its words are read from only where the line is as wide as the page's. Do not set `horizontalAlignment: Text.AlignLeft` by hand.
- An icon that points somewhere (`back`, `chevronRight`) turns in `Icon.qml`. Play, pause and the seek marks do not.
- What goes into a translated sentence (`%1`: a name, a size, a folder) is kept apart by the translator, so its own order does not mix into the sentence.
- `tst_ui`'s `pagesMirrorForHebrew` measures each page, turns it and measures it again (`tests/MirrorCheck.h`): whatever does not stand where a mirror would put it fails the test, by name. Add a new page there. `CJ_GALLERY_LANG=he` takes the gallery's pictures in Hebrew, and `CJ_GALLERY_MIRROR=1` runs the same check on every picture's page.

Words are longer or shorter than the English ones: German and Russian run up to twice as long. Leave a button its own width, and let a sentence wrap.

## The app shell in the Gallery look (PR A, 2026-12-13)

The first of four pull requests for the Gallery look Tomer picked on 2026-12-13 (B is the pages, C the player, D the startup screen and logo). PR A changes the frame around the pages and adds gamepad and TV remote control (docs/CONTROLLERS.md). Every new size goes through `Theme.s()`; the scale rules above are unchanged except the Android TV floor below.

- **Desktop side bar** (`Pages.qml` `sideBar`): the same on every page, Settings included. Logo and name with the fold button (the corporal stripes), a search field (`sideSearch`, it searches every add-on), then Home, Discover, Library, Downloads, Add-ons, Local, in that order (Downloads moved up from last). Folded or in a narrow window it is the 64 x scale icon rail as before, with a search icon (`searchNav`) under the logo. The "Settings" entry and the version line at its foot are gone: Settings is the gear (`settingsButton`, 36 x scale, the mock-up's 46 was too big) at the top right of every page, and the version is in Settings. The "Back to video" card at the foot stays (`NowPlayingCard.qml`).
- **Page header**: Back and the page's name on the left (Home has no name: its hero comes up to the top in PR B), the gear on the right. The search field, the link button and the file button are in the header only on the search page (they were on every page).
- **Phone** (`phoneLayout`): a big page name, then search, link (Home and Search) and the gear at the top right. More no longer has Settings.
- **Android TV** (`InputRouter.tvDevice`, `Main.tvLayout`): no side bar. One row of tabs at the top (`tvBar`): search, Home, Discover, Library, Downloads, Add-ons, Local, the gear; the clock at the right; a play button at the left while something plays. The page margin is 48 x scale for the TV's edges. Auto on an Android TV uses the TV size, and its floor is 0.5, not 0.85: an Android TV reports a 1080p screen as 960 x 540 (density 2), so the 1280 x 720 page is shrunk to 0.75 to fit instead of being cut off at 0.85. A PC on a TV keeps its side bar (Tomer: the desktop side bar never turns into tabs).
- **No button hints**: no controller button pictures on any page; Settings › Misc has a "Controller and remote" manual (docs/CONTROLLERS.md).
- **Focus rings**: a primary button's ring is the text colour (it was the accent, the same as its fill, so it could not be seen). A list that gets the focus from the D-pad lights its first entry.

Pictures at every size: `tests/gallery/all-sizes.sh <build> <out> [1]` (1 renders as if a gamepad were connected) runs `ui_gallery` at the 11 sizes of `interfaceFollowsTheWindow`, an Android TV (960 x 540 at 2x) and a phone both ways. `CJ_GALLERY_LAYOUT=phone|tv` and `CJ_GALLERY_PAD=1` pick the layout and a connected pad for one run.

To undo PR A's shell alone, revert its commits; the C++ link objects (`session`, `browser`, `preferences`, ...) are untouched, `input` is new.

## The pages in the Gallery look (PR B, 2026-12-13)

Every size still goes through `Theme.s()`; the C++ objects the pages bind to are unchanged.

- Theme: `fill`, `fillHover`, `fillPressed` (filled pills) and `card` (a row a shade above the page), `cardRadius` 14, page titles 34, poster corners 12.
- Buttons, drop-downs, text fields and chips are filled pills with no outline; the keyboard ring stays. A picked chip is in the text colour. A drop-down can show a muted `label` before its value ("Genre  All genres").
- Home: the title's wide art (else its poster, blurred) runs up behind the header, the TV tabs and out over the page margins (`Pages.bleedTop`, `Pages.bleedSide`), and scrolls away with the page. Up Next is a row of 16:9 cards with a progress bar. A phone held upright gets a rounded card with a play button instead.
- Details: the same art behind the header; with wide art the poster is left out on desktop and TV.
- Discover: type chips and filters on one line from 1000 x scale; below that the filters get their own line, still one row. A phone held upright: a Filters button and a sheet of pills (add-on, list, genre), the year as a drop-down.
- Library: type chips, Sort on the right, a grid of what is saved.
- Settings: categories on the left and the picked one's rows as big cards on the right (720 x scale and up); narrower, a list of category cards that open one at a time, with "All settings" to go back. Settings opens at Appearance. A whole switch row is its target.
- Lists (streams, episodes, add-ons, folders, downloads) are cards with a gap. The phone tab bar floats as a pill.
- `tests/gallery/ui_gallery` also shoots Downloads, Add-ons, Local, a Settings category, Open a link and (phone upright) the Filters sheet.

## The player in the Gallery look (PR C, 2026-12-14)

Mock-ups 13 to 17 (`all-windows/{pc,phone,tv}`), built on the same `session` and `browser` objects; every size goes through `Theme.s()`, the bigger phone and TV sizes through `Theme.big`. All cards are `PlayerPanel`s placed by `ControlBar.Card`: on a computer they float over their own button (`cardX`), on a TV they sit at the right above the button row, on a phone they are sheets (sideways: full height at the side; upright: from the picture's foot, `ControlBar.sheetTop`, to the bottom).

- **Computer** (`desktop`): the bar Tomer has (play, next, chapters, time, seek, then episodes just left of the speaker, subtitles, gear, full screen). Next is the next chapter, or with no chapters the next episode's streams. The speaker opens a narrow card with the level in % and an accent knob, 0 to 150 % (no mute button; M and the wheel still work).
- **Phone** (`phone`): a top row of dark discs (Back, X, the title and "S2 · E4 · Title", then subtitles, settings, rotate); big back 10 / play / forward 10 in the middle, all dark discs (Play too, not white: Tomer, 2026-12-15); times beside the seek bar; Episodes, Chapters and Next (the next chapter, or with none the next episode) at the left; the volume button at the right that steps muted, 100 % and 150 % (150 % fills it with the accent). Rotate steps turn with the phone, fixed sideways, fixed upright (`playWay` auto, landscape, portrait; Material `screen_rotation` icon, Apache 2.0, in THIRD_PARTY_NOTICES). Upright, the picture is a 16:9 strip under the top row on the app's dark colour and the controls sit under it (mock-up 13d); the top row and middle buttons stay while a sheet is open.
- **TV** (`tv`): the title and "Chapter 3 · The Pier" over a white seek line with the time in a bubble and the time left under its right end; a centred row of discs and labelled pills (back 10, play, forward 10, Audio & subtitles, Chapters or Episodes, settings, the same volume button as a phone). The ringed control turns white (PR B's TV focus); Play is a dark disc like the rest, white only when ringed (Tomer, 2026-12-15); no pad hints. Every player control lights up the same way under the remote (white with dark words: cards' pills, rows, sliders, X; `Theme.playerFocus`); a picked pill is the accent on every platform, as the pages' chips. The corner holds X alone (no Back). Pages: Back is a disc left of the tabs on a page reached from another; the tab row stops at its ends (`keepsRow`); a Home row ends in a See all tile. Left and Right stay in their row (InputRouter score).
- **Audio & subtitles**: Subtitles, Style and Audio tabs as pills; each track shows its format on the right (`SRT`, `5.1 · E-AC-3`, from mpv's codec and `demux-channel-count`); under the list a Timing row, Earlier / value / Later / Reset in 0.1 s steps, for the subtitle delay on Subtitles and the audio delay on Audio (the audio delay lives only here).
- **Playback settings** (phone and TV: Player settings): Speed (0.5 to 2×) and Picture (Original, Crop to screen, Fit to screen) each one line of equal pills at every size (`PlayerPill.fitText` shrinks the words before they would wrap), then More picture settings (aspect, crop, upscale to and the five sliders), Upscaler and Stats for nerds. A computer adds Take Screenshot, Keyboard Shortcuts and All Settings.
- **Episodes** (`EpisodesPanel.qml`, now a card of the bar): the season as a drop-down, each episode with its still (`VideoEntry.thumbnail`), runtime, and "Playing · N min left" on the one playing; picking one lists its streams in the same card.
- **Seek bar**: each chapter after the first is a thin gap cut in the bar (all platforms; a hairline when pieces average under 16 x scale), not a tick over it (Tomer, 2026-12-15, a file with 100 chapters).
- **Chapters**: "N. Title" with the start time, the one playing filled. **Stats** (`StatsOverlay.qml`): two columns, names left and values right, in a monospace font.
- **Icons**: the full-volume speaker's outer wave stayed past the 24 grid and was cut; it is `M19.5 4q6 8 0 16` now. `tst_ui::iconsStayInsideTheirSquare` draws every icon ten times its size and fails if anything lights up outside its square.
- `CJ_GALLERY_ONLY=player ui_gallery` shoots only the player: the bar, volume, both track tabs, settings, picture, chapters, stats, and a show with its episodes.

## The startup screen and logo in the Gallery look (PR D, 2026-12-21)

- **First-run screen** (`PrivacyScreen.qml`, mock-ups start-1..3): logo and name, "Before you start" (32 x scale, 34 on a TV, 36 on a phone), then one card per choice: Play torrents first ("Needed to play torrent streams and downloads. Only play media you have the rights to.", `Notices.torrentsStartup`), the built-in add-ons (on), DHT, public trackers, port forwarding, finding streams automatically. Every torrent switch starts off. Uploading to peers is no longer asked here: it stays off and is in Settings only; an install asked again keeps its earlier upload answer. A click anywhere on a card flips its switch.
- **Turn all on** (`privacyTurnAllOn`), a filled secondary pill, beside "Continue with these choices"; it turns every switch on and does not continue. Under 560 x scale (and on a phone) the two buttons stack full width, Continue at the bottom.
- **TV**: the focused card turns bright with dark words (1.03 x), as Settings rows; Start on a gamepad continues (`input` action `menu` in the pages). No button hints (docs/CONTROLLERS.md).
- The screen scrolls when it does not fit (10 to 15 inch, phones, Android TV); it fits whole at 24 inch and up.
- **Logo**: Tomer's fixed master (blank areas in the face and outline filled black) in `packaging/icons/logo-1024.png`. `make-icons.py` now also makes the Android launcher icons and the logo half of the Android TV banner.

Pictures: `CJ_GALLERY_ONLY=startup tests/gallery/all-sizes.sh <build> <out>` (`startup`, `startup-bottom` when it scrolls, `startup-all-on`).

## Files touched

| File | Lines (+/-) | Lines with Theme.s() | Commits |
|---|---|---:|---|
| `src/app/Preferences.cpp` | +18 / -0 | 0 | af539e2, 4e93112 |
| `src/app/Preferences.h` | +9 / -0 | 0 | af539e2, 4e93112 |
| `src/ui/AddonsPage.qml` | +23 / -23 | 23 | b4b1006 |
| `src/ui/AppButton.qml` | +7 / -7 | 7 | 26f3016 |
| `src/ui/AppCombo.qml` | +10 / -10 | 10 | 26f3016 |
| `src/ui/AppField.qml` | +8 / -8 | 8 | 26f3016 |
| `src/ui/AppSwitch.qml` | +7 / -7 | 7 | 26f3016 |
| `src/ui/BarButton.qml` | +4 / -4 | 4 | 5ae5c3a |
| `src/ui/Chip.qml` | +4 / -4 | 4 | 26f3016 |
| `src/ui/ContinueWatching.qml` | +9 / -9 | 9 | 5eb7b75 |
| `src/ui/ControlBar.qml` | +69 / -69 | 69 | 5ae5c3a |
| `src/ui/CornerMask.qml` | +1 / -1 | 1 | 5ae5c3a |
| `src/ui/DetailPage.qml` | +7 / -7 | 7 | b4b1006 |
| `src/ui/DiscoverPage.qml` | +36 / -22 | 13 | b4b1006, 8328e78 |
| `src/ui/DownloadsPage.qml` | +17 / -17 | 17 | b4b1006 |
| `src/ui/EpisodesPanel.qml` | +8 / -8 | 8 | 5ae5c3a |
| `src/ui/FoldersPage.qml` | +11 / -11 | 11 | b4b1006 |
| `src/ui/HomePage.qml` | +25 / -22 | 22 | 5eb7b75, 1226c16 |
| `src/ui/Icon.qml` | +1 / -1 | 1 | 26f3016 |
| `src/ui/IconButton.qml` | +6 / -6 | 6 | 26f3016 |
| `src/ui/LibraryPage.qml` | +7 / -7 | 7 | b4b1006 |
| `src/ui/LinkPopup.qml` | +6 / -6 | 6 | fac507f |
| `src/ui/Main.qml` | +75 / -25 | 25 | ccd8140, c8bef7b, fac507f, 73060c0, d7bf3bf |
| `src/ui/NavButton.qml` | +32 / -11 | 12 | 2c84e19, 8bcb8b6, 43c8324 |
| `src/ui/Pages.qml` | +64 / -42 | 38 | 2c84e19, 8bcb8b6 |
| `src/ui/PanelChoices.qml` | +8 / -8 | 8 | 5ae5c3a |
| `src/ui/PanelRow.qml` | +12 / -12 | 12 | 5ae5c3a |
| `src/ui/PlayerPanel.qml` | +12 / -12 | 12 | 5ae5c3a |
| `src/ui/PosterRow.qml` | +8 / -8 | 8 | 5eb7b75 |
| `src/ui/PosterTile.qml` | +5 / -5 | 5 | 5eb7b75 |
| `src/ui/PrivacyScreen.qml` | +18 / -18 | 18 | fac507f |
| `src/ui/PrivacySettings.qml` | +1 / -1 | 1 | d35947a |
| `src/ui/RoundedArtwork.qml` | +67 / -13 | 1 | 26f3016, bd5e9e0 |
| `src/ui/README.md` | +9 / -0 | 0 | 764f881 |
| `src/ui/RowItem.qml` | +8 / -5 | 7 | 26f3016 |
| `src/ui/SearchPage.qml` | +12 / -12 | 12 | b4b1006 |
| `src/ui/SectionLabel.qml` | +2 / -2 | 2 | 2c84e19 |
| `src/ui/SettingActions.qml` | +1 / -1 | 1 | d35947a |
| `src/ui/SettingChoice.qml` | +1 / -1 | 1 | d35947a |
| `src/ui/SettingNote.qml` | +2 / -2 | 2 | d35947a |
| `src/ui/SettingRow.qml` | +7 / -7 | 7 | d35947a |
| `src/ui/SettingsGroup.qml` | +10 / -10 | 10 | d35947a |
| `src/ui/SettingsPanel.qml` | +53 / -42 | 42 | d35947a, fae28df, a27c8d4 |
| `src/ui/ShortcutsOverlay.qml` | +20 / -20 | 20 | 5ae5c3a |
| `src/ui/StatsOverlay.qml` | +4 / -4 | 4 | 5ae5c3a |
| `src/ui/StreamList.qml` | +10 / -10 | 10 | b4b1006 |
| `src/ui/StreamsPage.qml` | +1 / -1 | 1 | b4b1006 |
| `src/ui/SubtitlePreview.qml` | +2 / -2 | 2 | d35947a |
| `src/ui/SubtitleSettings.qml` | +3 / -3 | 3 | d35947a |
| `src/ui/Theme.qml` | +21 / -12 | 0 | 8e2f1e0, 3140bad |
| `src/ui/Toast.qml` | +4 / -4 | 4 | fac507f |
| `src/ui/TorrentPermissions.qml` | +1 / -1 | 1 | d35947a |
| `src/ui/TorrentStorageSettings.qml` | +3 / -3 | 3 | d35947a |
| `tests/tst_app.cpp` | +10 / -0 | 0 | af539e2, 4e93112 |
| `tests/tst_ui.cpp` | +118 / -0 | 0 | 100901f, f9a5921, 3eb622f, 43c8324 |

`docs/GUI_SCALING.md` (this file) and the screenshots in `docs/images/gui-scaling/` come from the docs commits.

## The commits

One concern per commit, oldest first. "Alone" says whether that commit can be reverted by itself while the others stay.

| # | Commit | What it does | Revert alone? |
|---:|---|---|---|
| 1 | `8e2f1e0` | Theme: adds `scale` and `s()`; Theme's own type sizes, radii, poster sizes, control height and side bar width go through `s()` | No: last, after everything else (all of it calls `Theme.s`) |
| 2 | `af539e2` | Preferences: the `ui/interfaceSize` setting, and its check in `tst_app` | No: after `4e93112` (same lines), and after `c8bef7b`, `fae28df` (they read it) |
| 3 | `ccd8140` | The window opens inside the screen's free area, centered | Yes (then drop `m_window->resize(1280, 720)` in `tst_ui` if you want the test as it was) |
| 4 | `c8bef7b` | `Main.qml` sets `Theme.scale` (Auto or the setting) | No: after `d7bf3bf` and `73060c0` (same lines) |
| 5 | `2c84e19` | Side bar, page header, section labels | No: after `8bcb8b6` (same lines) |
| 6 | `26f3016` | Shared buttons, fields, switches, chips, icons, list rows | Yes |
| 7 | `5eb7b75` | Home, poster rows, Continue Watching | No: after `1226c16` (same line) |
| 8 | `b4b1006` | Search, Discover, details, ways to play, Library, Add-ons, Local, Downloads | Yes |
| 9 | `d35947a` | Settings page | Yes |
| 10 | `5ae5c3a` | Player control bar, its panels, episodes list, stats and shortcuts | Yes |
| 11 | `fac507f` | `Main.qml` overlays (messages, error banner, badge, Back/Close), link pop-up, first-run screen | Yes |
| 12 | `fae28df` | Settings > Appearance > Interface size | No: after `a27c8d4` (same lines) |
| 13 | `100901f` | `tst_ui`: the window opens at 1280 x 720 in the test; the size test | No: after `f9a5921` (same lines) |
| 14 | `1226c16` | Shorter hero on short windows | Yes |
| 15 | `3140bad` | Corrects a comment in Theme (1280 x 760 to 1280 x 720) | Yes |
| 16 | `aceb905` | `docs/GUI_SCALING.md`, first version | No: after the later docs commits |
| 17 | `d87f0d5` | First six screenshots | No: after `79764d2` (which already removed them) |
| 18 | `631ecf4` | Doc shows the screenshots | Yes |
| 19 | `4e93112` | Preferences: `tv`, `175`, `200`, `250` accepted | Yes (Settings then offers values it refuses: revert `a27c8d4` too) |
| 20 | `73060c0` | Auto may grow the window part to 2.0 (was 1.5) | Yes |
| 21 | `d7bf3bf` | On a TV of 45 inch or more, Auto is 1.6 times larger; the `tv` setting | Yes |
| 22 | `a27c8d4` | Settings offers TV and 175/200/250% | Yes |
| 23 | `8bcb8b6` | Icons-only side bar in narrow windows | Yes (`tst_ui` then expects the wrong widths: revert `f9a5921` too) |
| 24 | `f9a5921` | `tst_ui`: 11 inch, 4K and TV sizes; icons-only side bar widths | Yes |
| 25 | `79764d2` | Replaces the screenshots with the eleven-size set | Yes |
| 26 | `ca5ce6f` | `docs/GUI_SCALING.md` for the TV and narrow-window work | Yes |
| 27 | `bd5e9e0` | Posters keep their picture while resizing (double-buffered `RoundedArtwork`) | Yes (then revert `3eb622f` too: its resize test reads the new properties) |
| 28 | `8328e78` | Discover's filters on one row | Yes (then revert `3eb622f` too: it looks for `filterRow`) |
| 29 | `3eb622f` | `tst_ui`: posters stay shown during a resize; filters fit one row | Yes |
| 30 | `764f881` | `src/ui/README.md`: the sizing rules for later GUI work | Yes |
| 31 | `43c8324` | `tst_ui`: side bar names are never cut off from 853 to 1600 px wide | Yes |
| 32 | `1e84f8a` | `docs/GUI_SCALING.md` for commits 27 to 31 | Yes |
| 33 | `5da2b23` | `tests/gallery/ui_gallery`: pictures with a made-up catalog, at real pixels | Yes |
| 34 | `05d6d18` | TV: the page laid out as at 1280 x 720 and stretched (was 1.6 times Auto) | Yes (restores 1.6 x Auto; `tst_ui`'s TV rows then need the old scales) |
| 35 | `d432abc` | Replaces the pictures with the `ui_gallery` set (JPEG) | Yes |
| 36 | (this doc's update) | `docs/GUI_SCALING.md` for commits 33 to 35 | Yes |

The hashes are the ones on the branch. If the PR is squash-merged or rebased they change; find a commit by its subject with `git log --oneline --grep "<subject words>"`.

## How to undo it

**Without touching code.** Settings > Appearance > Interface size > 100% puts every size back to what it was. Five changes stay: the window opens centered inside the free screen area, the hero is shorter on windows under about 600 px of page height, the side bar keeps only its icons in windows under 1100 px wide, posters keep their picture while resizing, and Discover's filters stay on one row.

**All of it, if the PR was merged with a merge commit.**

```sh
git revert -m 1 <merge commit>
```

**All of it, if the PR was squash-merged.**

```sh
git revert <squash commit>
```

**All of it, commit by commit.** Git reverts a range newest first by itself. With the branch's last commit as `<last>`:

```sh
git revert --no-edit 78dce58..<last>
```

Checked on the branch: the chain applies without conflicts and leaves the tree identical to `78dce58`. After a rebase onto main, use the new hash of the commit before "Theme: add an interface scale" in place of `78dce58`.

**One part.** Revert its commit from the table. For example, to keep the scaling but go back to the window opening at a fixed 1280 x 720: `git revert ccd8140` and drop the `m_window->resize(1280, 720)` line it made necessary in `tst_ui`'s `initTestCase`. To go back to the first TV rule (1.6 times Auto): `git revert 05d6d18`. To drop the TV size altogether: also `git revert d7bf3bf` (the TV choice in Settings then acts like Auto). To go back to the side bar with names at every width: `git revert 8bcb8b6`, then adjust the expected widths in `tst_ui` (`f9a5921`). To go back to the old poster image or the wrapping filters: `git revert 3eb622f bd5e9e0` or `git revert 3eb622f 8328e78`.

**By hand, for one file.** The appendix below lists every changed line with its old and new text. Each `Theme.s(n)` holds the old number `n`, so `sed -E 's/Theme\.s\(([0-9]+)\)/\1/g' <file>` turns a file back into fixed sizes. Check the six changes in "Changes outside plain scaling" by hand, since that command does not undo them.

After any revert, build and run `tst_ui` (`QT_QPA_PLATFORM=offscreen ctest --test-dir build -R tst_ui`). It fails on any QML warning, which catches a `Theme.s` left calling a `Theme` that no longer has it.

## Screenshots

Before (base `78dce58`) and after, in a maximized window at each size, at the screen's real pixel count (the display scaling is applied, so a 14 inch 1080p laptop's picture is 1920 px wide). Pictures wider than 1920 px are scaled down to 1920. `tests/gallery/ui_gallery` took them against a made-up add-on: invented titles with drawn posters, not real films.

**10 inch, 1280 x 800 at 150% (window 853 x 454): icons-only side bar**

Before:

![10 inch, 1280 x 800 at 150% (window 853 x 454): icons-only side bar, before](images/gui-scaling/10in-home-before.jpg)

After:

![10 inch, 1280 x 800 at 150% (window 853 x 454): icons-only side bar, after](images/gui-scaling/10in-home-after.jpg)

Discover, before and after:

![10 inch, 1280 x 800 at 150% (window 853 x 454): icons-only side bar, Discover before](images/gui-scaling/10in-discover-before.jpg)

![10 inch, 1280 x 800 at 150% (window 853 x 454): icons-only side bar, Discover after](images/gui-scaling/10in-discover-after.jpg)

**11.6 inch, 1366 x 768 at 100% (1366 x 689)**

Before:

![11.6 inch, 1366 x 768 at 100% (1366 x 689), before](images/gui-scaling/11in-home-before.jpg)

After:

![11.6 inch, 1366 x 768 at 100% (1366 x 689), after](images/gui-scaling/11in-home-after.jpg)

**13 inch, 1920 x 1200 at 150% (1280 x 721)**

Before:

![13 inch, 1920 x 1200 at 150% (1280 x 721), before](images/gui-scaling/13in-home-before.jpg)

After:

![13 inch, 1920 x 1200 at 150% (1280 x 721), after](images/gui-scaling/13in-home-after.jpg)

**14 inch, 1920 x 1080 at 150% (1280 x 641)**

Before:

![14 inch, 1920 x 1080 at 150% (1280 x 641), before](images/gui-scaling/14in-home-before.jpg)

After:

![14 inch, 1920 x 1080 at 150% (1280 x 641), after](images/gui-scaling/14in-home-after.jpg)

Discover, before and after:

![14 inch, 1920 x 1080 at 150% (1280 x 641), Discover before](images/gui-scaling/14in-discover-before.jpg)

![14 inch, 1920 x 1080 at 150% (1280 x 641), Discover after](images/gui-scaling/14in-discover-after.jpg)

**15.6 inch, 1920 x 1080 at 125% (1536 x 785)**

Before:

![15.6 inch, 1920 x 1080 at 125% (1536 x 785), before](images/gui-scaling/15in-home-before.jpg)

After:

![15.6 inch, 1920 x 1080 at 125% (1536 x 785), after](images/gui-scaling/15in-home-after.jpg)

**24 inch, 1920 x 1080 at 100% (1920 x 1001)**

Before:

![24 inch, 1920 x 1080 at 100% (1920 x 1001), before](images/gui-scaling/24in-home-before.jpg)

After:

![24 inch, 1920 x 1080 at 100% (1920 x 1001), after](images/gui-scaling/24in-home-after.jpg)

**27 inch, 2560 x 1440 at 100% (2560 x 1361)**

Before:

![27 inch, 2560 x 1440 at 100% (2560 x 1361), before](images/gui-scaling/27in-home-before.jpg)

After:

![27 inch, 2560 x 1440 at 100% (2560 x 1361), after](images/gui-scaling/27in-home-after.jpg)

**32 inch 4K, 3840 x 2160 at 100% (3840 x 2081)**

Before:

![32 inch 4K, 3840 x 2160 at 100% (3840 x 2081), before](images/gui-scaling/32in-home-before.jpg)

After:

![32 inch 4K, 3840 x 2160 at 100% (3840 x 2081), after](images/gui-scaling/32in-home-after.jpg)

**TV, 4K at 300% (1280 x 641), scale 0.9**

Before:

![TV, 4K at 300% (1280 x 641), scale 0.9, before](images/gui-scaling/tv4k-300-home-before.jpg)

After:

![TV, 4K at 300% (1280 x 641), scale 0.9, after](images/gui-scaling/tv4k-300-home-after.jpg)

**TV, 1080p at 100% (1920 x 1001), scale 1.4**

Before:

![TV, 1080p at 100% (1920 x 1001), scale 1.4, before](images/gui-scaling/tv1080-home-before.jpg)

After:

![TV, 1080p at 100% (1920 x 1001), scale 1.4, after](images/gui-scaling/tv1080-home-after.jpg)

Discover, before and after:

![TV, 1080p at 100% (1920 x 1001), scale 1.4, Discover before](images/gui-scaling/tv1080-discover-before.jpg)

![TV, 1080p at 100% (1920 x 1001), scale 1.4, Discover after](images/gui-scaling/tv1080-discover-after.jpg)

**TV, 4K at 150% (2560 x 1361), scale 1.9**

Before:

![TV, 4K at 150% (2560 x 1361), scale 1.9, before](images/gui-scaling/tv4k-150-home-before.jpg)

After:

![TV, 4K at 150% (2560 x 1361), scale 1.9, after](images/gui-scaling/tv4k-150-home-after.jpg)

The small black triangle near the top of some pictures is a leftover of Qt's software renderer, which the picture tool uses; the app on a GPU does not draw it.

The images are added by their own commit, so they can be dropped without touching the rest (`git rm -r docs/images/gui-scaling`).

The full sets (Home, Home scrolled to the add-on rows, Discover and Settings at every size, before and after, as PNG) are in the project's files under `screenshots/gui-scaling-2026-11-30/`. To make them again, build `ui_gallery` and run it once per size, for example:

```sh
QT_QPA_PLATFORM=offscreen QT_SCALE_FACTOR=1.5 CJ_GALLERY_OUT=shots \
CJ_GALLERY_SIZE=14in,1280,641,auto build/tests/gallery/ui_gallery
```

For "before", copy `tests/gallery/` into a checkout of `78dce58`, add `add_subdirectory(gallery)` to its `tests/CMakeLists.txt` and build it there.

## Appendix: every changed line

Generated from `git show` for each commit. "Line" is the line number after the change. Lines that only moved or were added have "(new)" or "(taken out)" on one side.

### `8e2f1e0` Theme: add an interface scale and route its sizes through it


`src/ui/Theme.qml`

| Line | Before | After |
|---:|---|---|
| 107 | (new) | `// Interface size. Every size in the UI is written for a window of about` |
| 108 | (new) | `// 1280 x 760 (logical pixels, after the system's display scaling) and` |
| 109 | (new) | `// goes through s(), so the whole interface grows and shrinks together.` |
| 110 | (new) | `// Main.qml sets 'scale' from the window size, or from Settings >` |
| 111 | (new) | `// Appearance > Interface size. 1 = the sizes as written. See` |
| 112 | (new) | `// docs/GUI_SCALING.md.` |
| 113 | (new) | `property real scale: 1` |
| 114 | (new) | `function s(n) { return Math.round(n * scale) }` |
| 117 | `readonly property int pageTitleSize: 30` | `readonly property int pageTitleSize: s(30)` |
| 118 | `readonly property int headingSize: 19` | `readonly property int headingSize: s(19)` |
| 119 | `readonly property int bodySize: 15` | `readonly property int bodySize: s(15)` |
| 120 | `readonly property int smallSize: 13` | `readonly property int smallSize: s(13)` |
| 122 | `readonly property int radius: 6` | `readonly property int radius: s(6)` |
| 123 | `readonly property int posterRadius: 10` | `readonly property int posterRadius: s(10)` |
| 124 | `readonly property int posterGlowSpread: 14` | `readonly property int posterGlowSpread: s(14)` |
| 125 | `readonly property int posterGlowGutter: posterGlowSpread + 2` | `readonly property int posterGlowGutter: posterGlowSpread + s(2)` |
| 126 | `readonly property int controlHeight: 38` | `readonly property int controlHeight: s(38)` |
| 127 | `readonly property int sideBarWidth: 184` | `readonly property int sideBarWidth: s(184)` |
| 128 | `readonly property int posterWidth: 150` | `readonly property int posterWidth: s(150)` |
| 129 | `readonly property int posterGap: 15` | `readonly property int posterGap: s(15)` |

### `af539e2` Preferences: remember the interface size (auto or a fixed percent)


`src/app/Preferences.cpp`

| Line | Before | After |
|---:|---|---|
| 45 | (new) | `const QString kInterfaceSize = QStringLiteral("ui/interfaceSize");` |
| 46 | (new) | `const QStringList kInterfaceSizes = {QStringLiteral("auto"), QStringLiteral("90"), QStringLiteral("100"),` |
| 47 | (new) | `QStringLiteral("115"), QStringLiteral("130"), QStringLiteral("150")};` |
| 142 | (new) | `{` |
| 143 | (new) | `const QString size = value(kInterfaceSize, QStringLiteral("auto")).toString();` |
| 144 | (new) | `m_interfaceSize = kInterfaceSizes.contains(size) ? size : QStringLiteral("auto");` |
| 145 | (new) | `}` |
| 374 | (new) | `void Preferences::setInterfaceSize(const QString& size)` |
| 375 | (new) | `{` |
| 376 | (new) | `if (!kInterfaceSizes.contains(size) \|\| size == m_interfaceSize)` |
| 377 | (new) | `return;` |
| 378 | (new) | `m_interfaceSize = size;` |
| 379 | (new) | `m_storage.setSetting(kInterfaceSize, size);` |
| 380 | (new) | `emit interfaceSizeChanged();` |
| 381 | (new) | `}` |

`src/app/Preferences.h`

| Line | Before | After |
|---:|---|---|
| 52 | (new) | `// How big the whole interface is: "auto" (follows the window's size) or a` |
| 53 | (new) | `// fixed percent ("90", "100", "115", "130", "150"). See docs/GUI_SCALING.md.` |
| 54 | (new) | `Q_PROPERTY(QString interfaceSize READ interfaceSize WRITE setInterfaceSize NOTIFY interfaceSizeChanged)` |
| 101 | (new) | `QString interfaceSize() const { return m_interfaceSize; }` |
| 102 | (new) | `void setInterfaceSize(const QString& size);` |
| 141 | (new) | `void interfaceSizeChanged();` |
| 168 | (new) | `QString m_interfaceSize = QStringLiteral("auto");` |

`tests/tst_app.cpp`

| Line | Before | After |
|---:|---|---|
| 243 | (new) | `QCOMPARE(p.interfaceSize(), QStringLiteral("auto"));` |
| 244 | (new) | `p.setInterfaceSize(QStringLiteral("130"));` |
| 245 | (new) | `QCOMPARE(p.interfaceSize(), QStringLiteral("130"));` |
| 246 | (new) | `p.setInterfaceSize(QStringLiteral("999"));   // not a size` |
| 247 | (new) | `QCOMPARE(p.interfaceSize(), QStringLiteral("130"));` |
| 248 | (new) | `p.setInterfaceSize(QStringLiteral("auto"));` |

### `ccd8140` Open the window inside the screen's free area, centered


`src/ui/Main.qml`

| Line | Before | After |
|---:|---|---|
| 13 | (new) | `// 1280 x 720, or less where the screen's free area is smaller (a 14 inch` |
| 14 | (new) | `// laptop at 150% has 1280 x 720 in all, before the taskbar and the title` |
| 15 | (new) | `// bar), placed in the middle of it. Was a fixed 1280 x 720 at the` |
| 16 | (new) | `// system's chosen spot, which ran under the taskbar on such screens.` |
| 17 | (new) | `// Set once when the window is made, so it keeps the size it is dragged to.` |
| 20 | (new) | `Component.onCompleted: {` |
| 21 | (new) | `const freeWidth = Math.min(Screen.desktopAvailableWidth, Screen.width)` |
| 22 | (new) | `const freeHeight = Math.min(Screen.desktopAvailableHeight, Screen.height)` |
| 23 | (new) | `if (freeWidth <= 0 \|\| freeHeight <= 0) return   // no screen known (tests)` |
| 24 | (new) | `width = Math.max(minimumWidth, Math.min(1280, freeWidth - 40))` |
| 25 | (new) | `height = Math.max(minimumHeight, Math.min(720, freeHeight - 80))` |
| 26 | (new) | `x = Screen.virtualX + Math.max(0, (freeWidth - width) / 2)` |
| 27 | (new) | `y = Screen.virtualY + Math.max(0, (freeHeight - height) / 2)` |
| 28 | (new) | `}` |

### `c8bef7b` Size the interface from the window (Auto), or from the setting


`src/ui/Main.qml`

| Line | Before | After |
|---:|---|---|
| 42 | (new) | `// Interface size (docs/GUI_SCALING.md). Auto: 1 in a 1280 x 720 window,` |
| 43 | (new) | `// the size everything was drawn for; smaller in smaller windows (down to` |
| 44 | (new) | `// 0.85, below which body text gets under 13 px) and larger in larger ones` |
| 45 | (new) | `// (up to 1.5, growing at 60% of the window's pace, so a big screen shows` |
| 46 | (new) | `// more, not only bigger).` |
| 47 | (new) | `// The smaller of the width and height ratios wins, so the pages fit both` |
| 48 | (new) | `// ways. Steps of 0.05: dragging the window's edge relays the pages out` |
| 49 | (new) | `// now and then, not on every pixel. Settings can fix it at a percent.` |
| 50 | (new) | `readonly property real fitScale: {` |
| 51 | (new) | `const ratio = Math.min(width / 1280, height / 720)` |
| 52 | (new) | `const grown = ratio > 1 ? 1 + (ratio - 1) * 0.6 : ratio` |
| 53 | (new) | `return Math.max(0.85, Math.min(1.5, Math.round(grown * 20) / 20))` |
| 54 | (new) | `}` |
| 55 | (new) | `Binding {` |
| 56 | (new) | `target: Theme` |
| 57 | (new) | `property: "scale"` |
| 58 | (new) | `value: preferences.interfaceSize === "auto" ? root.fitScale : Number(preferences.interfaceSize) / 100` |
| 59 | (new) | `}` |

### `2c84e19` Scale the side bar, page header and section labels


`src/ui/NavButton.qml`

| Line | Before | After |
|---:|---|---|
| 11 | `width: parent ? parent.width : 160` | `width: parent ? parent.width : Theme.s(160)` |
| 12 | `height: 44` | `height: Theme.s(44)` |
| 13 | `leftPadding: 14` | `leftPadding: Theme.s(14)` |
| 17 | `spacing: 12` | `spacing: Theme.s(12)` |
| 21 | `size: 19` | `size: Theme.s(19)` |
| 27 | `width: nav.availableWidth - 31` | `width: nav.availableWidth - Theme.s(31)` |
| 37 | `border.width: nav.visualFocus ? 2 : 0` | `border.width: nav.visualFocus ? Theme.s(2) : 0` |
| 41 | `x: 5` | `x: Theme.s(5)` |
| 43 | `width: 3` | `width: Theme.s(3)` |
| 44 | `height: 18` | `height: Theme.s(18)` |

`src/ui/Pages.qml`

| Line | Before | After |
|---:|---|---|
| 103 | `if (top < flick.contentY) flick.contentY = Math.max(0, top - 12)` | `if (top < flick.contentY) flick.contentY = Math.max(0, top - Theme.s(12))` |
| 105 | `flick.contentY = Math.min(flick.contentHeight - flick.height, top + item.height - flick.height + 12)` | `flick.contentY = Math.min(flick.contentHeight - flick.height, top + item.height - flick.height + Theme.s(12))` |
| 193 | `width: pages.width < 760 ? 132 : Theme.sideBarWidth` | `width: pages.width < Theme.s(760) ? Theme.s(132) : Theme.sideBarWidth` |
| 202 | `contentHeight: sideTop.implicitHeight + 22 + 8` | `contentHeight: sideTop.implicitHeight + Theme.s(22) + Theme.s(8)` |
| 208 | `x: 12; y: 22` | `x: Theme.s(12); y: Theme.s(22)` |
| 209 | `width: parent.width - 24` | `width: parent.width - Theme.s(24)` |
| 210 | `spacing: 4` | `spacing: Theme.s(4)` |
| 212 | `spacing: 10` | `spacing: Theme.s(10)` |
| 213 | `leftPadding: 2` | `leftPadding: Theme.s(2)` |
| 214 | `bottomPadding: 26` | `bottomPadding: Theme.s(26)` |
| 218 | `width: 36; height: 36` | `width: Theme.s(36); height: Theme.s(36)` |
| 219 | `sourceSize: Qt.size(72, 72)` | `sourceSize: Qt.size(Theme.s(72), Theme.s(72))` |
| 226 | `width: sideBar.width - 36 - 10 - 26` | `width: sideBar.width - Theme.s(36) - Theme.s(10) - Theme.s(26)` |
| 229 | `font.pixelSize: 16` | `font.pixelSize: Theme.s(16)` |
| 257 | `anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: 12; bottomMargin: 16 }` | `anchors { left: parent.left; right: parent.right; bottom: parent.bottom; margins: Theme.s(12); bottomMargin: Theme.s(16) }` |
| 258 | `spacing: 4` | `spacing: Theme.s(4)` |
| 264 | `height: nowColumn.implicitHeight + 20` | `height: nowColumn.implicitHeight + Theme.s(20)` |
| 265 | `radius: 8` | `radius: Theme.s(8)` |
| 270 | `anchors { left: parent.left; right: parent.right; top: parent.top; margins: 10 }` | `anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.s(10) }` |
| 271 | `spacing: 8` | `spacing: Theme.s(8)` |
| 277 | `font.pixelSize: 12` | `font.pixelSize: Theme.s(12)` |
| 285 | `font.pixelSize: 14` | `font.pixelSize: Theme.s(14)` |
| 294 | `spacing: 4` | `spacing: Theme.s(4)` |
| 299 | `height: 4` | `height: Theme.s(4)` |
| 300 | `radius: 2` | `radius: Theme.s(2)` |
| 305 | `radius: 2` | `radius: Theme.s(2)` |
| 314 | `font.pixelSize: 11` | `font.pixelSize: Theme.s(11)` |
| 337 | `leftPadding: 14` | `leftPadding: Theme.s(14)` |
| 340 | `font.pixelSize: 11` | `font.pixelSize: Theme.s(11)` |
| 350 | `leftMargin: pages.width < 760 ? 14 : 32; rightMargin: pages.width < 760 ? 14 : 32; topMargin: 22 }` | `leftMargin: pages.width < Theme.s(760) ? Theme.s(14) : Theme.s(32); rightMargin: pages.width < Theme.s(760) ? Theme.s(14) : Theme.s(32); topMargin: Theme.s(22) }` |
| 358 | `height: 44` | `height: Theme.s(44)` |
| 361 | `width: Math.max(0, headerTools.x - 16)` | `width: Math.max(0, headerTools.x - Theme.s(16))` |
| 362 | `spacing: 6` | `spacing: Theme.s(6)` |
| 375 | `width: parent.width - (backButton.visible ? backButton.width + 6 : 0)` | `width: parent.width - (backButton.visible ? backButton.width + Theme.s(6) : 0)` |
| 383 | `spacing: 4` | `spacing: Theme.s(4)` |
| 388 | `width: Math.min(290, content.width * 0.4)` | `width: Math.min(Theme.s(290), content.width * 0.4)` |
| 416 | `anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; topMargin: 18 }` | `anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; topMargin: Theme.s(18) }` |

`src/ui/SectionLabel.qml`

| Line | Before | After |
|---:|---|---|
| 11 | `topPadding: 14` | `topPadding: Theme.s(14)` |
| 12 | `bottomPadding: 6` | `bottomPadding: Theme.s(6)` |

### `26f3016` Scale the shared buttons, fields, switches, chips and icons


`src/ui/AppButton.qml`

| Line | Before | After |
|---:|---|---|
| 13 | `leftPadding: iconName !== "" && text !== "" ? 12 : 14` | `leftPadding: iconName !== "" && text !== "" ? Theme.s(12) : Theme.s(14)` |
| 14 | `rightPadding: 14` | `rightPadding: Theme.s(14)` |
| 18 | `readonly property real iconRoom: control.iconName !== "" ? 16 + (label.visible ? 8 : 0) : 0` | `readonly property real iconRoom: control.iconName !== "" ? Theme.s(16) + (label.visible ? Theme.s(8) : 0) : 0` |
| 20 | `implicitHeight: Math.max(16, label.implicitHeight)` | `implicitHeight: Math.max(Theme.s(16), label.implicitHeight)` |
| 26 | `size: 16` | `size: Theme.s(16)` |
| 44 | `implicitWidth: 40` | `implicitWidth: Theme.s(40)` |
| 48 | `border.width: control.visualFocus ? 2 : 1` | `border.width: control.visualFocus ? Theme.s(2) : 1` |

`src/ui/AppCombo.qml`

| Line | Before | After |
|---:|---|---|
| 10 | `leftPadding: 12` | `leftPadding: Theme.s(12)` |
| 11 | `rightPadding: 34` | `rightPadding: Theme.s(34)` |
| 22 | `x: control.width - width - 12` | `x: control.width - width - Theme.s(12)` |
| 25 | `size: 15` | `size: Theme.s(15)` |
| 29 | `implicitWidth: 140` | `implicitWidth: Theme.s(140)` |
| 32 | `border.width: control.visualFocus ? 2 : 1` | `border.width: control.visualFocus ? Theme.s(2) : 1` |
| 53 | `y: control.height + 4` | `y: control.height + Theme.s(4)` |
| 54 | `width: Math.max(control.width, 200)` | `width: Math.max(control.width, Theme.s(200))` |
| 55 | `height: Math.min(contentItem.implicitHeight + 8, control.Window.height - 40)` | `height: Math.min(contentItem.implicitHeight + Theme.s(8), control.Window.height - Theme.s(40))` |
| 56 | `padding: 4` | `padding: Theme.s(4)` |

`src/ui/AppField.qml`

| Line | Before | After |
|---:|---|---|
| 9 | `implicitHeight: Theme.controlHeight + 2` | `implicitHeight: Theme.controlHeight + Theme.s(2)` |
| 10 | `leftPadding: search ? 38 : 14` | `leftPadding: search ? Theme.s(38) : Theme.s(14)` |
| 11 | `rightPadding: 14` | `rightPadding: Theme.s(14)` |
| 18 | `implicitWidth: 200` | `implicitWidth: Theme.s(200)` |
| 19 | `radius: 7` | `radius: Theme.s(7)` |
| 21 | `border.width: control.activeFocus ? 2 : 1` | `border.width: control.activeFocus ? Theme.s(2) : 1` |
| 26 | `anchors { left: parent.left; leftMargin: 12; verticalCenter: parent.verticalCenter }` | `anchors { left: parent.left; leftMargin: Theme.s(12); verticalCenter: parent.verticalCenter }` |
| 28 | `size: 17` | `size: Theme.s(17)` |

`src/ui/AppSwitch.qml`

| Line | Before | After |
|---:|---|---|
| 7 | `implicitWidth: 40` | `implicitWidth: Theme.s(40)` |
| 8 | `implicitHeight: 24` | `implicitHeight: Theme.s(24)` |
| 11 | `implicitWidth: 38` | `implicitWidth: Theme.s(38)` |
| 12 | `implicitHeight: 22` | `implicitHeight: Theme.s(22)` |
| 17 | `border.width: control.visualFocus ? 2 : 1` | `border.width: control.visualFocus ? Theme.s(2) : 1` |
| 21 | `x: control.checked ? parent.width - width - 4 : 4` | `x: control.checked ? parent.width - width - Theme.s(4) : Theme.s(4)` |
| 23 | `width: 14; height: 14; radius: 7` | `width: Theme.s(14); height: Theme.s(14); radius: Theme.s(7)` |

`src/ui/Chip.qml`

| Line | Before | After |
|---:|---|---|
| 16 | `implicitHeight: 34` | `implicitHeight: Theme.s(34)` |
| 17 | `leftPadding: 14` | `leftPadding: Theme.s(14)` |
| 18 | `rightPadding: 14` | `rightPadding: Theme.s(14)` |
| 35 | `border.width: chip.visualFocus ? 2 : 1` | `border.width: chip.visualFocus ? Theme.s(2) : 1` |

`src/ui/Icon.qml`

| Line | Before | After |
|---:|---|---|
| 13 | `property real size: 20` | `property real size: Theme.s(20)` |

`src/ui/IconButton.qml`

| Line | Before | After |
|---:|---|---|
| 11 | `property real iconSize: 20` | `property real iconSize: Theme.s(20)` |
| 17 | `implicitWidth: 40` | `implicitWidth: Theme.s(40)` |
| 18 | `implicitHeight: 40` | `implicitHeight: Theme.s(40)` |
| 32 | `font.pixelSize: 12` | `font.pixelSize: Theme.s(12)` |
| 35 | `radius: 5` | `radius: Theme.s(5)` |
| 55 | `border.width: control.visualFocus ? 2 : 0` | `border.width: control.visualFocus ? Theme.s(2) : 0` |

`src/ui/RoundedArtwork.qml`

| Line | Before | After |
|---:|---|---|
| 61 | `height: 4` | `height: Theme.s(4)` |

`src/ui/RowItem.qml`

| Line | Before | After |
|---:|---|---|
| 13 | (new) | `// Qt's Basic style gives 12 and 8, unscaled.` |
| 14 | (new) | `padding: Theme.s(12)` |
| 15 | (new) | `verticalPadding: Theme.s(8)` |
| 17 | `spacing: 2` | `spacing: Theme.s(2)` |
| 23 | `font.pixelSize: 14` | `font.pixelSize: Theme.s(14)` |
| 32 | `font.pixelSize: 12` | `font.pixelSize: Theme.s(12)` |
| 39 | `width: Math.min(200, parent.width); height: 3; radius: 1` | `width: Math.min(Theme.s(200), parent.width); height: Theme.s(3); radius: 1` |
| 45 | `radius: 6` | `radius: Theme.s(6)` |

### `5eb7b75` Scale Home, the poster rows and Continue Watching


`src/ui/ContinueWatching.qml`

| Line | Before | After |
|---:|---|---|
| 13 | `property real tileWidth: 150` | `property real tileWidth: Theme.s(150)` |
| 35 | `implicitHeight: tileWidth * 1.5 + 68 + Theme.posterGlowGutter` | `implicitHeight: tileWidth * 1.5 + Theme.s(68) + Theme.posterGlowGutter` |
| 67 | `width: 48; height: 48; radius: 24` | `width: Theme.s(48); height: Theme.s(48); radius: Theme.s(24)` |
| 69 | `Icon { anchors.centerIn: parent; anchors.horizontalCenterOffset: 2; name: "play"; size: 20; color: "white" }` | `Icon { anchors.centerIn: parent; anchors.horizontalCenterOffset: Theme.s(2); name: "play"; size: Theme.s(20); color: "white" }` |
| 72 | `x: row.tileWidth - width - 4` | `x: row.tileWidth - width - Theme.s(4)` |
| 73 | `y: poster.topInset + 4` | `y: poster.topInset + Theme.s(4)` |
| 75 | `width: 32; height: 32` | `width: Theme.s(32); height: Theme.s(32)` |
| 77 | `iconSize: 15` | `iconSize: Theme.s(15)` |
| 80 | `background: Rectangle { radius: 16; color: parent.hovered ? "#e0000000" : "#a0000000" }` | `background: Rectangle { radius: Theme.s(16); color: parent.hovered ? "#e0000000" : "#a0000000" }` |

`src/ui/HomePage.qml`

| Line | Before | After |
|---:|---|---|
| 31 | `readonly property real columnsWidth: width - 14` | `readonly property real columnsWidth: width - Theme.s(14)` |
| 33 | `contentHeight: homeColumn.implicitHeight + 24` | `contentHeight: homeColumn.implicitHeight + Theme.s(24)` |
| 40 | `spacing: 26` | `spacing: Theme.s(26)` |
| 48 | `height: 250` | `height: Theme.s(250)` |
| 49 | `radius: 12` | `radius: Theme.s(12)` |
| 98 | `x: 24` | `x: Theme.s(24)` |
| 99 | `y: 22` | `y: Theme.s(22)` |
| 100 | `height: parent.height - 44` | `height: parent.height - Theme.s(44)` |
| 114 | `anchors { left: heroPoster.visible ? heroPoster.right : parent.left; leftMargin: heroPoster.visible ? 28 : 30; verticalCenter: parent.verticalCenter }` | `anchors { left: heroPoster.visible ? heroPoster.right : parent.left; leftMargin: heroPoster.visible ? Theme.s(28) : Theme.s(30); verticalCenter: parent.verticalCenter }` |
| 116 | `spacing: 4` | `spacing: Theme.s(4)` |
| 123 | `font.pixelSize: 34` | `font.pixelSize: Theme.s(34)` |
| 137 | `bottomPadding: 14` | `bottomPadding: Theme.s(14)` |
| 140 | `spacing: 8` | `spacing: Theme.s(8)` |
| 164 | `height: openColumn.implicitHeight + 48` | `height: openColumn.implicitHeight + Theme.s(48)` |
| 165 | `radius: 10` | `radius: Theme.s(10)` |
| 169 | `anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: 30 }` | `anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter; margins: Theme.s(30) }` |
| 170 | `spacing: 6` | `spacing: Theme.s(6)` |
| 171 | `Text { textFormat: Text.PlainText; text: "Watch something"; color: Theme.text; font.pixelSize: 26; font.weight: Font.Bold }` | `Text { textFormat: Text.PlainText; text: "Watch something"; color: Theme.text; font.pixelSize: Theme.s(26); font.weight: Font.Bold }` |
| 175 | `bottomPadding: 12` | `bottomPadding: Theme.s(12)` |
| 178 | `spacing: 8` | `spacing: Theme.s(8)` |
| 188 | `spacing: 12` | `spacing: Theme.s(12)` |
| 194 | `tileWidth: homeRows.count > 0 ? homeRows.itemAt(0).tileWidth - 2 : 148` | `tileWidth: homeRows.count > 0 ? homeRows.itemAt(0).tileWidth - Theme.s(2) : Theme.s(148)` |

`src/ui/PosterRow.qml`

| Line | Before | After |
|---:|---|---|
| 21 | `width: parent ? parent.width : 400` | `width: parent ? parent.width : Theme.s(400)` |
| 22 | `spacing: 12` | `spacing: Theme.s(12)` |
| 24 | `readonly property int columns: Math.max(2, Math.floor((width + Theme.posterGap) / (140 + Theme.posterGap)))` | `readonly property int columns: Math.max(2, Math.floor((width + Theme.posterGap) / (Theme.s(140) + Theme.posterGap)))` |
| 32 | `anchors { left: parent.left; right: seeAllButton.left; rightMargin: 12; verticalCenter: parent.verticalCenter }` | `anchors { left: parent.left; right: seeAllButton.left; rightMargin: Theme.s(12); verticalCenter: parent.verticalCenter }` |
| 41 | `spacing: 2` | `spacing: Theme.s(2)` |
| 43 | `Icon { anchors.verticalCenter: parent.verticalCenter; name: "chevronRight"; size: 14; color: Theme.link }` | `Icon { anchors.verticalCenter: parent.verticalCenter; name: "chevronRight"; size: Theme.s(14); color: Theme.link }` |
| 60 | `height: posterRow.tileWidth * 1.5 + 68 + Theme.posterGlowGutter` | `height: posterRow.tileWidth * 1.5 + Theme.s(68) + Theme.posterGlowGutter` |
| 78 | `posterWidth: posterRow.tileWidth - 2` | `posterWidth: posterRow.tileWidth - Theme.s(2)` |

`src/ui/PosterTile.qml`

| Line | Before | After |
|---:|---|---|
| 22 | `height: topInset + posterWidth * 1.5 + 58` | `height: topInset + posterWidth * 1.5 + Theme.s(58)` |
| 57 | `anchors { fill: parent; margins: 12 }` | `anchors { fill: parent; margins: Theme.s(12) }` |
| 74 | `border.width: 2` | `border.width: Theme.s(2)` |
| 96 | `anchors { top: art.bottom; topMargin: 8 }` | `anchors { top: art.bottom; topMargin: Theme.s(8) }` |
| 109 | `anchors { top: tileName.bottom; topMargin: 2 }` | `anchors { top: tileName.bottom; topMargin: Theme.s(2) }` |

### `b4b1006` Scale Search, Discover, details, ways to play, Library, Add-ons, Local and Downloads


`src/ui/AddonsPage.qml`

| Line | Before | After |
|---:|---|---|
| 20 | `spacing: 12` | `spacing: Theme.s(12)` |
| 27 | `spacing: 8` | `spacing: Theme.s(8)` |
| 30 | `width: parent.width - installButton.width - 8` | `width: parent.width - installButton.width - Theme.s(8)` |
| 47 | `height: visible ? consentColumn.implicitHeight + 24 : 0` | `height: visible ? consentColumn.implicitHeight + Theme.s(24) : 0` |
| 48 | `radius: 8` | `radius: Theme.s(8)` |
| 53 | `x: 12; y: 12` | `x: Theme.s(12); y: Theme.s(12)` |
| 54 | `width: parent.width - 24` | `width: parent.width - Theme.s(24)` |
| 55 | `spacing: 10` | `spacing: Theme.s(10)` |
| 61 | `font.pixelSize: 13` | `font.pixelSize: Theme.s(13)` |
| 65 | `spacing: 8` | `spacing: Theme.s(8)` |
| 80 | `Heading { text: "Installed add-ons"; topPadding: 6 }` | `Heading { text: "Installed add-ons"; topPadding: Theme.s(6) }` |
| 86 | `spacing: 6` | `spacing: Theme.s(6)` |
| 93 | `height: addonText.implicitHeight + 28` | `height: addonText.implicitHeight + Theme.s(28)` |
| 94 | `radius: 8` | `radius: Theme.s(8)` |
| 101 | `anchors { left: parent.left; right: addonButtons.left; verticalCenter: parent.verticalCenter; margins: 14 }` | `anchors { left: parent.left; right: addonButtons.left; verticalCenter: parent.verticalCenter; margins: Theme.s(14) }` |
| 102 | `spacing: 3` | `spacing: Theme.s(3)` |
| 131 | `anchors { fill: parent; margins: -3 }` | `anchors { fill: parent; margins: -Theme.s(3) }` |
| 134 | `radius: 3` | `radius: Theme.s(3)` |
| 135 | `border.width: 2` | `border.width: Theme.s(2)` |
| 143 | `spacing: 2` | `spacing: Theme.s(2)` |
| 148 | `spacing: 8` | `spacing: Theme.s(8)` |
| 163 | `anchors { right: parent.right; verticalCenter: parent.verticalCenter; margins: 12 }` | `anchors { right: parent.right; verticalCenter: parent.verticalCenter; margins: Theme.s(12) }` |
| 164 | `spacing: 4` | `spacing: Theme.s(4)` |

`src/ui/DetailPage.qml`

| Line | Before | After |
|---:|---|---|
| 69 | `spacing: 24` | `spacing: Theme.s(24)` |
| 72 | `width: 170; height: 255` | `width: Theme.s(170); height: Theme.s(255)` |
| 77 | `width: parent.width - (detailPoster.visible ? detailPoster.width + 24 : 0)` | `width: parent.width - (detailPoster.visible ? detailPoster.width + Theme.s(24) : 0)` |
| 78 | `spacing: 8` | `spacing: Theme.s(8)` |
| 94 | `spacing: 8` | `spacing: Theme.s(8)` |
| 132 | `anchors { left: parent.left; right: parent.right; top: detailHeader.bottom; bottom: parent.bottom; topMargin: 16 }` | `anchors { left: parent.left; right: parent.right; top: detailHeader.bottom; bottom: parent.bottom; topMargin: Theme.s(16) }` |
| 137 | `anchors { left: parent.left; right: parent.right; top: detailHeader.bottom; bottom: parent.bottom; topMargin: 16 }` | `anchors { left: parent.left; right: parent.right; top: detailHeader.bottom; bottom: parent.bottom; topMargin: Theme.s(16) }` |

`src/ui/DiscoverPage.qml`

| Line | Before | After |
|---:|---|---|
| 61 | `spacing: 12` | `spacing: Theme.s(12)` |
| 64 | `spacing: 6` | `spacing: Theme.s(6)` |
| 77 | `spacing: 8` | `spacing: Theme.s(8)` |
| 82 | `width: 190` | `width: Theme.s(190)` |
| 94 | `width: Math.min(340, Math.max(220, discoverPage.width * 0.32))` | `width: Math.min(Theme.s(340), Math.max(Theme.s(220), discoverPage.width * 0.32))` |
| 105 | `width: 180` | `width: Theme.s(180)` |
| 116 | `width: 150` | `width: Theme.s(150)` |
| 128 | `width: 240` | `width: Theme.s(240)` |
| 150 | `anchors { left: parent.left; right: parent.right; top: discoverBar.bottom; bottom: parent.bottom; topMargin: 18 }` | `anchors { left: parent.left; right: parent.right; top: discoverBar.bottom; bottom: parent.bottom; topMargin: Theme.s(18) }` |
| 151 | `readonly property int columns: Math.max(2, Math.floor((width - 14 + Theme.posterGap) / (140 + Theme.posterGap)))` | `readonly property int columns: Math.max(2, Math.floor((width - Theme.s(14) + Theme.posterGap) / (Theme.s(140) + Theme.posterGap)))` |
| 152 | `cellWidth: Math.floor((width - 26) / columns)` | `cellWidth: Math.floor((width - Theme.s(26)) / columns)` |
| 153 | `cellHeight: (cellWidth - Theme.posterGap) * 1.5 + 58 + 20` | `cellHeight: (cellWidth - Theme.posterGap) * 1.5 + Theme.s(58) + Theme.s(20)` |
| 173 | `footer: Muted { width: grid.width; height: browser.itemsLoading && browser.items.length > 0 ? 28 : 0; text: height > 0 ? "Loading more…" : "" }` | `footer: Muted { width: grid.width; height: browser.itemsLoading && browser.items.length > 0 ? Theme.s(28) : 0; text: height > 0 ? "Loading more…" : "" }` |

`src/ui/DownloadsPage.qml`

| Line | Before | After |
|---:|---|---|
| 13 | `spacing: 14` | `spacing: Theme.s(14)` |
| 15 | `spacing: 8` | `spacing: Theme.s(8)` |
| 57 | `spacing: 8` | `spacing: Theme.s(8)` |
| 70 | `height: rowColumn.implicitHeight + 24` | `height: rowColumn.implicitHeight + Theme.s(24)` |
| 71 | `radius: 8` | `radius: Theme.s(8)` |
| 73 | `border.width: ListView.isCurrentItem && downloadList.activeFocus ? 2 : 1` | `border.width: ListView.isCurrentItem && downloadList.activeFocus ? Theme.s(2) : 1` |
| 78 | `anchors { left: parent.left; leftMargin: 14; top: parent.top; topMargin: 14 }` | `anchors { left: parent.left; leftMargin: Theme.s(14); top: parent.top; topMargin: Theme.s(14) }` |
| 85 | `anchors { left: stateIcon.right; leftMargin: 12; right: rowTools.left; rightMargin: 12; top: parent.top; topMargin: 12 }` | `anchors { left: stateIcon.right; leftMargin: Theme.s(12); right: rowTools.left; rightMargin: Theme.s(12); top: parent.top; topMargin: Theme.s(12) }` |
| 86 | `spacing: 6` | `spacing: Theme.s(6)` |
| 99 | `height: 6` | `height: Theme.s(6)` |
| 100 | `radius: 3` | `radius: Theme.s(3)` |
| 105 | `radius: 3` | `radius: Theme.s(3)` |
| 123 | `anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }` | `anchors { right: parent.right; rightMargin: Theme.s(10); verticalCenter: parent.verticalCenter }` |
| 124 | `spacing: 10` | `spacing: Theme.s(10)` |
| 128 | `spacing: 8` | `spacing: Theme.s(8)` |
| 149 | `iconSize: 18` | `iconSize: Theme.s(18)` |
| 158 | `iconSize: 18` | `iconSize: Theme.s(18)` |

`src/ui/FoldersPage.qml`

| Line | Before | After |
|---:|---|---|
| 10 | `spacing: 14` | `spacing: Theme.s(14)` |
| 12 | `spacing: 8` | `spacing: Theme.s(8)` |
| 27 | `spacing: 8` | `spacing: Theme.s(8)` |
| 53 | `spacing: 6` | `spacing: Theme.s(6)` |
| 62 | `height: 52` | `height: Theme.s(52)` |
| 63 | `radius: 8` | `radius: Theme.s(8)` |
| 65 | `border.width: ListView.isCurrentItem && folderList.activeFocus ? 2 : 1` | `border.width: ListView.isCurrentItem && folderList.activeFocus ? Theme.s(2) : 1` |
| 67 | `Icon { id: folderIcon; anchors { left: parent.left; leftMargin: 14; verticalCenter: parent.verticalCenter } name: "local"; color: Theme.muted }` | `Icon { id: folderIcon; anchors { left: parent.left; leftMargin: Theme.s(14); verticalCenter: parent.verticalCenter } name: "local"; color: Theme.muted }` |
| 70 | `anchors { left: folderIcon.right; leftMargin: 12; right: removeFolder.left; rightMargin: 12; verticalCenter: parent.verticalCenter }` | `anchors { left: folderIcon.right; leftMargin: Theme.s(12); right: removeFolder.left; rightMargin: Theme.s(12); verticalCenter: parent.verticalCenter }` |
| 78 | `anchors { right: parent.right; rightMargin: 6; verticalCenter: parent.verticalCenter }` | `anchors { right: parent.right; rightMargin: Theme.s(6); verticalCenter: parent.verticalCenter }` |
| 80 | `iconSize: 17` | `iconSize: Theme.s(17)` |

`src/ui/LibraryPage.qml`

| Line | Before | After |
|---:|---|---|
| 11 | `readonly property int columns: Math.max(2, Math.floor((width - 14 + Theme.posterGap) / (140 + Theme.posterGap)))` | `readonly property int columns: Math.max(2, Math.floor((width - Theme.s(14) + Theme.posterGap) / (Theme.s(140) + Theme.posterGap)))` |
| 12 | `readonly property real cell: Math.floor((width - 14) / columns)` | `readonly property real cell: Math.floor((width - Theme.s(14)) / columns)` |
| 14 | `contentHeight: libraryGrid.y + libraryGrid.height + 24` | `contentHeight: libraryGrid.y + libraryGrid.height + Theme.s(24)` |
| 22 | `spacing: 12` | `spacing: Theme.s(12)` |
| 33 | `Item { width: 1; height: libraryContinue.count > 0 ? 8 : 0 }` | `Item { width: 1; height: libraryContinue.count > 0 ? Theme.s(8) : 0 }` |
| 46 | `anchors { left: parent.left; right: parent.right; top: libraryTop.bottom; topMargin: 12 }` | `anchors { left: parent.left; right: parent.right; top: libraryTop.bottom; topMargin: Theme.s(12) }` |
| 47 | `height: (cell - Theme.posterGap) * 1.5 + 68 + Theme.posterGlowGutter` | `height: (cell - Theme.posterGap) * 1.5 + Theme.s(68) + Theme.posterGlowGutter` |

`src/ui/SearchPage.qml`

| Line | Before | After |
|---:|---|---|
| 43 | `contentHeight: searchColumn.implicitHeight + 24` | `contentHeight: searchColumn.implicitHeight + Theme.s(24)` |
| 48 | `width: searchPage.width - 14` | `width: searchPage.width - Theme.s(14)` |
| 49 | `spacing: 22` | `spacing: Theme.s(22)` |
| 58 | `spacing: 6` | `spacing: Theme.s(6)` |
| 72 | `spacing: 8` | `spacing: Theme.s(8)` |
| 75 | `spacing: 10` | `spacing: Theme.s(10)` |
| 80 | `width: 220` | `width: Theme.s(220)` |
| 90 | `spacing: 6` | `spacing: Theme.s(6)` |
| 91 | `Muted { text: "Year"; height: 34; verticalAlignment: Text.AlignVCenter }` | `Muted { text: "Year"; height: Theme.s(34); verticalAlignment: Text.AlignVCenter }` |
| 115 | `width: 200` | `width: Theme.s(200)` |
| 122 | `spacing: 6` | `spacing: Theme.s(6)` |
| 124 | `Muted { text: "Search in"; height: 34; verticalAlignment: Text.AlignVCenter }` | `Muted { text: "Search in"; height: Theme.s(34); verticalAlignment: Text.AlignVCenter }` |

`src/ui/StreamList.qml`

| Line | Before | After |
|---:|---|---|
| 12 | `spacing: 8` | `spacing: Theme.s(8)` |
| 75 | `spacing: 6` | `spacing: Theme.s(6)` |
| 77 | `Muted { text: "Sort"; height: 40; verticalAlignment: Text.AlignVCenter; rightPadding: 4 }` | `Muted { text: "Sort"; height: Theme.s(40); verticalAlignment: Text.AlignVCenter; rightPadding: Theme.s(4) }` |
| 90 | `spacing: 6` | `spacing: Theme.s(6)` |
| 93 | `Muted { text: "Add-ons"; height: 40; verticalAlignment: Text.AlignVCenter; rightPadding: 4 }` | `Muted { text: "Add-ons"; height: Theme.s(40); verticalAlignment: Text.AlignVCenter; rightPadding: Theme.s(4) }` |
| 127 | `rightPadding: canSave ? 64 : 12` | `rightPadding: canSave ? Theme.s(64) : Theme.s(12)` |
| 133 | `anchors { right: parent.right; rightMargin: 12; verticalCenter: parent.verticalCenter }` | `anchors { right: parent.right; rightMargin: Theme.s(12); verticalCenter: parent.verticalCenter }` |
| 135 | `iconSize: 26` | `iconSize: Theme.s(26)` |
| 136 | `implicitWidth: 44` | `implicitWidth: Theme.s(44)` |
| 137 | `implicitHeight: 44` | `implicitHeight: Theme.s(44)` |

`src/ui/StreamsPage.qml`

| Line | Before | After |
|---:|---|---|
| 9 | `spacing: 8` | `spacing: Theme.s(8)` |

### `d35947a` Scale the Settings page


`src/ui/PrivacySettings.qml`

| Line | Before | After |
|---:|---|---|
| 5 | `SettingNote { text: "What Corporal Jackie may contact. Each applies at once. A VPN hides your IP address from torrent peers; this app does not. PRIVACY.md, next to the app, lists everything."; bottomPadding: 10 }` | `SettingNote { text: "What Corporal Jackie may contact. Each applies at once. A VPN hides your IP address from torrent peers; this app does not. PRIVACY.md, next to the app, lists everything."; bottomPadding: Theme.s(10) }` |

`src/ui/SettingActions.qml`

| Line | Before | After |
|---:|---|---|
| 6 | `Row { id: buttonRow; spacing: 6 }` | `Row { id: buttonRow; spacing: Theme.s(6) }` |

`src/ui/SettingChoice.qml`

| Line | Before | After |
|---:|---|---|
| 9 | `width: 220` | `width: Theme.s(220)` |

`src/ui/SettingNote.qml`

| Line | Before | After |
|---:|---|---|
| 10 | `topPadding: 4` | `topPadding: Theme.s(4)` |
| 11 | `bottomPadding: 4` | `bottomPadding: Theme.s(4)` |

`src/ui/SettingRow.qml`

| Line | Before | After |
|---:|---|---|
| 12 | `width: parent ? parent.width : 400` | `width: parent ? parent.width : Theme.s(400)` |
| 13 | `height: stacked ? texts.implicitHeight + 10 + controlSlot.height + 20` | `height: stacked ? texts.implicitHeight + Theme.s(10) + controlSlot.height + Theme.s(20)` |
| 14 | `: Math.max(controlSlot.childrenRect.height, texts.implicitHeight) + 20` | `: Math.max(controlSlot.childrenRect.height, texts.implicitHeight) + Theme.s(20)` |
| 19 | `anchors { left: parent.left; right: row.stacked ? parent.right : controlSlot.left; rightMargin: row.stacked ? 0 : 22 }` | `anchors { left: parent.left; right: row.stacked ? parent.right : controlSlot.left; rightMargin: row.stacked ? 0 : Theme.s(22) }` |
| 20 | `y: row.stacked ? 10 : (row.height - implicitHeight) / 2` | `y: row.stacked ? Theme.s(10) : (row.height - implicitHeight) / 2` |
| 21 | `spacing: 3` | `spacing: Theme.s(3)` |
| 28 | `y: row.stacked ? texts.y + texts.implicitHeight + 10 : (row.height - height) / 2` | `y: row.stacked ? texts.y + texts.implicitHeight + Theme.s(10) : (row.height - height) / 2` |

`src/ui/SettingsGroup.qml`

| Line | Before | After |
|---:|---|---|
| 10 | `width: parent ? parent.width : 400` | `width: parent ? parent.width : Theme.s(400)` |
| 11 | `height: groupHeader.height + (expanded ? groupBody.implicitHeight + 14 : 0)` | `height: groupHeader.height + (expanded ? groupBody.implicitHeight + Theme.s(14) : 0)` |
| 12 | `radius: 7` | `radius: Theme.s(7)` |
| 19 | `height: 50` | `height: Theme.s(50)` |
| 20 | `leftPadding: 16` | `leftPadding: Theme.s(16)` |
| 21 | `rightPadding: 16` | `rightPadding: Theme.s(16)` |
| 36 | `size: 17` | `size: Theme.s(17)` |
| 41 | `radius: 7` | `radius: Theme.s(7)` |
| 43 | `border.width: groupHeader.visualFocus ? 2 : 0` | `border.width: groupHeader.visualFocus ? Theme.s(2) : 0` |
| 51 | `anchors { left: parent.left; right: parent.right; top: groupHeader.bottom; leftMargin: 16; rightMargin: 16 }` | `anchors { left: parent.left; right: parent.right; top: groupHeader.bottom; leftMargin: Theme.s(16); rightMargin: Theme.s(16) }` |

`src/ui/SettingsPanel.qml`

| Line | Before | After |
|---:|---|---|
| 81 | `contentHeight: body.implicitHeight + 24` | `contentHeight: body.implicitHeight + Theme.s(24)` |
| 88 | `width: Math.min(920, flick.width - 14)` | `width: Math.min(Theme.s(920), flick.width - Theme.s(14))` |
| 89 | `spacing: 8` | `spacing: Theme.s(8)` |
| 107 | `width: 440` | `width: Theme.s(440)` |
| 108 | `spacing: 8` | `spacing: Theme.s(8)` |
| 120 | `width: 104; height: 58` | `width: Theme.s(104); height: Theme.s(58)` |
| 125 | `radius: 7` | `radius: Theme.s(7)` |
| 127 | `border.width: paletteButton.chosen \|\| paletteButton.visualFocus \|\| paletteButton.hovered ? 2 : 1` | `border.width: paletteButton.chosen \|\| paletteButton.visualFocus \|\| paletteButton.hovered ? Theme.s(2) : 1` |
| 130 | `anchors { left: parent.left; right: parent.right; top: parent.top; margins: 5 }` | `anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.s(5) }` |
| 131 | `height: 20` | `height: Theme.s(20)` |
| 132 | `radius: 4` | `radius: Theme.s(4)` |
| 135 | `anchors { left: parent.left; leftMargin: 6; verticalCenter: parent.verticalCenter }` | `anchors { left: parent.left; leftMargin: Theme.s(6); verticalCenter: parent.verticalCenter }` |
| 136 | `width: 26; height: 8; radius: 4` | `width: Theme.s(26); height: Theme.s(8); radius: Theme.s(4)` |
| 141 | `anchors { right: parent.right; rightMargin: 4; verticalCenter: parent.verticalCenter }` | `anchors { right: parent.right; rightMargin: Theme.s(4); verticalCenter: parent.verticalCenter }` |
| 143 | `size: 14` | `size: Theme.s(14)` |
| 149 | `anchors { left: parent.left; right: parent.right; leftMargin: 8; rightMargin: 6; bottom: parent.bottom; bottomMargin: 4 }` | `anchors { left: parent.left; right: parent.right; leftMargin: Theme.s(8); rightMargin: Theme.s(6); bottom: parent.bottom; bottomMargin: Theme.s(4) }` |
| 152 | `font.pixelSize: 11` | `font.pixelSize: Theme.s(11)` |
| 162 | `x: parent.width - width + 6; y: -6` | `x: parent.width - width + Theme.s(6); y: -Theme.s(6)` |
| 163 | `width: 22; height: 22` | `width: Theme.s(22); height: Theme.s(22)` |
| 165 | `iconSize: 11` | `iconSize: Theme.s(11)` |
| 167 | `background: Rectangle { radius: 11; color: Theme.panel; border.color: Theme.line }` | `background: Rectangle { radius: Theme.s(11); color: Theme.panel; border.color: Theme.line }` |
| 179 | `columnSpacing: 18` | `columnSpacing: Theme.s(18)` |
| 180 | `rowSpacing: 8` | `rowSpacing: Theme.s(8)` |
| 187 | `spacing: 8` | `spacing: Theme.s(8)` |
| 192 | `width: 34; height: 30` | `width: Theme.s(34); height: Theme.s(30)` |
| 198 | `radius: 5` | `radius: Theme.s(5)` |
| 200 | `border.width: swatch.visualFocus ? 2 : 1` | `border.width: swatch.visualFocus ? Theme.s(2) : 1` |
| 202 | `Rectangle { anchors { fill: parent; margins: 4 } radius: 3; color: Theme[swatchRow.modelData[0]] }` | `Rectangle { anchors { fill: parent; margins: Theme.s(4) } radius: Theme.s(3); color: Theme[swatchRow.modelData[0]] }` |
| 209 | `width: 86` | `width: Theme.s(86)` |
| 241 | `spacing: 6` | `spacing: Theme.s(6)` |
| 245 | `width: 170` | `width: Theme.s(170)` |
| 358 | `spacing: 8` | `spacing: Theme.s(8)` |
| 360 | `bottomPadding: 8` | `bottomPadding: Theme.s(8)` |
| 367 | `spacing: 8` | `spacing: Theme.s(8)` |
| 397 | `y: parent ? parent.height + 6 : 0` | `y: parent ? parent.height + Theme.s(6) : 0` |
| 398 | `padding: 12` | `padding: Theme.s(12)` |
| 399 | `background: Rectangle { radius: 10; color: Theme.overlay; border.color: Theme.line }` | `background: Rectangle { radius: Theme.s(10); color: Theme.overlay; border.color: Theme.line }` |
| 401 | `spacing: 10` | `spacing: Theme.s(10)` |
| 404 | `spacing: 6` | `spacing: Theme.s(6)` |
| 411 | `width: 34; height: 30` | `width: Theme.s(34); height: Theme.s(30)` |
| 418 | `radius: 5` | `radius: Theme.s(5)` |
| 420 | `border.width: presetButton.hovered \|\| presetButton.visualFocus ? 2 : 1` | `border.width: presetButton.hovered \|\| presetButton.visualFocus ? Theme.s(2) : 1` |

`src/ui/SubtitlePreview.qml`

| Line | Before | After |
|---:|---|---|
| 5 | `width: Math.min(parent.width, 560)` | `width: Math.min(parent.width, Theme.s(560))` |
| 7 | `radius: 6` | `radius: Theme.s(6)` |

`src/ui/SubtitleSettings.qml`

| Line | Before | After |
|---:|---|---|
| 17 | `Item { width: 1; height: 12 }` | `Item { width: 1; height: Theme.s(12) }` |
| 19 | `width: Math.min(parent.width, 560)` | `width: Math.min(parent.width, Theme.s(560))` |
| 24 | `Item { width: 1; height: 12 }` | `Item { width: 1; height: Theme.s(12) }` |

`src/ui/TorrentPermissions.qml`

| Line | Before | After |
|---:|---|---|
| 6 | `SettingNote { text: Notices.copyright; topPadding: 4; bottomPadding: 10 }` | `SettingNote { text: Notices.copyright; topPadding: Theme.s(4); bottomPadding: Theme.s(10) }` |

`src/ui/TorrentStorageSettings.qml`

| Line | Before | After |
|---:|---|---|
| 41 | `height: restartNote.implicitHeight + 16` | `height: restartNote.implicitHeight + Theme.s(16)` |
| 42 | `radius: 6` | `radius: Theme.s(6)` |
| 48 | `anchors { fill: parent; margins: 8 }` | `anchors { fill: parent; margins: Theme.s(8) }` |

### `5ae5c3a` Scale the player's control bar, panels, episodes list and overlays


`src/ui/BarButton.qml`

| Line | Before | After |
|---:|---|---|
| 10 | `font.pixelSize: 13` | `font.pixelSize: Theme.s(13)` |
| 11 | `implicitWidth: Math.max(36, implicitContentWidth + 16)` | `implicitWidth: Math.max(Theme.s(36), implicitContentWidth + Theme.s(16))` |
| 12 | `implicitHeight: 36` | `implicitHeight: Theme.s(36)` |
| 14 | `radius: 6` | `radius: Theme.s(6)` |

`src/ui/ControlBar.qml`

| Line | Before | After |
|---:|---|---|
| 68 | `height: 84` | `height: Theme.s(84)` |
| 87 | `anchors { left: parent.left; leftMargin: 14; bottom: parent.bottom; bottomMargin: 10 }` | `anchors { left: parent.left; leftMargin: Theme.s(14); bottom: parent.bottom; bottomMargin: Theme.s(10) }` |
| 88 | `spacing: 2` | `spacing: Theme.s(2)` |
| 104 | `iconSize: 18` | `iconSize: Theme.s(18)` |
| 127 | `leftPadding: 8` | `leftPadding: Theme.s(8)` |
| 139 | `visible: controlBar.width > 640` | `visible: controlBar.width > Theme.s(640)` |
| 150 | `anchors { bottom: parent.top; bottomMargin: 2 }` | `anchors { bottom: parent.top; bottomMargin: Theme.s(2) }` |
| 152 | `fontSize: 15` | `fontSize: Theme.s(15)` |
| 163 | `anchors { left: leftGroup.right; right: rightGroup.left; leftMargin: 14; rightMargin: 8; verticalCenter: leftGroup.verticalCenter }` | `anchors { left: leftGroup.right; right: rightGroup.left; leftMargin: Theme.s(14); rightMargin: Theme.s(8); verticalCenter: leftGroup.verticalCenter }` |
| 164 | `height: 30` | `height: Theme.s(30)` |
| 190 | `height: seekHover.hovered \|\| seek.pressed ? 5 : 4` | `height: seekHover.hovered \|\| seek.pressed ? Theme.s(5) : Theme.s(4)` |
| 203 | `width: session.abLoopB >= 0 ? ((session.abLoopB - session.abLoopA) / Math.max(1, session.duration)) * parent.width : 2` | `width: session.abLoopB >= 0 ? ((session.abLoopB - session.abLoopA) / Math.max(1, session.duration)) * parent.width : Theme.s(2)` |
| 204 | `y: parent.height + 3` | `y: parent.height + Theme.s(3)` |
| 205 | `height: 3` | `height: Theme.s(3)` |
| 217 | `width: 2` | `width: Theme.s(2)` |
| 218 | `height: parent.height + 2` | `height: parent.height + Theme.s(2)` |
| 226 | `width: seekHover.hovered \|\| seek.pressed ? 14 : 11` | `width: seekHover.hovered \|\| seek.pressed ? Theme.s(14) : Theme.s(11)` |
| 238 | `y: -height - 4` | `y: -height - Theme.s(4)` |
| 239 | `width: hoverText.implicitWidth + 14` | `width: hoverText.implicitWidth + Theme.s(14)` |
| 240 | `height: hoverText.implicitHeight + 8` | `height: hoverText.implicitHeight + Theme.s(8)` |
| 241 | `radius: 4` | `radius: Theme.s(4)` |
| 254 | `font.pixelSize: 12` | `font.pixelSize: Theme.s(12)` |
| 263 | `anchors { right: parent.right; rightMargin: 12; verticalCenter: leftGroup.verticalCenter }` | `anchors { right: parent.right; rightMargin: Theme.s(12); verticalCenter: leftGroup.verticalCenter }` |
| 292 | `anchors { bottom: parent.top; bottomMargin: -4; horizontalCenter: parent.horizontalCenter }` | `anchors { bottom: parent.top; bottomMargin: -Theme.s(4); horizontalCenter: parent.horizontalCenter }` |
| 294 | `fontSize: 15` | `fontSize: Theme.s(15)` |
| 328 | `readonly property real panelBottom: rightGroup.y - 8` | `readonly property real panelBottom: rightGroup.y - Theme.s(8)` |
| 329 | `readonly property real panelMaxHeight: Math.max(160, (parent ? parent.height : 700) - height - 70)` | `readonly property real panelMaxHeight: Math.max(Theme.s(160), (parent ? parent.height : 700) - height - Theme.s(70))` |
| 338 | `width: Math.min(340, controlBar.width - 24)` | `width: Math.min(Theme.s(340), controlBar.width - Theme.s(24))` |
| 340 | `x: Math.max(12, Math.min(controlBar.width - width - 12, leftGroup.x + chaptersButton.x + chaptersButton.width / 2 - width / 2))` | `x: Math.max(Theme.s(12), Math.min(controlBar.width - width - Theme.s(12), leftGroup.x + chaptersButton.x + chaptersButton.width / 2 - width / 2))` |
| 361 | `width: 64` | `width: Theme.s(64)` |
| 362 | `height: 232` | `height: Theme.s(232)` |
| 363 | `x: Math.min(controlBar.width - width - 4, rightGroup.x + speaker.x + speaker.width / 2 - width / 2)` | `x: Math.min(controlBar.width - width - Theme.s(4), rightGroup.x + speaker.x + speaker.width / 2 - width / 2)` |
| 365 | `radius: 12` | `radius: Theme.s(12)` |
| 374 | `anchors { top: parent.top; topMargin: 12; horizontalCenter: parent.horizontalCenter }` | `anchors { top: parent.top; topMargin: Theme.s(12); horizontalCenter: parent.horizontalCenter }` |
| 384 | `anchors { top: volumeValue.bottom; topMargin: 8; bottom: muteToggle.top; bottomMargin: 4; horizontalCenter: parent.horizontalCenter }` | `anchors { top: volumeValue.bottom; topMargin: Theme.s(8); bottom: muteToggle.top; bottomMargin: Theme.s(4); horizontalCenter: parent.horizontalCenter }` |
| 385 | `width: 30` | `width: Theme.s(30)` |
| 399 | `width: 4` | `width: Theme.s(4)` |
| 401 | `Rectangle { anchors.fill: parent; radius: 2; color: Theme.pLine }` | `Rectangle { anchors.fill: parent; radius: Theme.s(2); color: Theme.pLine }` |
| 406 | `radius: 2` | `radius: Theme.s(2)` |
| 411 | `x: -4` | `x: -Theme.s(4)` |
| 412 | `width: 12` | `width: Theme.s(12)` |
| 413 | `height: 2` | `height: Theme.s(2)` |
| 419 | `x: 12` | `x: Theme.s(12)` |
| 423 | `font.pixelSize: 10` | `font.pixelSize: Theme.s(10)` |
| 429 | `width: volumeSlider.pressed ? 16 : 14` | `width: volumeSlider.pressed ? Theme.s(16) : Theme.s(14)` |
| 440 | `anchors { bottom: parent.bottom; bottomMargin: 6; horizontalCenter: parent.horizontalCenter }` | `anchors { bottom: parent.bottom; bottomMargin: Theme.s(6); horizontalCenter: parent.horizontalCenter }` |
| 441 | `width: 36; height: 36` | `width: Theme.s(36); height: Theme.s(36)` |
| 442 | `iconSize: 18` | `iconSize: Theme.s(18)` |
| 455 | `implicitHeight: 30` | `implicitHeight: Theme.s(30)` |
| 456 | `leftPadding: 10` | `leftPadding: Theme.s(10)` |
| 457 | `rightPadding: 10` | `rightPadding: Theme.s(10)` |
| 464 | `font.pixelSize: 13` | `font.pixelSize: Theme.s(13)` |
| 470 | `radius: 7` | `radius: Theme.s(7)` |
| 487 | `width: Math.min(365, controlBar.width - 24)` | `width: Math.min(Theme.s(365), controlBar.width - Theme.s(24))` |
| 489 | `x: Math.max(12, Math.min(controlBar.width - width - 12, rightGroup.x + tracksButton.x + tracksButton.width / 2 - width / 2))` | `x: Math.max(Theme.s(12), Math.min(controlBar.width - width - Theme.s(12), rightGroup.x + tracksButton.x + tracksButton.width / 2 - width / 2))` |
| 493 | `spacing: 7` | `spacing: Theme.s(7)` |
| 494 | `bottomPadding: 8` | `bottomPadding: Theme.s(8)` |
| 495 | `leftPadding: 7` | `leftPadding: Theme.s(7)` |
| 585 | `leftPadding: 10` | `leftPadding: Theme.s(10)` |
| 603 | `spacing: 6` | `spacing: Theme.s(6)` |
| 604 | `leftPadding: 14` | `leftPadding: Theme.s(14)` |
| 605 | `Rectangle { width: parent.width - 28; height: 1; color: Theme.pDivider }` | `Rectangle { width: parent.width - Theme.s(28); height: 1; color: Theme.pDivider }` |
| 608 | `topPadding: 4` | `topPadding: Theme.s(4)` |
| 611 | `font.pixelSize: 13` | `font.pixelSize: Theme.s(13)` |
| 615 | `spacing: 7` | `spacing: Theme.s(7)` |
| 621 | `width: 56` | `width: Theme.s(56)` |
| 626 | `font.pixelSize: 13` | `font.pixelSize: Theme.s(13)` |
| 641 | `width: Math.min(365, controlBar.width - 24)` | `width: Math.min(Theme.s(365), controlBar.width - Theme.s(24))` |
| 643 | `x: Math.max(12, Math.min(controlBar.width - width - 12, rightGroup.x + gearButton.x + gearButton.width / 2 - width / 2))` | `x: Math.max(Theme.s(12), Math.min(controlBar.width - width - Theme.s(12), rightGroup.x + gearButton.x + gearButton.width / 2 - width / 2))` |

`src/ui/CornerMask.qml`

| Line | Before | After |
|---:|---|---|
| 10 | `property real radius: 10` | `property real radius: Theme.s(10)` |

`src/ui/EpisodesPanel.qml`

| Line | Before | After |
|---:|---|---|
| 20 | `radius: 10` | `radius: Theme.s(10)` |
| 53 | `anchors { left: parent.left; right: parent.right; top: parent.top; margins: 16 }` | `anchors { left: parent.left; right: parent.right; top: parent.top; margins: Theme.s(16) }` |
| 54 | `height: 36` | `height: Theme.s(36)` |
| 65 | `leftMargin: backButton.visible ? 8 : 0; verticalCenter: parent.verticalCenter }` | `leftMargin: backButton.visible ? Theme.s(8) : 0; verticalCenter: parent.verticalCenter }` |
| 68 | `font.pixelSize: 17` | `font.pixelSize: Theme.s(17)` |
| 86 | `anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; margins: 12 }` | `anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; margins: Theme.s(12) }` |
| 111 | `anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; margins: 12 }` | `anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; margins: Theme.s(12) }` |
| 112 | `spacing: 6` | `spacing: Theme.s(6)` |

`src/ui/PanelChoices.qml`

| Line | Before | After |
|---:|---|---|
| 16 | `width: parent ? parent.width : 300` | `width: parent ? parent.width : Theme.s(300)` |
| 29 | `height: visible ? optionColumn.implicitHeight + 6 : 0` | `height: visible ? optionColumn.implicitHeight + Theme.s(6) : 0` |
| 30 | `Rectangle { x: 10; y: 2; width: 1; height: optionColumn.implicitHeight; color: Theme.pLine }` | `Rectangle { x: Theme.s(10); y: Theme.s(2); width: 1; height: optionColumn.implicitHeight; color: Theme.pLine }` |
| 33 | `x: 18` | `x: Theme.s(18)` |
| 34 | `y: 2` | `y: Theme.s(2)` |
| 35 | `width: parent.width - 22` | `width: parent.width - Theme.s(22)` |
| 40 | `implicitHeight: 33` | `implicitHeight: Theme.s(33)` |
| 41 | `fontSize: 13` | `fontSize: Theme.s(13)` |

`src/ui/PanelRow.qml`

| Line | Before | After |
|---:|---|---|
| 17 | `property real fontSize: 14` | `property real fontSize: Theme.s(14)` |
| 19 | `width: parent ? parent.width : 300` | `width: parent ? parent.width : Theme.s(300)` |
| 20 | `implicitHeight: detail !== "" ? 48 : 38` | `implicitHeight: detail !== "" ? Theme.s(48) : Theme.s(38)` |
| 21 | `leftPadding: 10` | `leftPadding: Theme.s(10)` |
| 22 | `rightPadding: 10` | `rightPadding: Theme.s(10)` |
| 30 | `anchors { left: parent.left; right: endRow.left; rightMargin: 10; verticalCenter: parent.verticalCenter }` | `anchors { left: parent.left; right: endRow.left; rightMargin: Theme.s(10); verticalCenter: parent.verticalCenter }` |
| 47 | `font.pixelSize: 11` | `font.pixelSize: Theme.s(11)` |
| 54 | `spacing: 6` | `spacing: Theme.s(6)` |
| 61 | `font.pixelSize: 12` | `font.pixelSize: Theme.s(12)` |
| 68 | `size: 13` | `size: Theme.s(13)` |
| 77 | `size: 15` | `size: Theme.s(15)` |
| 83 | `radius: 7` | `radius: Theme.s(7)` |

`src/ui/PlayerPanel.qml`

| Line | Before | After |
|---:|---|---|
| 10 | `property real maxHeight: 535` | `property real maxHeight: Theme.s(535)` |
| 15 | `width: 365` | `width: Theme.s(365)` |
| 16 | `height: Math.min(maxHeight, header.height + body.implicitHeight + 6 + footerItem.height + (footerItem.height > 0 ? 12 : 6))` | `height: Math.min(maxHeight, header.height + body.implicitHeight + Theme.s(6) + footerItem.height + (footerItem.height > 0 ? Theme.s(12) : Theme.s(6)))` |
| 17 | `radius: 15` | `radius: Theme.s(15)` |
| 28 | `x: 17` | `x: Theme.s(17)` |
| 29 | `topPadding: 16` | `topPadding: Theme.s(16)` |
| 30 | `bottomPadding: 10` | `bottomPadding: Theme.s(10)` |
| 33 | `font.pixelSize: 16` | `font.pixelSize: Theme.s(16)` |
| 38 | `anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: footerItem.top; bottomMargin: 6 }` | `anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: footerItem.top; bottomMargin: Theme.s(6) }` |
| 45 | `x: 7` | `x: Theme.s(7)` |
| 46 | `width: flick.width - 14 - (flick.contentHeight > flick.height + 1 ? 8 : 0)` | `width: flick.width - Theme.s(14) - (flick.contentHeight > flick.height + 1 ? Theme.s(8) : 0)` |
| 51 | `anchors { left: parent.left; right: parent.right; bottom: parent.bottom; bottomMargin: height > 0 ? 12 : 6 }` | `anchors { left: parent.left; right: parent.right; bottom: parent.bottom; bottomMargin: height > 0 ? Theme.s(12) : Theme.s(6) }` |

`src/ui/ShortcutsOverlay.qml`

| Line | Before | After |
|---:|---|---|
| 47 | `width: Math.min(680, parent.width - 32)` | `width: Math.min(Theme.s(680), parent.width - Theme.s(32))` |
| 48 | `height: Math.min(header.height + body.implicitHeight + 16, 420, parent.height - 112)` | `height: Math.min(header.height + body.implicitHeight + Theme.s(16), Theme.s(420), parent.height - Theme.s(112))` |
| 49 | `radius: 15` | `radius: Theme.s(15)` |
| 60 | `height: 48` | `height: Theme.s(48)` |
| 63 | `anchors { left: parent.left; leftMargin: 20; verticalCenter: parent.verticalCenter }` | `anchors { left: parent.left; leftMargin: Theme.s(20); verticalCenter: parent.verticalCenter }` |
| 72 | `anchors { right: parent.right; rightMargin: 10; verticalCenter: parent.verticalCenter }` | `anchors { right: parent.right; rightMargin: Theme.s(10); verticalCenter: parent.verticalCenter }` |
| 74 | `iconSize: 18` | `iconSize: Theme.s(18)` |
| 82 | `anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; bottomMargin: 14 }` | `anchors { left: parent.left; right: parent.right; top: header.bottom; bottom: parent.bottom; bottomMargin: Theme.s(14) }` |
| 90 | `x: 16` | `x: Theme.s(16)` |
| 91 | `width: flick.width - 32 - (flick.contentHeight > flick.height ? 10 : 0)` | `width: flick.width - Theme.s(32) - (flick.contentHeight > flick.height ? Theme.s(10) : 0)` |
| 93 | `columnSpacing: 20` | `columnSpacing: Theme.s(20)` |
| 102 | `spacing: 12` | `spacing: Theme.s(12)` |
| 114 | `bottomPadding: 6` | `bottomPadding: Theme.s(6)` |
| 122 | `height: 27` | `height: Theme.s(27)` |
| 125 | `anchors { left: parent.left; right: cap.left; rightMargin: 10; verticalCenter: parent.verticalCenter }` | `anchors { left: parent.left; right: cap.left; rightMargin: Theme.s(10); verticalCenter: parent.verticalCenter }` |
| 128 | `font.pixelSize: 14` | `font.pixelSize: Theme.s(14)` |
| 134 | `width: capText.implicitWidth + 14` | `width: capText.implicitWidth + Theme.s(14)` |
| 135 | `height: 24` | `height: Theme.s(24)` |
| 136 | `radius: 5` | `radius: Theme.s(5)` |
| 146 | `font.pixelSize: 12` | `font.pixelSize: Theme.s(12)` |

`src/ui/StatsOverlay.qml`

| Line | Before | After |
|---:|---|---|
| 7 | `width: stats.implicitWidth + 24` | `width: stats.implicitWidth + Theme.s(24)` |
| 8 | `height: stats.implicitHeight + 16` | `height: stats.implicitHeight + Theme.s(16)` |
| 9 | `radius: 6` | `radius: Theme.s(6)` |
| 17 | `font.pixelSize: 13` | `font.pixelSize: Theme.s(13)` |

### `fac507f` Scale the window's own overlays and the first-run screen


`src/ui/LinkPopup.qml`

| Line | Before | After |
|---:|---|---|
| 11 | `padding: 20` | `padding: Theme.s(20)` |
| 12 | `background: Rectangle { radius: 12; color: Theme.overlay; border.color: Theme.line }` | `background: Rectangle { radius: Theme.s(12); color: Theme.overlay; border.color: Theme.line }` |
| 16 | `spacing: 12` | `spacing: Theme.s(12)` |
| 21 | `font.pixelSize: 18` | `font.pixelSize: Theme.s(18)` |
| 30 | `font.pixelSize: 13` | `font.pixelSize: Theme.s(13)` |
| 40 | `spacing: 8` | `spacing: Theme.s(8)` |

`src/ui/Main.qml`

| Line | Before | After |
|---:|---|---|
| 255 | `width: Math.min(560, root.width - 48)` | `width: Math.min(Theme.s(560), root.width - Theme.s(48))` |
| 385 | `anchors { top: parent.top; bottom: parent.bottom; right: parent.right; margins: 16 }` | `anchors { top: parent.top; bottom: parent.bottom; right: parent.right; margins: Theme.s(16) }` |
| 387 | `anchors.topMargin: corner.y + corner.height + 10` | `anchors.topMargin: corner.y + corner.height + Theme.s(10)` |
| 389 | `anchors.bottomMargin: 72` | `anchors.bottomMargin: Theme.s(72)` |
| 390 | `width: Math.min(440, parent.width - 32)` | `width: Math.min(Theme.s(440), parent.width - Theme.s(32))` |
| 404 | `anchors { top: parent.top; horizontalCenter: parent.horizontalCenter; topMargin: 24 }` | `anchors { top: parent.top; horizontalCenter: parent.horizontalCenter; topMargin: Theme.s(24) }` |
| 407 | `fontSize: 16` | `fontSize: Theme.s(16)` |
| 416 | `anchors { top: parent.top; left: parent.left; margins: 16 }` | `anchors { top: parent.top; left: parent.left; margins: Theme.s(16) }` |
| 419 | `width: badgeRow.implicitWidth + 24` | `width: badgeRow.implicitWidth + Theme.s(24)` |
| 420 | `height: badgeRow.implicitHeight + 12` | `height: badgeRow.implicitHeight + Theme.s(12)` |
| 426 | `spacing: 8` | `spacing: Theme.s(8)` |
| 429 | `width: 10; height: 10; radius: 5` | `width: Theme.s(10); height: Theme.s(10); radius: Theme.s(5)` |
| 437 | `font.pixelSize: 14` | `font.pixelSize: Theme.s(14)` |
| 458 | `anchors { top: parent.top; horizontalCenter: parent.horizontalCenter; topMargin: 16 }` | `anchors { top: parent.top; horizontalCenter: parent.horizontalCenter; topMargin: Theme.s(16) }` |
| 460 | `width: Math.min(parent.width - 32, errorLabel.implicitWidth + 32)` | `width: Math.min(parent.width - Theme.s(32), errorLabel.implicitWidth + Theme.s(32))` |
| 461 | `height: errorLabel.implicitHeight + 20` | `height: errorLabel.implicitHeight + Theme.s(20)` |
| 462 | `radius: 8` | `radius: Theme.s(8)` |
| 469 | `width: Math.min(implicitWidth, root.width - 64)` | `width: Math.min(implicitWidth, root.width - Theme.s(64))` |
| 473 | `font.pixelSize: 14` | `font.pixelSize: Theme.s(14)` |
| 479 | `anchors { top: parent.top; left: parent.left; margins: 12 }` | `anchors { top: parent.top; left: parent.left; margins: Theme.s(12) }` |
| 488 | `anchors.verticalCenterOffset: -20` | `anchors.verticalCenterOffset: -Theme.s(20)` |
| 500 | `anchors { top: parent.top; right: parent.right; topMargin: 16; rightMargin: 16 }` | `anchors { top: parent.top; right: parent.right; topMargin: Theme.s(16); rightMargin: Theme.s(16) }` |
| 507 | `width: cornerRow.implicitWidth + 8` | `width: cornerRow.implicitWidth + Theme.s(8)` |
| 508 | `height: cornerRow.implicitHeight + 8` | `height: cornerRow.implicitHeight + Theme.s(8)` |
| 517 | `spacing: 2` | `spacing: Theme.s(2)` |

`src/ui/PrivacyScreen.qml`

| Line | Before | After |
|---:|---|---|
| 34 | `width: parent ? parent.width : 400` | `width: parent ? parent.width : Theme.s(400)` |
| 36 | `height: Math.max(sw.implicitHeight, texts.implicitHeight) + 12` | `height: Math.max(sw.implicitHeight, texts.implicitHeight) + Theme.s(12)` |
| 39 | `anchors { left: parent.left; leftMargin: option.indent; right: sw.left; rightMargin: 16; verticalCenter: parent.verticalCenter }` | `anchors { left: parent.left; leftMargin: option.indent; right: sw.left; rightMargin: Theme.s(16); verticalCenter: parent.verticalCenter }` |
| 40 | `spacing: 2` | `spacing: Theme.s(2)` |
| 41 | `Text { textFormat: Text.PlainText; width: parent.width; text: option.title; color: Theme.text; font.pixelSize: 15; font.weight: Font.DemiBold; wrapMode: Text.WordWrap }` | `Text { textFormat: Text.PlainText; width: parent.width; text: option.title; color: Theme.text; font.pixelSize: Theme.s(15); font.weight: Font.DemiBold; wrapMode: Text.WordWrap }` |
| 42 | `Text { textFormat: Text.PlainText; width: parent.width; text: option.detail; color: Theme.muted; font.pixelSize: 13; wrapMode: Text.WordWrap }` | `Text { textFormat: Text.PlainText; width: parent.width; text: option.detail; color: Theme.muted; font.pixelSize: Theme.s(13); wrapMode: Text.WordWrap }` |
| 54 | `contentHeight: Math.max(height, column.implicitHeight + 64)` | `contentHeight: Math.max(height, column.implicitHeight + Theme.s(64))` |
| 60 | `width: Math.min(620, parent.width - 48)` | `width: Math.min(Theme.s(620), parent.width - Theme.s(48))` |
| 62 | `y: Math.max(32, (parent.height - implicitHeight) / 2)` | `y: Math.max(Theme.s(32), (parent.height - implicitHeight) / 2)` |
| 63 | `spacing: 10` | `spacing: Theme.s(10)` |
| 70 | `font.pixelSize: 24` | `font.pixelSize: Theme.s(24)` |
| 78 | `font.pixelSize: 14` | `font.pixelSize: Theme.s(14)` |
| 87 | `font.pixelSize: 14` | `font.pixelSize: Theme.s(14)` |
| 90 | `Item { width: 1; height: 4 }` | `Item { width: 1; height: Theme.s(4) }` |
| 103 | `indent: 16` | `indent: Theme.s(16)` |
| 140 | `Item { width: 1; height: 2 }` | `Item { width: 1; height: Theme.s(2) }` |
| 146 | `font.pixelSize: 12` | `font.pixelSize: Theme.s(12)` |
| 149 | `Item { width: 1; height: 4 }` | `Item { width: 1; height: Theme.s(4) }` |

`src/ui/Toast.qml`

| Line | Before | After |
|---:|---|---|
| 8 | `width: label.implicitWidth + 32` | `width: label.implicitWidth + Theme.s(32)` |
| 9 | `height: label.implicitHeight + 18` | `height: label.implicitHeight + Theme.s(18)` |
| 10 | `radius: 10` | `radius: Theme.s(10)` |
| 17 | `font.pixelSize: 18` | `font.pixelSize: Theme.s(18)` |

### `fae28df` Settings: add Interface size (Auto, 90-150%) under Appearance


`src/ui/SettingsPanel.qml`

| Line | Before | After |
|---:|---|---|
| 97 | (new) | `// How big everything is. Auto follows the window's size` |
| 98 | (new) | `// (Main.qml, docs/GUI_SCALING.md).` |
| 99 | (new) | `SettingChoice {` |
| 100 | (new) | `objectName: "interfaceSize"` |
| 101 | (new) | `title: "Interface size"` |
| 102 | (new) | `detail: "Auto fits the text, buttons and posters to the window: smaller on a small laptop screen, larger on a big monitor. Pick a size to keep it fixed."` |
| 103 | (new) | `options: [["auto", "Auto (fit the window)"], ["90", "90%"], ["100", "100%"], ["115", "115%"], ["130", "130%"], ["150", "150%"]]` |
| 104 | (new) | `value: preferences.interfaceSize` |
| 105 | (new) | `onPicked: v => preferences.interfaceSize = v` |
| 106 | (new) | `}` |

### `100901f` tst_ui: check the interface size at 10 to 27 inch window sizes


`tests/tst_ui.cpp`

| Line | Before | After |
|---:|---|---|
| 136 | (new) | `// The window fits itself to the screen's free area when made; the` |
| 137 | (new) | `// offscreen screen is 800 x 600. The tests below expect 1280 x 720,` |
| 138 | (new) | `// the size the interface is drawn at (Theme.scale 1).` |
| 139 | (new) | `m_window->resize(1280, 720);` |
| 536 | (new) | `// The interface follows the window's size (Auto) or the Settings` |
| 537 | (new) | `// choice, and every page lays out without a QML warning at the sizes` |
| 538 | (new) | `// of a 10 inch tablet up to a 27 inch monitor (docs/GUI_SCALING.md).` |
| 539 | (new) | `void interfaceFollowsTheWindow()` |
| 540 | (new) | `{` |
| 541 | (new) | `Preferences& p = m_core->preferences();` |
| 542 | (new) | `QQuickItem* side = m_window->findChild<QQuickItem*>(QStringLiteral("sideBar"));` |
| 543 | (new) | `QVERIFY(side);` |
| 544 | (new) | `QCOMPARE(p.interfaceSize(), QStringLiteral("auto"));` |
| 545 | (new) | `QCOMPARE(side->width(), 184.0);   // 1280 x 720: the sizes as drawn` |
| 547 | (new) | `// Window (logical px) -> expected scale -> side bar width.` |
| 548 | (new) | `struct Size { const char* name; int w, h; double scale; };` |
| 549 | (new) | `// A maximized window: the screen at its display scaling, less the` |
| 550 | (new) | `// taskbar (48) and the title bar (31).` |
| 551 | (new) | `const Size sizes[] = {` |
| 552 | (new) | `{"10in-1280x800-at-150pc", 853, 454, 0.85},   // 0.63, held at 0.85` |
| 553 | (new) | `{"13in-1920x1200-at-150pc", 1280, 721, 1.0},` |
| 554 | (new) | `{"14in-1920x1080-at-150pc", 1280, 641, 0.9},` |
| 555 | (new) | `{"15in-1920x1080-at-125pc", 1536, 785, 1.05},` |
| 556 | (new) | `{"24in-1920x1080-at-100pc", 1920, 1001, 1.25},` |
| 557 | (new) | `{"27in-2560x1440-at-100pc", 2560, 1361, 1.5},` |
| 558 | (new) | `};` |
| 559 | (new) | `for (const Size& size : sizes) {` |
| 560 | (new) | `m_window->resize(size.w, size.h);` |
| 561 | (new) | `QTRY_COMPARE(m_window->width(), size.w);` |
| 562 | (new) | `const double narrow = size.w < qRound(760 * size.scale) ? 132 : 184;` |
| 563 | (new) | `QTRY_COMPARE(side->width(), double(qRound(narrow * size.scale)));` |
| 564 | (new) | `for (const char* top : {"home", "discover", "library", "addons", "downloads"}) {` |
| 565 | (new) | `call("goTop", top);` |
| 566 | (new) | `shot(QStringLiteral("scale-") + QString::fromLatin1(size.name) + QLatin1Char('-') + QString::fromLatin1(top));` |
| 567 | (new) | `}` |
| 568 | (new) | `QVERIFY(QMetaObject::invokeMethod(m_window, "toggleSettings"));` |
| 569 | (new) | `shot(QStringLiteral("scale-") + QString::fromLatin1(size.name) + QStringLiteral("-settings"));` |
| 570 | (new) | `QVERIFY(QMetaObject::invokeMethod(m_window, "toggleSettings"));` |
| 571 | (new) | `noWarnings();` |
| 572 | (new) | `}` |
| 574 | (new) | `// A fixed size wins over the window's.` |
| 575 | (new) | `p.setInterfaceSize(QStringLiteral("130"));` |
| 576 | (new) | `QTRY_COMPARE(side->width(), double(qRound(184 * 1.3)));` |
| 577 | (new) | `p.setInterfaceSize(QStringLiteral("100"));` |
| 578 | (new) | `QTRY_COMPARE(side->width(), 184.0);` |
| 579 | (new) | `p.setInterfaceSize(QStringLiteral("auto"));` |
| 580 | (new) | `m_window->resize(1280, 720);` |
| 581 | (new) | `QTRY_COMPARE(side->width(), 184.0);` |
| 582 | (new) | `call("goTop", "home");` |
| 583 | (new) | `}` |

### `1226c16` Home: a shorter Continue Watching hero on short windows


`src/ui/HomePage.qml`

| Line | Before | After |
|---:|---|---|
| | `height: Theme.s(250)` | (taken out) |
| 48 | (new) | `// Shorter on a short window (a maximized 10 inch laptop), so the` |
| 49 | (new) | `// first row of posters starts on screen. 250 from about 600 px` |
| 50 | (new) | `// of page height up, as before.` |
| 51 | (new) | `height: Math.min(Theme.s(250), Math.max(Theme.s(170), Math.round(homePage.height * 0.42)))` |

### `3140bad` Theme: correct the reference window size in a comment (1280 x 720)


`src/ui/Theme.qml`

| Line | Before | After |
|---:|---|---|
| 107 | `// Interface size. Every size in the UI is written for a window of about` | `// Interface size. Every size in the UI is written for a 1280 x 720` |
| 108 | `// 1280 x 760 (logical pixels, after the system's display scaling) and` | `// window (logical pixels, after the system's display scaling) and` |

### `4e93112` Preferences: interface size also takes tv, 175, 200 and 250


`src/app/Preferences.cpp`

| Line | Before | After |
|---:|---|---|
| | `const QStringList kInterfaceSizes = {QStringLiteral("auto"), QStringLiteral("90"), QStringLiteral("100"),` | (taken out) |
| | `QStringLiteral("115"), QStringLiteral("130"), QStringLiteral("150")};` | (taken out) |
| 46 | (new) | `const QStringList kInterfaceSizes = {QStringLiteral("auto"), QStringLiteral("tv"), QStringLiteral("90"),` |
| 47 | (new) | `QStringLiteral("100"), QStringLiteral("115"), QStringLiteral("130"),` |
| 48 | (new) | `QStringLiteral("150"), QStringLiteral("175"), QStringLiteral("200"),` |
| 49 | (new) | `QStringLiteral("250")};` |

`src/app/Preferences.h`

| Line | Before | After |
|---:|---|---|
| | `// How big the whole interface is: "auto" (follows the window's size) or a` | (taken out) |
| | `// fixed percent ("90", "100", "115", "130", "150"). See docs/GUI_SCALING.md.` | (taken out) |
| 52 | (new) | `// How big the whole interface is: "auto" (follows the window's size, and` |
| 53 | (new) | `// a TV's distance when the screen reports 45 inch or more), "tv" (the` |
| 54 | (new) | `// same, always as for a TV) or a fixed percent ("90" to "250"). See` |
| 55 | (new) | `// docs/GUI_SCALING.md.` |

`tests/tst_app.cpp`

| Line | Before | After |
|---:|---|---|
| 248 | (new) | `p.setInterfaceSize(QStringLiteral("tv"));` |
| 249 | (new) | `QCOMPARE(p.interfaceSize(), QStringLiteral("tv"));` |
| 250 | (new) | `p.setInterfaceSize(QStringLiteral("250"));` |
| 251 | (new) | `QCOMPARE(p.interfaceSize(), QStringLiteral("250"));` |

### `73060c0` Auto: let big windows grow the interface to 200% (was 150%)


`src/ui/Main.qml`

| Line | Before | After |
|---:|---|---|
| | `// (up to 1.5, growing at 60% of the window's pace, so a big screen shows` | (taken out) |
| | `// more, not only bigger).` | (taken out) |
| 45 | (new) | `// (up to 2, growing at 60% of the window's pace, so a big screen shows` |
| 46 | (new) | `// more, not only bigger; 2 is reached by a 3840 x 2160 window, a 4K` |
| 47 | (new) | `// screen at 100%).` |
| 54 | `return Math.max(0.85, Math.min(1.5, Math.round(grown * 20) / 20))` | `return Math.max(0.85, Math.min(2, Math.round(grown * 20) / 20))` |

### `d7bf3bf` Auto: 1.6 times larger on a TV (45 inch or more), and a TV choice


`src/ui/Main.qml`

| Line | Before | After |
|---:|---|---|
| 56 | (new) | `// The screen's diagonal in inches, from the size it reports (Windows` |
| 57 | (new) | `// reads it from the screen's EDID). 0 when it reports none.` |
| 58 | (new) | `readonly property real screenInches: Screen.pixelDensity > 0` |
| 59 | (new) | `? Math.sqrt(Screen.width * Screen.width + Screen.height * Screen.height) / Screen.pixelDensity / 25.4 : 0` |
| 60 | (new) | `// A TV is watched from 2 to 4 m, a desk monitor from about 0.6 m. On a` |
| 61 | (new) | `// TV the window's size alone leaves text too small to read from the` |
| 62 | (new) | `// sofa, so Auto makes everything 1.6 times larger on a screen that says` |
| 63 | (new) | `// it is 45 inch or more (on a 55 inch 1080p TV seen from 2.5 m, 15 px` |
| 64 | (new) | `// body text looks the size 8 px does on a 24 inch 1080p monitor at` |
| 65 | (new) | `// 0.6 m; 1.6 times brings it to about 13).` |
| 66 | (new) | `// "tv" in Settings does the same on any screen, for a TV that reports no` |
| 67 | (new) | `// size or a small one. Capped at 3.` |
| 68 | (new) | `readonly property bool tvDistance: preferences.interfaceSize === "tv"` |
| 69 | (new) | `\|\| (preferences.interfaceSize === "auto" && screenInches >= 45)` |
| | `value: preferences.interfaceSize === "auto" ? root.fitScale : Number(preferences.interfaceSize) / 100` | (taken out) |
| 73 | (new) | `value: preferences.interfaceSize === "auto" \|\| preferences.interfaceSize === "tv"` |
| 74 | (new) | `? Math.min(3, Math.round(root.fitScale * (root.tvDistance ? 1.6 : 1) * 20) / 20)` |
| 75 | (new) | `: Number(preferences.interfaceSize) / 100` |

### `a27c8d4` Settings: Interface size offers TV and 175, 200, 250%


`src/ui/SettingsPanel.qml`

| Line | Before | After |
|---:|---|---|
| | `detail: "Auto fits the text, buttons and posters to the window: smaller on a small laptop screen, larger on a big monitor. Pick a size to keep it fixed."` | (taken out) |
| | `options: [["auto", "Auto (fit the window)"], ["90", "90%"], ["100", "100%"], ["115", "115%"], ["130", "130%"], ["150", "150%"]]` | (taken out) |
| 102 | (new) | `detail: "Auto fits the text, buttons and posters to the window: smaller on a small laptop screen, larger on a big monitor, and larger again on a TV of 45 inch or more, for watching from across the room. TV does that on any screen. Pick a size to keep it fixed."` |
| 103 | (new) | `options: [["auto", "Auto (fit the window)"], ["tv", "TV (across the room)"], ["90", "90%"], ["100", "100%"], ["115", "115%"],` |
| 104 | (new) | `["130", "130%"], ["150", "150%"], ["175", "175%"], ["200", "200%"], ["250", "250%"]]` |

### `8bcb8b6` Narrow windows: an icons-only side bar


`src/ui/NavButton.qml`

| Line | Before | After |
|---:|---|---|
| | `// not following the rounded corner).` | (taken out) |
| 6 | (new) | `// not following the rounded corner). Compact (a narrow window): the icon` |
| 7 | (new) | `// alone, centred, with the name as a tooltip.` |
| 12 | (new) | `property bool compact: false` |
| | `leftPadding: Theme.s(14)` | (taken out) |
| 15 | (new) | `// Compact: centres the 19 px icon in the 40 px the compact side bar` |
| 16 | (new) | `// leaves (64 less 12 on each side, Pages.qml). Not from 'width': that` |
| 17 | (new) | `// makes a binding loop through implicitWidth.` |
| 18 | (new) | `leftPadding: compact ? Math.round((Theme.s(40) - Theme.s(19)) / 2) : Theme.s(14)` |
| 31 | (new) | `visible: !nav.compact` |
| 40 | (new) | `// Its own tooltip, in the app's colours, as IconButton's.` |
| 41 | (new) | `ToolTip {` |
| 42 | (new) | `id: tipBox` |
| 43 | (new) | `visible: nav.compact && nav.hovered` |
| 44 | (new) | `delay: 300` |
| 45 | (new) | `text: nav.text` |
| 46 | (new) | `contentItem: Text {` |
| 47 | (new) | `textFormat: Text.PlainText` |
| 48 | (new) | `text: tipBox.text` |
| 49 | (new) | `color: Theme.text` |
| 50 | (new) | `font.pixelSize: Theme.s(12)` |
| 51 | (new) | `}` |
| 52 | (new) | `background: Rectangle { radius: Theme.s(5); color: Theme.panel; border.color: Theme.line }` |
| 53 | (new) | `}` |

`src/ui/Pages.qml`

| Line | Before | After |
|---:|---|---|
| 189 | (new) | `// In a narrow window (under 1100 x scale: a maximized 10 inch laptop, or a` |
| 190 | (new) | `// window dragged small) the side bar keeps only its icons, each with its` |
| 191 | (new) | `// name as a tooltip, and the page gets the room. Before: 132 px wide with` |
| 192 | (new) | `// names under 760 px, else 184.` |
| 193 | (new) | `readonly property bool compactSide: pages.width < Theme.s(1100)` |
| 199 | `width: pages.width < Theme.s(760) ? Theme.s(132) : Theme.sideBarWidth` | `width: pages.compactSide ? Theme.s(64) : Theme.sideBarWidth` |
| 233 | (new) | `visible: !pages.compactSide` |
| 242 | `NavButton { text: "Home"; iconName: "home"; selected: pages.shownPage === "home"; onClicked: pages.goTop("home") }` | `NavButton { compact: pages.compactSide; text: "Home"; iconName: "home"; selected: pages.shownPage === "home"; onClicked: pages.goTop("home") }` |
| 244 | (new) | `compact: pages.compactSide` |
| 250 | `NavButton { text: "Library"; iconName: "library"; selected: pages.shownPage === "library"; onClicked: pages.goTop("library") }` | `NavButton { compact: pages.compactSide; text: "Library"; iconName: "library"; selected: pages.shownPage === "library"; onClicked: pages.goTop("library") }` |
| 251 | `NavButton { text: "Add-ons"; iconName: "addons"; selected: pages.shownPage === "addons"; onClicked: pages.goTop("addons") }` | `NavButton { compact: pages.compactSide; text: "Add-ons"; iconName: "addons"; selected: pages.shownPage === "addons"; onClicked: pages.goTop("addons") }` |
| 252 | `NavButton { text: "Local"; iconName: "local"; selected: pages.shownPage === "folders"; onClicked: pages.goTop("folders") }` | `NavButton { compact: pages.compactSide; text: "Local"; iconName: "local"; selected: pages.shownPage === "folders"; onClicked: pages.goTop("folders") }` |
| 254 | (new) | `compact: pages.compactSide` |
| 269 | (new) | `// Compact side bar: only the way back to the video.` |
| 270 | (new) | `IconButton {` |
| 271 | (new) | `objectName: "backToVideoCompact"` |
| 272 | (new) | `visible: pages.compactSide && (session.hasMedia \|\| session.loading)` |
| 273 | (new) | `anchors.horizontalCenter: parent.horizontalCenter` |
| 274 | (new) | `iconName: "play"` |
| 275 | (new) | `active: true` |
| 276 | (new) | `tip: "Back to video (B)"` |
| 277 | (new) | `takesFocus: true` |
| 278 | (new) | `onClicked: pages.closeRequested()` |
| 279 | (new) | `}` |
| 282 | `visible: session.hasMedia \|\| session.loading` | `visible: !pages.compactSide && (session.hasMedia \|\| session.loading)` |
| 350 | (new) | `compact: pages.compactSide` |
| 358 | (new) | `visible: !pages.compactSide` |
| 372 | `leftMargin: pages.width < Theme.s(760) ? Theme.s(14) : Theme.s(32); rightMargin: pages.width < Theme.s(760) ? Theme.s(14) : Theme.s(32); topMargin: Theme.s(22) }` | `leftMargin: pages.compactSide ? Theme.s(20) : Theme.s(32); rightMargin: pages.compactSide ? Theme.s(20) : Theme.s(32); topMargin: Theme.s(22) }` |

### `f9a5921` tst_ui: add 11 inch, 4K and TV sizes and the icons-only side bar


`tests/tst_ui.cpp`

| Line | Before | After |
|---:|---|---|
| 548 | `struct Size { const char* name; int w, h; double scale; };` | `struct Size { const char* name; int w, h; double scale; const char* setting; };` |
| | `// taskbar (48) and the title bar (31).` | (taken out) |
| 550 | (new) | `// taskbar (48) and the title bar (31). The offscreen screen reports` |
| 551 | (new) | `// no TV size, so the TVs use the "tv" setting.` |
| | `{"10in-1280x800-at-150pc", 853, 454, 0.85},   // 0.63, held at 0.85` | (taken out) |
| | `{"13in-1920x1200-at-150pc", 1280, 721, 1.0},` | (taken out) |
| | `{"14in-1920x1080-at-150pc", 1280, 641, 0.9},` | (taken out) |
| | `{"15in-1920x1080-at-125pc", 1536, 785, 1.05},` | (taken out) |
| | `{"24in-1920x1080-at-100pc", 1920, 1001, 1.25},` | (taken out) |
| | `{"27in-2560x1440-at-100pc", 2560, 1361, 1.5},` | (taken out) |
| 553 | (new) | `{"10in-1280x800-at-150pc", 853, 454, 0.85, "auto"},   // 0.63, held at 0.85` |
| 554 | (new) | `{"11in-1366x768-at-100pc", 1366, 689, 0.95, "auto"},` |
| 555 | (new) | `{"13in-1920x1200-at-150pc", 1280, 721, 1.0, "auto"},` |
| 556 | (new) | `{"14in-1920x1080-at-150pc", 1280, 641, 0.9, "auto"},` |
| 557 | (new) | `{"15in-1920x1080-at-125pc", 1536, 785, 1.05, "auto"},` |
| 558 | (new) | `{"24in-1920x1080-at-100pc", 1920, 1001, 1.25, "auto"},` |
| 559 | (new) | `{"27in-2560x1440-at-100pc", 2560, 1361, 1.55, "auto"},` |
| 560 | (new) | `{"32in-3840x2160-at-100pc", 3840, 2081, 2.0, "auto"},` |
| 561 | (new) | `{"tv-3840x2160-at-300pc", 1280, 641, 1.45, "tv"},    // 0.9 x 1.6` |
| 562 | (new) | `{"tv-1920x1080-at-100pc", 1920, 1001, 2.0, "tv"},    // 1.25 x 1.6` |
| 563 | (new) | `{"tv-3840x2160-at-150pc", 2560, 1361, 2.5, "tv"},    // 1.55 x 1.6` |
| 566 | (new) | `p.setInterfaceSize(QString::fromLatin1(size.setting));` |
| | `const double narrow = size.w < qRound(760 * size.scale) ? 132 : 184;` | (taken out) |
| | `QTRY_COMPARE(side->width(), double(qRound(narrow * size.scale)));` | (taken out) |
| 569 | (new) | `// Under 1100 x scale the side bar keeps only its icons.` |
| 570 | (new) | `const double wide = size.w < qRound(1100 * size.scale) ? 64 : 184;` |
| 571 | (new) | `QTRY_COMPARE(side->width(), double(qRound(wide * size.scale)));` |

### `bd5e9e0` Posters keep their picture while the window is resized

This change is more than single-line swaps, so it is shown as a diff (`-` before, `+` after).

```diff
diff --git a/src/ui/RoundedArtwork.qml b/src/ui/RoundedArtwork.qml
index 1175cf9..315f7ff 100644
--- a/src/ui/RoundedArtwork.qml
+++ b/src/ui/RoundedArtwork.qml
@@ -5,6 +5,3 @@ Item {
     id: art
-    property alias source: image.source
-    property alias fillMode: image.fillMode
-    property alias cache: image.cache
-    readonly property alias status: image.status
+    property url source
     property real radius: Theme.posterRadius
@@ -22,9 +19,66 @@ Item {
     }
+    // The picture is decoded at about its shown width. A new decode empties
+    // an Image until it is done, which made every poster blink while the
+    // window was resized (the interface scale and the poster widths change
+    // many times a second). So there are two Images: the one on screen keeps
+    // its decode (stretched) while the other decodes the new width, and they
+    // swap once it is ready. A new decode starts 300 ms after the size stops
+    // changing, and only if the picture grew by more than a quarter or shrank
+    // to under half, in steps of 32 px. The idle Image holds nothing.
+    // Was: one Image with sourceSize.width bound to art.width x the
+    // device pixel ratio.
+    property int fillMode: Image.PreserveAspectCrop
+    property bool cache: true
+    readonly property int neededWidth: Math.ceil(art.width * Screen.devicePixelRatio / 32) * 32
+    property int front: 0          // which Image is on screen
+    property int widthA: 0         // 0 = holds nothing
+    property int widthB: 0
+    readonly property Image image: front === 0 ? imageA : imageB
+    readonly property int status: image.status
+    function settleDecode() {
+        if (neededWidth <= 0) return
+        if (widthA <= 0 && widthB <= 0) { front = 0; widthA = neededWidth }   // first layout: at once
+        else redecode.restart()
+    }
+    onNeededWidthChanged: settleDecode()
+    Component.onCompleted: settleDecode()
+    Timer {
+        id: redecode
+        interval: 300
+        onTriggered: {
+            const shown = art.front === 0 ? art.widthA : art.widthB
+            if (art.neededWidth <= shown * 1.25 && art.neededWidth >= shown * 0.5) return
+            if (art.front === 0) art.widthB = art.neededWidth
+            else art.widthA = art.neededWidth
+        }
+    }
+    // The other one is ready: show it and let the old decode go.
+    function swapTo(which) {
+        if (which === front) return
+        front = which
+        if (which === 0) widthB = 0
+        else widthA = 0
+    }
     Image {
-        id: image
+        id: imageA
         anchors.fill: parent
-        visible: art.software
-        fillMode: Image.PreserveAspectCrop
-        sourceSize.width: Math.ceil(art.width * Screen.devicePixelRatio)
+        visible: art.software && art.front === 0
+        fillMode: art.fillMode
+        cache: art.cache
+        sourceSize.width: art.widthA
+        // Nothing is decoded before a width is set: 0 would mean full size.
+        source: art.widthA > 0 ? art.source : ""
+        asynchronous: true
+        onStatusChanged: if (status === Image.Ready && art.widthA > 0) art.swapTo(0)
+    }
+    Image {
+        id: imageB
+        anchors.fill: parent
+        visible: art.software && art.front === 1
+        fillMode: art.fillMode
+        cache: art.cache
+        sourceSize.width: art.widthB
+        source: art.widthB > 0 ? art.source : ""
         asynchronous: true
+        onStatusChanged: if (status === Image.Ready && art.widthB > 0) art.swapTo(1)
     }
@@ -34,6 +88,6 @@ Item {
         visible: !art.software
-        property Item source: image
+        property Item source: art.image
         property size artSize: Qt.size(art.width, art.height)
-        property size imageScale: Qt.size(art.width / Math.max(1, image.paintedWidth),
-                                          art.height / Math.max(1, image.paintedHeight))
+        property size imageScale: Qt.size(art.width / Math.max(1, art.image.paintedWidth),
+                                          art.height / Math.max(1, art.image.paintedHeight))
         property real cornerRadius: art.radius
@@ -43,3 +97,3 @@ Item {
         property real highlight: art.highlight
-        property real imageReady: image.status === Image.Ready ? 1 : 0
+        property real imageReady: art.status === Image.Ready ? 1 : 0
         fragmentShader: "shaders/rounded-clip.frag.qsb"
```

### `8328e78` Discover: the filters stay on one row at any width

This change is more than single-line swaps, so it is shown as a diff (`-` before, `+` after).

```diff
diff --git a/src/ui/DiscoverPage.qml b/src/ui/DiscoverPage.qml
index 01858fe..8b50aca 100644
--- a/src/ui/DiscoverPage.qml
+++ b/src/ui/DiscoverPage.qml
@@ -5,5 +5,5 @@ import CorporalJackie.Player   // KeyedList
 // Discover: one list at a time, the whole of it (more loads as it
-// scrolls). Filters on one row: the type, the add-on, its list, the genre,
-// and a filter of this list when the list can be searched. Searching every
-// add-on is the box at the top of the page.
+// scrolls). The type chips, then one row of filters: the add-on, its list,
+// the genre, the year, and a filter of this list when the list can be
+// searched. Searching every add-on is the box at the top of the page.
 Item {
@@ -74,5 +74,19 @@ Item {
         }
-        Flow {
+        // One row at any width: the boxes keep their usual widths when they
+        // fit and all narrow by the same share when they do not, down to
+        // 90 x scale each. Was a Flow, which wrapped Filter this list (and
+        // on narrow windows the year and genre) to a second line.
+        Row {
+            id: filterRow
+            objectName: "filterRow"
             width: parent.width
             spacing: Theme.s(8)
+            readonly property real catalogWidth: Math.min(Theme.s(340), Math.max(Theme.s(220), discoverPage.width * 0.32))
+            readonly property var wanted: [
+                addonBox.visible ? Theme.s(190) : 0, catalogWidth, genreBox.visible ? Theme.s(180) : 0,
+                yearBox.visible ? Theme.s(150) : 0, listSearch.visible ? Theme.s(240) : 0]
+            readonly property int shown: wanted.filter(w => w > 0).length
+            readonly property real share: Math.min(1, (width - spacing * Math.max(0, shown - 1))
+                                                      / Math.max(1, wanted.reduce((a, b) => a + b, 0)))
+            function fit(i) { return Math.max(Theme.s(90), Math.floor(wanted[i] * share)) }
             AppCombo {
@@ -81,3 +95,3 @@ Item {
                 visible: discoverPage.addons.length > 1
-                width: Theme.s(190)
+                width: filterRow.fit(0)
                 Accessible.name: "Add-on"
@@ -93,3 +107,3 @@ Item {
                 objectName: "catalogPicker"
-                width: Math.min(Theme.s(340), Math.max(Theme.s(220), discoverPage.width * 0.32))
+                width: filterRow.fit(1)
                 Accessible.name: "List"
@@ -104,3 +118,3 @@ Item {
                 visible: browser.genres.length > 0
-                width: Theme.s(180)
+                width: filterRow.fit(2)
                 Accessible.name: "Genre"
@@ -115,3 +129,3 @@ Item {
                 visible: browser.years.length > 0
-                width: Theme.s(150)
+                width: filterRow.fit(3)
                 Accessible.name: "Year"
@@ -127,3 +141,3 @@ Item {
                 visible: discoverPage.open !== null && discoverPage.open.searchable
-                width: Theme.s(240)
+                width: filterRow.fit(4)
                 search: true
```

### `3eb622f` tst_ui: posters stay shown during a resize; Discover filters fit one row

This change is more than single-line swaps, so it is shown as a diff (`-` before, `+` after).

```diff
diff --git a/tests/tst_ui.cpp b/tests/tst_ui.cpp
index 6b5ce5e..680f076 100644
--- a/tests/tst_ui.cpp
+++ b/tests/tst_ui.cpp
@@ -574,2 +574,9 @@ private slots:
                 shot(QStringLiteral("scale-") + QString::fromLatin1(size.name) + QLatin1Char('-') + QString::fromLatin1(top));
+                // Discover's filters stay on one row that fits the page.
+                if (qstrcmp(top, "discover") == 0) {
+                    QQuickItem* row = m_window->findChild<QQuickItem*>(QStringLiteral("filterRow"));
+                    QVERIFY(row);
+                    QTRY_VERIFY2(row->implicitWidth() <= row->width() + 1,
+                                 qPrintable(QStringLiteral("%1 wide in %2").arg(row->implicitWidth()).arg(row->width())));
+                }
             }
@@ -592,2 +599,35 @@ private slots:
 
+    // While the window is dragged bigger, the interface scale and the poster
+    // sizes change many times a second. A poster keeps showing its picture
+    // through that, and gets a sharper decode once the size settles (it used
+    // to go blank on every step, showing only its name).
+    void postersStayDuringAResize()
+    {
+        call("goTop", "home");
+        QQuickItem* heroPoster = m_window->findChild<QQuickItem*>(QStringLiteral("heroPoster"));
+        QVERIFY(heroPoster);
+        QTRY_COMPARE(heroPoster->property("status").toInt(), 1);   // Image.Ready
+        const int before = heroPoster->property("neededWidth").toInt();
+        auto decoded = [&] {
+            return heroPoster->property("image").value<QQuickItem*>()->property("sourceSize").toSize().width();
+        };
+        const int firstDecode = decoded();
+        for (int w = 1280, h = 720; w <= 2560; w += 64, h += 36) {
+            m_window->resize(w, h);
+            QTest::qWait(30);
+            QCOMPARE(heroPoster->property("status").toInt(), 1);
+        }
+        QTRY_VERIFY(heroPoster->property("neededWidth").toInt() > before);
+        // Settled: the decode fits the shown width (no more than a quarter
+        // under it, no more than twice over), and the old one let go.
+        const int needed = heroPoster->property("neededWidth").toInt();
+        QTRY_VERIFY2(decoded() * 1.25 >= needed && decoded() <= needed * 2,
+                     qPrintable(QStringLiteral("decoded %1, shown %2, first %3").arg(decoded()).arg(needed).arg(firstDecode)));
+        QCOMPARE(heroPoster->property("status").toInt(), 1);
+        QVERIFY(heroPoster->property("widthA").toInt() == 0 || heroPoster->property("widthB").toInt() == 0);
+        m_window->resize(1280, 720);
+        QTRY_COMPARE(m_window->findChild<QQuickItem*>(QStringLiteral("sideBar"))->width(), 184.0);
+        noWarnings();
+    }
+
     void playerKeys()
```

### `764f881` ui/README: the sizing rules for future GUI changes

This change is more than single-line swaps, so it is shown as a diff (`-` before, `+` after).

```diff
diff --git a/src/ui/README.md b/src/ui/README.md
index dcca501..8a85d1c 100644
--- a/src/ui/README.md
+++ b/src/ui/README.md
@@ -17 +17,10 @@ The file list is in `QmlFiles.cmake`, used by the app and by `tests/tst_ui`, whi
 Every `Text` sets `textFormat: Text.PlainText`, and `Chip` replaces Basic style's label with such a `Text` (the player's panels draw their own rows). Qt's default (`AutoText`) shows a string that starts with a tag as styled text, and styled text loads `<img src="...">` images, from any server. Titles, track and chapter names come from video files and add-ons, so a crafted file could make the app call a server of its choosing when a menu opened (security review 2026-11-15). `tst_ui` fails on any `Text` in the window that is not plain. A new `Text`, or a control that shows outside text, follows the same rule.
+
+## Every size goes through Theme.s()
+
+The interface scales with the window, from a 10 inch laptop to a 100 inch TV (`docs/GUI_SCALING.md`). Rules for any new or changed QML:
+
+- Write a fixed size of 2 px or more as `Theme.s(n)`, with `n` the size at a 1280 x 720 window: widths, heights, margins, padding, spacing, radii, font sizes, icon sizes, and breakpoints compared against a width. Theme's own sizes (`bodySize`, `controlHeight`, `posterWidth`...) already scale. Leave 1 px lines, multipliers (`* 1.5`, `/ 2`), timings and counts as plain numbers.
+- Do not bind an image's `sourceSize` to its shown size. Use `RoundedArtwork`, which keeps the picture on screen while a resize settles, or a fixed decode size.
+- Lay out for the narrow case too: under a page width of 1100 x scale the side bar keeps only its icons (`Pages.compactSide`), and a row of controls should fit one line (Discover's `filterRow` narrows its boxes by one share).
+- `tst_ui`'s `interfaceFollowsTheWindow` opens every top page at 11 window sizes and fails on a QML warning. Add a new page there, and look at the pictures with `CJ_UI_SHOTS=<folder>` at 10 inch, 14 inch and TV size before calling a GUI change done.
```

### `43c8324` tst_ui: side bar names never cut off between icons-only and full

This change is more than single-line swaps, so it is shown as a diff (`-` before, `+` after).

```diff
diff --git a/src/ui/NavButton.qml b/src/ui/NavButton.qml
index a000e33..7884c1a 100644
--- a/src/ui/NavButton.qml
+++ b/src/ui/NavButton.qml
@@ -29,2 +29,3 @@ ItemDelegate {
         Text {
+            objectName: "navLabel"
             textFormat: Text.PlainText
diff --git a/tests/tst_ui.cpp b/tests/tst_ui.cpp
index 680f076..107ad43 100644
--- a/tests/tst_ui.cpp
+++ b/tests/tst_ui.cpp
@@ -588,2 +588,19 @@ private slots:
 
+        // Between icons-only and full, every side bar name fits whole (a
+        // window just over the switch used to show "Disco…", "Setti…").
+        p.setInterfaceSize(QStringLiteral("auto"));
+        for (int w = 853; w <= 1600; w += 16) {
+            m_window->resize(w, qMax(454, w * 9 / 16));
+            QTRY_COMPARE(m_window->width(), w);
+            QTest::qWait(10);
+            const auto labels = m_window->findChildren<QQuickItem*>(QStringLiteral("navLabel"));
+            QVERIFY(!labels.isEmpty());
+            for (QQuickItem* label : labels) {
+                if (label->isVisible())
+                    QVERIFY2(!label->property("truncated").toBool(),
+                             qPrintable(QStringLiteral("\"%1\" cut at window width %2")
+                                            .arg(label->property("text").toString()).arg(w)));
+            }
+        }
+
         // A fixed size wins over the window's.
```

### `5da2b23` ui_gallery: pictures of the window with a realistic made-up catalog

Shown as a diff (`-` before, `+` after).

```diff
diff --git a/docs/images/gui-scaling/10in-1280x800-at-150pc-home.png b/docs/images/gui-scaling/10in-1280x800-at-150pc-home.png
deleted file mode 100644
index e9ecdcc..0000000
Binary files a/docs/images/gui-scaling/10in-1280x800-at-150pc-home.png and /dev/null differ
diff --git a/docs/images/gui-scaling/11in-1366x768-at-100pc-home.png b/docs/images/gui-scaling/11in-1366x768-at-100pc-home.png
deleted file mode 100644
index 88f2e6a..0000000
Binary files a/docs/images/gui-scaling/11in-1366x768-at-100pc-home.png and /dev/null differ
diff --git a/docs/images/gui-scaling/13in-1920x1200-at-150pc-home.png b/docs/images/gui-scaling/13in-1920x1200-at-150pc-home.png
deleted file mode 100644
index adcaf50..0000000
Binary files a/docs/images/gui-scaling/13in-1920x1200-at-150pc-home.png and /dev/null differ
diff --git a/docs/images/gui-scaling/14in-1920x1080-at-150pc-home.png b/docs/images/gui-scaling/14in-1920x1080-at-150pc-home.png
deleted file mode 100644
index b569d2c..0000000
Binary files a/docs/images/gui-scaling/14in-1920x1080-at-150pc-home.png and /dev/null differ
diff --git a/docs/images/gui-scaling/15in-1920x1080-at-125pc-home.png b/docs/images/gui-scaling/15in-1920x1080-at-125pc-home.png
deleted file mode 100644
index 842b79e..0000000
Binary files a/docs/images/gui-scaling/15in-1920x1080-at-125pc-home.png and /dev/null differ
diff --git a/docs/images/gui-scaling/24in-1920x1080-at-100pc-home.png b/docs/images/gui-scaling/24in-1920x1080-at-100pc-home.png
deleted file mode 100644
index beb5ae9..0000000
Binary files a/docs/images/gui-scaling/24in-1920x1080-at-100pc-home.png and /dev/null differ
diff --git a/docs/images/gui-scaling/27in-2560x1440-at-100pc-home.png b/docs/images/gui-scaling/27in-2560x1440-at-100pc-home.png
deleted file mode 100644
index 4ebcca8..0000000
Binary files a/docs/images/gui-scaling/27in-2560x1440-at-100pc-home.png and /dev/null differ
diff --git a/docs/images/gui-scaling/32in-3840x2160-at-100pc-home.png b/docs/images/gui-scaling/32in-3840x2160-at-100pc-home.png
deleted file mode 100644
index a0ad264..0000000
Binary files a/docs/images/gui-scaling/32in-3840x2160-at-100pc-home.png and /dev/null differ
diff --git a/docs/images/gui-scaling/tv-1920x1080-at-100pc-home.png b/docs/images/gui-scaling/tv-1920x1080-at-100pc-home.png
deleted file mode 100644
index c05762d..0000000
Binary files a/docs/images/gui-scaling/tv-1920x1080-at-100pc-home.png and /dev/null differ
diff --git a/docs/images/gui-scaling/tv-3840x2160-at-150pc-home.png b/docs/images/gui-scaling/tv-3840x2160-at-150pc-home.png
deleted file mode 100644
index ee649f9..0000000
Binary files a/docs/images/gui-scaling/tv-3840x2160-at-150pc-home.png and /dev/null differ
diff --git a/docs/images/gui-scaling/tv-3840x2160-at-300pc-home.png b/docs/images/gui-scaling/tv-3840x2160-at-300pc-home.png
deleted file mode 100644
index cc0ebc9..0000000
Binary files a/docs/images/gui-scaling/tv-3840x2160-at-300pc-home.png and /dev/null differ
diff --git a/tests/CMakeLists.txt b/tests/CMakeLists.txt
index 11af75b..8be3ec9 100644
--- a/tests/CMakeLists.txt
+++ b/tests/CMakeLists.txt
@@ -79,2 +79,6 @@ cj_add_ui_module(tst_ui)
 
+# Pictures of the window for docs and pull requests (not a test; ctest does
+# not run it). See gallery/ui_gallery.cpp for how to run it.
+add_subdirectory(gallery)
+
 # Benchmark: the player (bench_player) in its own process against a local
diff --git a/tests/gallery/CMakeLists.txt b/tests/gallery/CMakeLists.txt
new file mode 100644
index 0000000..d55b088
--- /dev/null
+++ b/tests/gallery/CMakeLists.txt
@@ -0,0 +1,5 @@
+# Its own folder: a QML module's output folder can serve only one target.
+qt_add_executable(ui_gallery ui_gallery.cpp ../FakeHttpServer.h ../FakeTarget.h)
+target_link_libraries(ui_gallery PRIVATE cj_common cj_app Qt6::Test Qt6::Gui Qt6::Quick)
+target_include_directories(ui_gallery PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/..)
+cj_add_ui_module(ui_gallery)
diff --git a/tests/gallery/ui_gallery.cpp b/tests/gallery/ui_gallery.cpp
new file mode 100644
index 0000000..0e06ed3
--- /dev/null
+++ b/tests/gallery/ui_gallery.cpp
@@ -0,0 +1,303 @@
+// Pictures of the window for the docs and pull requests, at one screen size
+// per run. Not a test: ctest does not run it. It fills the app with a made-up
+// add-on (36 invented titles with drawn posters) and three Continue Watching
+// entries, so the pictures look like the app in use, not like the test data.
+//
+//   CJ_GALLERY_OUT    folder for the pictures (required)
+//   CJ_GALLERY_SIZE   name,width,height,setting   e.g. 14in,1280,641,auto
+//                     width and height are the window in logical pixels;
+//                     setting is the Interface size (auto, tv, 100, ...)
+//   QT_SCALE_FACTOR   the screen's display scaling (1.5 for 150%), so the
+//                     pictures have the screen's real pixel count
+//
+// The interface size is set through a property, so the same file also builds
+// against a version of the app from before the setting existed.
+
+#include "PlayerApplication.h"
+#include "CatalogBrowser.h"
+#include "FakeHttpServer.h"
+#include "FakeTarget.h"
+#include "KeyedListModel.h"
+#include "Library.h"
+#include "LibraryDatabase.h"
+#include "PlaybackSession.h"
+#include "Preferences.h"
+#include "StremioAdapter.h"
+#include "TorrentTransport.h"
+
+#include <QDateTime>
+#include <QDir>
+#include <QGuiApplication>
+#include <QJsonArray>
+#include <QJsonDocument>
+#include <QJsonObject>
+#include <QPainter>
+#include <QPainterPath>
+#include <QQmlApplicationEngine>
+#include <QQmlContext>
+#include <QQuickItem>
+#include <QQuickWindow>
+#include <QRandomGenerator>
+#include <QTemporaryDir>
+#include <QTest>
+
+#include <memory>
+
+using namespace cj;
+using test::FakeHttpServer;
+
+namespace {
+
+class FakeVideoSurface : public QQuickItem
+{
+    Q_OBJECT
+    Q_PROPERTY(cj::PlaybackSession* playbackSession MEMBER m_session NOTIFY sessionChanged)
+    Q_PROPERTY(bool covered MEMBER m_covered)
+signals:
+    void sessionChanged();
+
+private:
+    PlaybackSession* m_session = nullptr;
+    bool m_covered = false;
+};
+
+struct Title { const char* name; const char* year; const char* genre; };
+
+// Invented titles only.
+const Title kFilms[] = {
+    {"The Salt Road", "2024", "Drama"}, {"Northern Lights", "2023", "Drama"}, {"Paper Moons", "2022", "Comedy"},
+    {"Glass Harbor", "2024", "Thriller"}, {"The Long Quiet", "2021", "Drama"}, {"Copper Sky", "2023", "Western"},
+    {"Little Engines", "2022", "Family"}, {"After the Rain", "2024", "Romance"}, {"Static Hearts", "2021", "Sci-Fi"},
+    {"Orchard Street", "2023", "Comedy"}, {"The Lantern Keeper", "2022", "Fantasy"}, {"Midnight Ferry", "2024", "Thriller"},
+};
+const Title kSeries[] = {
+    {"Harbor Lights", "2023", "Drama"}, {"The Cartographers", "2024", "Adventure"}, {"Night Shift", "2022", "Comedy"},
+    {"Tidewater", "2021", "Mystery"}, {"Signal Fire", "2024", "Sci-Fi"}, {"The Bakery", "2023", "Comedy"},
+    {"Ironwood", "2022", "Western"}, {"Blue Hour", "2024", "Drama"}, {"Wild Acre", "2021", "Family"},
+    {"Echo Valley", "2023", "Mystery"}, {"The Archive", "2022", "Thriller"}, {"Low Tide", "2024", "Drama"},
+};
+const Title kClassics[] = {
+    {"The Iron Bell", "1954", "Drama"}, {"Desert Song", "1961", "Western"}, {"A Quiet Town", "1948", "Drama"},
+    {"The Fog Line", "1957", "Mystery"}, {"Summer at Wren", "1963", "Romance"}, {"Starlight Express", "1952", "Comedy"},
+    {"Lost River", "1959", "Adventure"}, {"The Clockmaker", "1950", "Fantasy"}, {"High Window", "1946", "Thriller"},
+    {"Dance of Kites", "1966", "Family"}, {"Grey Harbour", "1955", "Drama"}, {"The Last Waltz Inn", "1949", "Romance"},
+};
+
+// A poster: two-colour sky, a motif, the title in large letters.
+QImage poster(const QString& title, int seed, int w = 400, int h = 600)
+{
+    static const char* palettes[][3] = {
+        {"#f4a259", "#5b8e7d", "#1b2a41"}, {"#e76f51", "#264653", "#f4e9cd"}, {"#ffb4a2", "#6d6875", "#1d1d2c"},
+        {"#a8dadc", "#457b9d", "#1d3557"}, {"#e9c46a", "#2a9d8f", "#132a13"}, {"#f1faee", "#e63946", "#1d3557"},
+        {"#d4a373", "#606c38", "#283618"}, {"#cdb4db", "#5e548e", "#231942"}, {"#ffd166", "#ef476f", "#073b4c"},
+        {"#90e0ef", "#0077b6", "#03045e"}, {"#f8edeb", "#b56576", "#355070"}, {"#ffe8d6", "#cb997e", "#3f4238"},
+    };
+    QRandomGenerator rng(seed * 7919 + 13);
+    const auto& pal = palettes[(seed * 7) % 12];
+    QImage img(w, h, QImage::Format_RGB32);
+    QPainter p(&img);
+    p.setRenderHint(QPainter::Antialiasing);
+    QLinearGradient sky(0, 0, 0, h);
+    sky.setColorAt(0, QColor(pal[2]));
+    sky.setColorAt(0.75, QColor(pal[1]));
+    sky.setColorAt(1, QColor(pal[0]));
+    p.fillRect(img.rect(), sky);
+    p.setPen(Qt::NoPen);
+    switch ((seed + seed / 4) % 4) {
+    case 0: {   // a sun over hills
+        p.setBrush(QColor(pal[0]));
+        p.drawEllipse(QPointF(w * (0.3 + rng.bounded(40) / 100.0), h * 0.38), w * 0.18, w * 0.18);
+        for (int layer = 0; layer < 3; ++layer) {
+            QPainterPath hill;
+            hill.moveTo(0, h);
+            const double base = h * (0.62 + layer * 0.08);
+            for (int x = 0; x <= w; x += w / 8)
+                hill.lineTo(x, base - rng.bounded(h / 10));
+            hill.lineTo(w, h);
+            p.setBrush(QColor(pal[2]).lighter(100 + layer * 25));
+            p.drawPath(hill);
+        }
+        break;
+    }
+    case 1: {   // a skyline
+        p.setBrush(QColor(pal[0]).lighter(120));
+        p.drawEllipse(QPointF(w * 0.72, h * 0.22), w * 0.09, w * 0.09);
+        p.setBrush(QColor(pal[2]).darker(130));
+        for (int x = 0; x < w; x += w / 10) {
+            const int bh = h / 6 + rng.bounded(h / 3);
+            p.drawRect(x, h * 0.78 - bh, w / 10 - 4, bh + h);
+        }
+        break;
+    }
+    case 2: {   // rings
+        p.setBrush(Qt::NoBrush);
+        for (int i = 0; i < 6; ++i) {
+            p.setPen(QPen(QColor(i % 2 ? pal[0] : pal[1]), w * 0.025));
+            p.drawEllipse(QPointF(w / 2, h * 0.4), w * (0.08 + i * 0.06), w * (0.08 + i * 0.06));
+        }
+        p.setPen(Qt::NoPen);
+        break;
+    }
+    default: {  // a figure on a horizon
+        p.setBrush(QColor(pal[2]).darker(150));
+        p.drawRect(0, h * 0.7, w, h);
+        p.drawEllipse(QPointF(w * 0.5, h * 0.52), w * 0.045, w * 0.045);
+        p.drawRoundedRect(QRectF(w * 0.46, h * 0.56, w * 0.08, h * 0.16), w * 0.03, w * 0.03);
+        break;
+    }
+    }
+    // The title.
+    QLinearGradient shade(0, h * 0.7, 0, h);
+    shade.setColorAt(0, QColor(0, 0, 0, 0));
+    shade.setColorAt(1, QColor(0, 0, 0, 170));
+    p.fillRect(QRectF(0, h * 0.7, w, h * 0.3), shade);
+    QFont f(QStringLiteral("DejaVu Serif"));
+    f.setPixelSize(w / 9);
+    f.setBold(true);
+    f.setLetterSpacing(QFont::PercentageSpacing, 104);
+    p.setFont(f);
+    p.setPen(QColor(QStringLiteral("#fbf7ef")));
+    p.drawText(QRectF(w * 0.06, h * 0.72, w * 0.88, h * 0.24), Qt::AlignHCenter | Qt::AlignVCenter | Qt::TextWordWrap,
+               title.toUpper());
+    return img;
+}
+
+} // namespace
+
+class UiGallery : public QObject
+{
+    Q_OBJECT
+
+private slots:
+    void pictures()
+    {
+        const QString out = qEnvironmentVariable("CJ_GALLERY_OUT");
+        const QStringList size = qEnvironmentVariable("CJ_GALLERY_SIZE", QStringLiteral("default,1280,720,auto")).split(QLatin1Char(','));
+        QVERIFY2(!out.isEmpty() && size.size() == 4, "set CJ_GALLERY_OUT and CJ_GALLERY_SIZE");
+        QDir().mkpath(out);
+        PlayerApplication::useLeftToRight();
+        QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
+        qmlRegisterType<FakeVideoSurface>("CorporalJackie.Player", 1, 0, "VideoSurface");
+        qmlRegisterType<KeyedListModel>("CorporalJackie.Player", 1, 0, "KeyedList");
+        qmlRegisterUncreatableType<PlaybackSession>("CorporalJackie.Player", 1, 0, "Session", QStringLiteral("app's"));
+        qmlRegisterUncreatableMetaObject(cj::staticMetaObject, "CorporalJackie.Player", 1, 0, "Playback", QStringLiteral("enums"));
+
+        QTemporaryDir root;
+        QVERIFY(root.isValid());
+
+        // The made-up add-on: three catalogs, a poster file per title.
+        FakeHttpServer server;
+        QJsonObject manifest{
+            {"id", "org.example.gallery"}, {"version", "1.0.0"}, {"name", "Example Films"},
+            {"types", QJsonArray{"movie", "series"}}, {"idPrefixes", QJsonArray{"ex"}},
+            {"resources", QJsonArray{"catalog", "meta", "stream"}},
+        };
+        QJsonArray catalogs;
+        const QJsonArray genres{"Drama", "Comedy", "Thriller", "Sci-Fi", "Family", "Western"};
+        int seed = 0;
+        QHash<QString, QString> posterOf;
+        auto addCatalog = [&](const char* type, const char* id, const char* name, const Title* titles, int count) {
+            catalogs.append(QJsonObject{{"type", type}, {"id", id}, {"name", name},
+                                        {"extra", QJsonArray{QJsonObject{{"name", "search"}}, QJsonObject{{"name", "skip"}},
+                                                             QJsonObject{{"name", "genre"}, {"options", genres}}}}});
+            QJsonArray metas;
+            for (int i = 0; i < count; ++i, ++seed) {
+                const QString itemId = QStringLiteral("ex%1").arg(seed);
+                const QString file = root.filePath(itemId + QStringLiteral(".png"));
+                QVERIFY(poster(QString::fromUtf8(titles[i].name), seed).save(file));
+                FakeHttpServer::Answer a;
+                a.contentType = "image/png";
+                a.filePath = file;
+                server.set(QStringLiteral("/img/%1.png").arg(itemId), a);
+                const QString url = server.base() + QStringLiteral("/img/%1.png").arg(itemId);
+                posterOf.insert(QString::fromUtf8(titles[i].name), url);
+                const QJsonObject meta{{"id", itemId}, {"type", type}, {"name", titles[i].name},
+                                       {"releaseInfo", titles[i].year}, {"genres", QJsonArray{titles[i].genre}},
+                                       {"poster", url}};
+                metas.append(meta);
+                server.setJson(QStringLiteral("/g/meta/%1/%2.json").arg(QString::fromLatin1(type), itemId),
+                               QJsonDocument(QJsonObject{{"meta", meta}}).toJson(QJsonDocument::Compact));
+            }
+            server.setJson(QStringLiteral("/g/catalog/%1/%2.json").arg(QString::fromLatin1(type), QString::fromLatin1(id)),
+                           QJsonDocument(QJsonObject{{"metas", metas}}).toJson(QJsonDocument::Compact));
+        };
+        addCatalog("movie", "popular", "Popular", kFilms, 12);
+        addCatalog("series", "new", "New series", kSeries, 12);
+        addCatalog("movie", "classics", "Classics", kClassics, 12);
+        manifest.insert("catalogs", catalogs);
+        server.setJson(QStringLiteral("/g/manifest.json"), QJsonDocument(manifest).toJson(QJsonDocument::Compact));
+
+        PlayerApplication core(root.filePath(QStringLiteral("data")), root.filePath(QStringLiteral("cache")));
+        BrokerSettings s = core.brokerSettings();
+        s.loopbackOnly = true;
+        TorrentTransport torrents(s);
+        FakeTarget target;
+        core.start(&target, torrents, false);
+        core.addons().uninstallDefaults();
+        core.preferences().choosePrivacy(false, false, false, false);
+        core.browser().installAddon(server.base() + QStringLiteral("/g/manifest.json"));
+        QTRY_COMPARE(core.browser().addons().size(), 1);
+
+        // Continue Watching: three titles part-way through.
+        const struct { const char* name; int seedOf; double position, duration; } watching[] = {
+            {"Glass Harbor", 3, 2350, 6480}, {"Harbor Lights", 12, 1300, 3100}, {"The Iron Bell", 24, 4100, 5600},
+        };
+        qint64 now = QDateTime::currentMSecsSinceEpoch();
+        for (const auto& w : watching) {
+            HistoryEntry e;
+            e.adapter = QStringLiteral("stremio");
+            e.itemId = QStringLiteral("ex%1").arg(w.seedOf);
+            e.itemType = w.seedOf >= 12 && w.seedOf < 24 ? QStringLiteral("series") : QStringLiteral("movie");
+            e.itemName = QString::fromUtf8(w.name);
+            e.videoId = e.itemId;
+            e.key = QStringLiteral("stremio:%1:%1").arg(e.itemId);
+            e.position = w.position;
+            e.duration = w.duration;
+            e.updatedAt = now--;
+            e.source = PlayableSource::fromUrl(QUrl(QStringLiteral("http://127.0.0.1:1/x.mkv")), e.itemName);
+            e.poster = posterOf.value(e.itemName);
+            core.storage().record(e);
+        }
+        QTRY_COMPARE(core.library().continueWatching().size(), 3);
+
+        QQmlApplicationEngine engine;
+        core.exposeTo(engine.rootContext());
+        engine.load(QUrl(QStringLiteral("qrc:/CorporalJackie/Main.qml")));
+        QVERIFY(!engine.rootObjects().isEmpty());
+        auto* window = qobject_cast<QQuickWindow*>(engine.rootObjects().first());
+        QVERIFY(window);
+        window->show();
+        QVERIFY(QTest::qWaitForWindowExposed(window));
+        core.preferences().setProperty("interfaceSize", size.at(3));
+        window->resize(size.at(1).toInt(), size.at(2).toInt());
+        QTRY_COMPARE(window->width(), size.at(1).toInt());
+        QQuickItem* pages = window->findChild<QQuickItem*>(QStringLiteral("pages"));
+        QVERIFY(pages);
+
+        auto shoot = [&](const QString& page) {
+            QTest::qWait(1500);   // posters load, the resize double buffer settles
+            QVERIFY(window->grabWindow().save(QDir(out).filePath(size.at(0) + QLatin1Char('-') + page + QStringLiteral(".png"))));
+        };
+        QVERIFY(QMetaObject::invokeMethod(pages, "goTop", Q_ARG(QVariant, QStringLiteral("home"))));
+        shoot(QStringLiteral("home"));
+        // Home again, scrolled past the hero to the add-on's rows.
+        QQuickItem* hero = window->findChild<QQuickItem*>(QStringLiteral("homeHero"));
+        QVERIFY(hero);
+        QQuickItem* flick = hero;
+        while (flick && !flick->inherits("QQuickFlickable"))
+            flick = flick->parentItem();
+        QVERIFY(flick);
+        const double end = qMax(0.0, flick->property("contentHeight").toDouble() - flick->height());
+        flick->setProperty("contentY", qMin(end, hero->mapToItem(flick->property("contentItem").value<QQuickItem*>(), QPointF(0, hero->height())).y()));
+        shoot(QStringLiteral("home-rows"));
+        flick->setProperty("contentY", 0);
+        // Discover with its first list open.
+        QVERIFY(QMetaObject::invokeMethod(pages, "openDiscover"));
+        shoot(QStringLiteral("discover"));
+        QVERIFY(QMetaObject::invokeMethod(window, "toggleSettings"));
+        shoot(QStringLiteral("settings"));
+    }
+};
+
+QTEST_MAIN(UiGallery)
+#include "ui_gallery.moc"
```

### `05d6d18` TV: lay the page out as at 1280 x 720, stretched to the screen

Shown as a diff (`-` before, `+` after).

```diff
diff --git a/src/ui/Main.qml b/src/ui/Main.qml
index 87573a0..4bcbf09 100644
--- a/src/ui/Main.qml
+++ b/src/ui/Main.qml
@@ -60,11 +60,15 @@ Window {
     // A TV is watched from 2 to 4 m, a desk monitor from about 0.6 m. On a
-    // TV the window's size alone leaves text too small to read from the
-    // sofa, so Auto makes everything 1.6 times larger on a screen that says
-    // it is 45 inch or more (on a 55 inch 1080p TV seen from 2.5 m, 15 px
-    // body text looks the size 8 px does on a 24 inch 1080p monitor at
-    // 0.6 m; 1.6 times brings it to about 13).
-    // "tv" in Settings does the same on any screen, for a TV that reports no
-    // size or a small one. Capped at 3.
+    // TV the page is laid out as at 1280 x 720 and stretched to fill the
+    // screen: the window's ratio without Auto's 60% damping (1.5 on a 1080p
+    // TV, 3 on a 4K TV at 100%). Everything is then the same share of the
+    // screen on any TV. (Until 2026-11-30 the TV size was 1.6 times Auto,
+    // 2.0 on a 1080p TV: the header and hero filled the screen and the
+    // poster rows started below it.)
+    // Auto does this on a screen that says it is 45 inch or more; "tv" in
+    // Settings does it on any screen, for a TV that reports no size or a
+    // small one. Capped at 3.
     readonly property bool tvDistance: preferences.interfaceSize === "tv"
         || (preferences.interfaceSize === "auto" && screenInches >= 45)
+    readonly property real tvScale:
+        Math.max(0.85, Math.min(3, Math.round(Math.min(width / 1280, height / 720) * 20) / 20))
     Binding {
@@ -73,3 +77,3 @@ Window {
         value: preferences.interfaceSize === "auto" || preferences.interfaceSize === "tv"
-            ? Math.min(3, Math.round(root.fitScale * (root.tvDistance ? 1.6 : 1) * 20) / 20)
+            ? (root.tvDistance ? root.tvScale : root.fitScale)
             : Number(preferences.interfaceSize) / 100
diff --git a/tests/tst_ui.cpp b/tests/tst_ui.cpp
index 107ad43..b21b287 100644
--- a/tests/tst_ui.cpp
+++ b/tests/tst_ui.cpp
@@ -560,5 +560,5 @@ private slots:
             {"32in-3840x2160-at-100pc", 3840, 2081, 2.0, "auto"},
-            {"tv-3840x2160-at-300pc", 1280, 641, 1.45, "tv"},    // 0.9 x 1.6
-            {"tv-1920x1080-at-100pc", 1920, 1001, 2.0, "tv"},    // 1.25 x 1.6
-            {"tv-3840x2160-at-150pc", 2560, 1361, 2.5, "tv"},    // 1.55 x 1.6
+            {"tv-3840x2160-at-300pc", 1280, 641, 0.9, "tv"},     // 641 / 720, undamped
+            {"tv-1920x1080-at-100pc", 1920, 1001, 1.4, "tv"},    // 1001 / 720
+            {"tv-3840x2160-at-150pc", 2560, 1361, 1.9, "tv"},    // 1361 / 720
         };
```

### `d432abc` docs: new before/after pictures from ui_gallery, full colour, real pixels

Removes the eleven `docs/images/gui-scaling/*-home.png` side-by-side pictures and adds 28 JPEGs, `<size>-<page>-<before|after>.jpg`.

### Next-episode card, Configure, Copy Link and Open in VLC (2026-12-28)

The player's next-episode card (`UpNextCard.qml`) is drawn at 1280 x 720 sizes through `Theme.s()`: 360 wide (held to the window less 24 on a narrow window), a 112 x 63 still, 15 px title and 12 px line above it, the shared `AppButton`s, 24 from the right edge and 24 above the control bar (32 from the bottom when the bar is hidden). It uses the player's colours (`pPanel`, `pText`, `pMuted`). On a phone it shows only while the controls are hidden, because the phone's centred play and jump buttons sit where it would go. The episode still is a `RoundedArtwork`, so its decode does not follow the card's size. Checked with `ui_gallery` at 10 and 14 inch, 1080p TV, Android TV and a phone (`player-up-next`, `player-up-next-bar-hidden`, `player-up-next-countdown`).

The Add-ons page's Configure button is the same `AppButton` as Remove, beside it on a desk and in the open card's row on a phone or a TV. The player settings card has two more `PanelRow`s, Copy Link and Open in VLC (Android: Open with…); Copy Link is hidden on a TV.

### Add-on store, calendar and Discover's preview (2026-12-28)

All drawn at 1280 x 720 sizes through `Theme.s()`, and checked with `ui_gallery` on a computer, a phone upright and a TV (`addon-store`, `calendar`, `discover-preview`, `detail-trailer`, `settings-language`).

- **Add-on store** (`AddonStoreList.qml`): a second tab of the Add-ons page. The list makes only the rows on screen, so a directory of hundreds of add-ons scrolls as lightly as ten.
- **Calendar** (`CalendarPage.qml`, opened from the Library): where there is room, the month on one side and the coming episodes on the other; on a narrow page the month stands on top, with a dot for each episode in place of its name.
- **Preview** (`DiscoverPreview.qml`): a card beside the poster the pointer rests on, on the side with room. It comes after 1.5 s on one poster and is exactly as wide as the poster; where a language's word for Open is long, the two small buttons go under it (tst_ui `discoverPreviewFits`). It needs a pointer, so a phone and a TV do not have it.
