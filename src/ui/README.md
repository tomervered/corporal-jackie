# ui — Qt/QML interface

Owns pages, controls and user input. Never calls mpv, libtorrent or the network directly: it binds only to the context properties the app gives it (`session`, `browser`, `library`, `preferences`, `caches`).

- `Main.qml`: the window: video, keyboard and mouse, overlays, and where the parts below go.
- Player: `ControlBar` (one row of icons, the chapters card, and where everything on the bar goes), `SeekBar`, the cards it opens (`TracksCard`, `PlaybackSettingsCard`, `PictureCard`, `VolumeCard`; `PlayerCard` is what all but the volume's share, `CardLine` and `SliderKnob` their small parts), `PlayerPanel` and `PanelRow` (a panel and its rows), `EpisodesPanel` (the episodes of the series that plays), `LinkPopup`, `Toast`, `StatsOverlay`, `ShortcutsOverlay`, and `Format.js` for times and rates.
- `Pages.qml`: the side bar, the header with the search of every add-on, page history and shared keys. Each page is its own file (`HomePage`, `SearchPage`, `DiscoverPage`, `DetailPage`, `StreamsPage`, `LibraryPage`, `AddonsPage`, `FoldersPage` (shown as Local), `DownloadsPage`, `SettingsPanel`) and has `takeFocus()`.
- `ContinueWatching.qml`.
- Pieces: `Theme` (the three looks, their colours, type sizes and spacing; a singleton that Main.qml points at the saved look), `Icon` with `Icons.js` (line icons drawn with Qt Quick Shapes from SVG path data), `IconButton`, `AppButton`, `AppField`, `AppCombo`, `AppSwitch`, `PlainText`, `Muted`, `Heading`, `PageTitle`, `SectionLabel`, `RowItem`, `PosterTile`, `PosterRow`, `NavButton`, `Chip`. `images/logo.png` is the side bar's badge.

- Bare controls: `AbstractButton`, `ItemDelegate`, `Popup`, `Slider`, `ScrollBar`, `ScrollIndicator` size themselves and draw nothing (or a thumb); `Tip`, `AppMenu` with `AppMenuItem`, and `ColorPicker` are finished. They stand on `QtQuick.Templates`, which holds a control's behaviour without a look.

What a page shows is QML; how it is worked out is C++. The streams' and the Library's order and filters (`browser.sortedStreams`, `library.sortedItems`) and a gamepad's way over the player's bar (`PlayerRing`, src/app) are C++, with their own tests.

Do not import `QtQuick.Controls` or `QtQuick.Dialogs`: they bring every Qt style and their own dialogs into the package (about 13 MB) and into every start. File and folder dialogs are the system's, through `FilePicker` (src/app). Use the App* controls: they take the look's colours, and AppCombo shows its entries as plain text. A Theme property must not be named on<Something> (QML reads that as a change handler).

- Languages: every text is marked with `qsTr("...")` (`i18n/README.md`), and the pages turn for Hebrew (`docs/GUI_SCALING.md`, "Right to left").

The file list is in `QmlFiles.cmake`, used by the app and by `tests/tst_ui`, which loads this window against a fake player and fails on any QML warning.

## Text is plain text

Use `PlainText` in place of text is a `PlainText` (`Text`: it with `textFormat: Text.PlainText`), and starts at the right side in a right-to-left language. The controls draw their own words that way too. Qt's default (`AutoText`) shows a string that starts with a tag as styled text, and styled text loads `<img src="...">` images, from any server. Titles, track and chapter names come from video files and add-ons, so a crafted file could make the app call a server of its choosing when a menu opened (security review 2026-11-15). `tst_ui` fails on any `Text` in the window that is not plain. Use `PlainText` for a new text, and in a control that shows outside text.

## Every size goes through Theme.s()

The interface scales with the window, from a 10 inch laptop to a 100 inch TV (`docs/GUI_SCALING.md`). Rules for any new or changed QML:

- Write a fixed size of 2 px or more as `Theme.s(n)`, with `n` the size at a 1280 x 720 window: widths, heights, margins, padding, spacing, radii, font sizes, icon sizes, and breakpoints compared against a width. Theme's own sizes (`bodySize`, `controlHeight`, `posterWidth`...) already scale. Leave 1 px lines, multipliers (`* 1.5`, `/ 2`), timings and counts as plain numbers.
- Do not bind an image's `sourceSize` to its shown size. Use `RoundedArtwork`, which keeps the picture on screen while a resize settles, or a fixed decode size.
- Lay out for the narrow case too: under a page width of 1100 x scale the side bar keeps only its icons (`Pages.compactSide`), and a row of controls should fit one line (Discover's `filterRow` narrows its boxes by one share).
- `tst_ui`'s `interfaceFollowsTheWindow` opens every top page at 11 window sizes and fails on a QML warning. Add a new page there, and look at the pictures with `CJ_UI_SHOTS=<folder>` at 10 inch, 14 inch and TV size before calling a GUI change done.
