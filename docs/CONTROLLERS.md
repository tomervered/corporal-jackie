# Gamepads, TV remotes and focus mode

Corporal Jackie can be used without a mouse: with a gamepad on a PC, a phone or an Android TV, and with an Android TV's remote. This file says how the input arrives, what each button does, and how the focus moves. It is also the reference for a later web TV app (webOS, Tizen), which should copy the button maps and the focus rules.

## Where the input comes from

All of it goes through one object, `InputRouter` (`src/app/InputRouter.cpp`), which QML sees as `input`.

- **Gamepads on Windows and macOS**: SDL3, read on the GUI thread on a timer: four times a second while no pad is there (to see one plugged in), 60 times a second while one is. A pad already plugged in when the app starts is opened at start (`SDL_GetGamepads`). A button only counts while the app's window is in front (`QGuiApplication::applicationState()`), so a game in another window does not pause a video here. SDL3 is optional at build time (`find_package(SDL3)` in `cmake/Dependencies.cmake`); the Windows and macOS CI builds require it (`-DCJ_REQUIRE_SDL3=ON`). Linux builds without it today (Ubuntu 24.04 has no SDL3 package). Set `CJ_NO_GAMEPAD=1` to keep SDL off (the tests do).
- **Gamepads on Android**: `JackieActivity` (`packaging/android/src/...`), the app's activity, which is Qt's with two overrides. Key and motion events from a device that is a gamepad or joystick go to C++ as buttons and axes (`nativeButton`, `nativeAxis`) and not to Qt, which would turn A, B, X, Y into unknown keys and drop the sticks, triggers and hat D-pads. It also counts the gamepads (`InputManager.InputDeviceListener`).
- **TV remotes**: Qt already turns the D-pad into arrow keys, OK into Enter or Select, and Back into Back. They reach the pages as keys. In the player on an Android TV, the arrows and OK act as a gamepad's D-pad and A (the bar's ring), not the keyboard's seek keys, with one difference: while the bar is hidden, left and right jump 10 s back or forward (held: on, 30 s a step after a while). Up, down and OK show the bar. The volume is the TV's own. Back closes a panel, hides the bar, then ends the video (it never plays on unseen); on Home it leaves the app.
- **A pad Android calls virtual** (adb's `input gamepad keyevent`): a key that comes from a gamepad source, or is a gamepad-only button (A, B, X, Y, shoulders, Start, Select), goes to InputRouter too.
- **Keyboard and mouse**: as before. A mouse on an Android TV works as on a PC.

`input.tvDevice` is true on an Android TV (`UiModeManager` says television, or the device has the leanback feature), or with `CJ_TV_LAYOUT=1`. The pages then get their TV layout (docs/GUI_SCALING.md).

## What the buttons do

The pages (Tomer, 2026-12-13, a mix of Netflix's and Xbox's):

| Button | Does |
|---|---|
| D-pad, left stick | Move between controls (held: repeats) |
| A | Select (Enter) |
| B | Back (Escape) |
| LB / RB | The page before / after: Home, Discover, Library, Downloads, Add-ons, Local (on a TV also Settings, then round) |
| LT / RT | A screen up / down in the page (held: repeats) |
| Y | Search |

The player (Tomer, 2026-12-14: both move pads move, the right stick is the media):

| Button | Does |
|---|---|
| A | Press the ringed button; with no ring, pause or play and show the bar |
| B | Close an open panel; else take the ring away; else hide the bar; else go to the pages |
| X | Audio and subtitles |
| D-pad, left stick | Move a ring over the player's buttons (the first press shows the bar and rings Play); A presses the ringed button. Left and right go along the bar and on past its last button to Back and Close at the top; up goes to them too, down comes back. In an open panel: through its rows; on a slider: its steps |
| Right stick left / right | 10 s back / forward; held, every 0.3 s, 30 s a step after a while |
| Right stick up / down | Volume up / down, 5 a step, every 0.15 s while held |
| LT / RT | 1 min back / forward; held, keeps going |
| LB / RB | Previous / next chapter |
| View | Volume pop-up (a phone or a TV: steps the volume button, muted, 100 %, 150 %) |
| Menu | Player settings |
| Right stick click | Stats for nerds |

`InputRouter::actionFor()` holds both maps; `tst_app gamepadMaps` checks them, and `tst_gamepad` presses a pretend pad inside SDL itself (built where SDL3 is found). In the pages, the D-pad, A and B are sent as the keys they stand for, so every control that works with the keyboard works with a gamepad too. The other buttons arrive in `Main.qml` as `input.onAction(name, repeat)`. Menu (Start) in the pages is `menu`: it continues on the first-run screen and does nothing else yet; while that screen is up, the other page actions wait.

Held buttons repeat after 400 ms, then every 110 ms. A stick counts as pushed past 0.55 and as let go under 0.35, so it does not flicker near the line; the bigger of its two directions wins. The right stick does nothing in the pages. A trigger counts past 0.5.

## No button hints

The app shows no controller button pictures anywhere (Tomer, 2026-12-13: people know a controller by now). Settings has a short manual instead: the "Controller and remote" row under Misc in `SettingsPanel.qml` (on a TV, OK opens it in place; Tomer, 2026-12-15: not a category of its own).

## Focus mode and moving the focus

`input.focusMode` turns on with a gamepad, a remote or an arrow key, and off when the mouse moves a few pixels, clicks or scrolls, or the screen is touched.

The arrow keys (and the D-pad) go to the focused control first: a row of posters moves along, a text field moves its cursor. When the control does not take the key (the row is at its end, a button has nowhere to go), the focus moves to the nearest control in that direction (`moveFocus`): among the visible, enabled controls that take Tab focus inside the pages (or inside the open pop-up), the one whose edge is nearest that way, with a sideways offset counted three times. A list's own place is its current entry. A group that keeps one of its controls current (Settings' categories, the side bar, the TV's tabs) has a `focusEntry()` function: coming into the group from outside lands on that one, not on whichever sits nearest (Tomer, 2026-12-14: up from Picture's rows lit Torrents, the tab above them). The page then scrolls so the control shows whole (`reveal`): a Settings row shows its whole card (`revealWhole`), a TV keeps some of the next row in view, and the page's first control scrolls the page all the way up, so the hero or the subtitle sample above it shows again; Up out of a page that is scrolled down brings the page up first (Tomer, 2026-12-15). A TV Settings row shows its value in words; its switch or drop-down sits there unseen (`focusWhileHidden` on the row's control slot) and still takes the arrows and OK, and counts as the whole row, so the arrows go row by row. A drop-down opens when OK, A or Enter is let go (opened on the press, the release closed it again), and a closed one keeps its value under the arrows, on a TV and on a PC. An opened TV row (the palettes) folds again once the focus leaves it. When nothing in the pages has the focus yet, the first press gives it to the page's own first control (`Pages.focusPage()`: Home's Resume, a grid's first poster) with its ring.

`tst_ui gamepadWalksThePages` walks the pages this way without a mouse: down the page, left into the side bar, down to Library, A, B, LB/RB, Y, the TV tabs.
