# Corporal Jackie

A native desktop media player that browses Stremio add-on catalogs and local files, streams torrents with fast start and seeking, and plays everything through one embedded mpv player.

Built with C++20, Qt 6/QML, libmpv, libtorrent-rasterbar and SQLite. Windows and macOS first, Linux after.

**Status:** Step 6 (library and watch history) done. Browses Stremio add-on catalogs and your own folders, and plays local video files, web links, magnet links, torrent info hashes and .torrent files. The interface talks only to the Session, which sends commands to the mpv target; the contract between them is in [docs/TARGET_CONTRACT.md](docs/TARGET_CONTRACT.md). Torrents reach mpv through a `torrent://` stream protocol backed by the stream broker, with no local HTTP server; the broker's contract is in [docs/BROKER_CONTRACT.md](docs/BROKER_CONTRACT.md) and the protocol is described in [src/transports/README.md](src/transports/README.md). New to the code? [docs/HOW_IT_WORKS.md](docs/HOW_IT_WORKS.md) explains it in plain words. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) maps the layers, the threads, and how a byte gets from a peer to the screen.

When nothing plays, the window shows Home: the video you were last watching with a Resume button, the rest of Continue Watching, then a row for each list of your add-ons and folders. The side bar has Discover (one list at a time, filtered by type, add-on, list and genre), Library (with a calendar of new episodes), Add-ons (install, order, remove, and a store of community add-ons to pick from), Local (open a file or link, and your folders) and Settings. The search box at the top of every page searches every add-on at once. Pick a movie and press Find streams to list its ways to play, best first; for a series, pick an episode. The list can be sorted by seeders or size, and an add-on's results can be hidden. Press **Browse** (B) while watching to open the same pages over the video; the side bar then has a Back to video button. Everything works by keyboard: Tab moves between controls and rows, arrow keys move inside them, Enter opens and Escape goes back. Two add-ons come installed: WikiMaze (lists and details from Wikidata and TVmaze, no streams) and Public Domain Movies (Stremio's list of films whose copyright has run out, with their torrents). One switch on the first-run screen, or in Settings, removes both. Subtitle files next to a video load with it. How it works: [src/sources/README.md](src/sources/README.md).

What the app sends and keeps is listed in [docs/PRIVACY.md](docs/PRIVACY.md), which also ships in the Windows and macOS packages, in their `Legal & Privacy` folder.

How the app handles files and links from strangers (torrents, add-ons, shared exports) is in [docs/SECURITY.md](docs/SECURITY.md).

Corporal Jackie is a hobby project. It is not affiliated with, endorsed by or sponsored by Stremio; it can use Stremio-compatible add-ons. The Windows and macOS builds are not code-signed, so Windows SmartScreen and macOS Gatekeeper will warn on first run, and updates are manual: download the new build.

Corporal Jackie is a media player. It does not provide, host or sell any movies or shows. Add-ons and torrents come from third parties, and finding a video through them does not mean it is licensed. Play only what you have the right to watch, and share only what you have the right to share.

Playing torrents and uploading to other peers are both off until you turn them on, on the first-run screen or in Settings. Torrent peers can see your IP address. Details: [docs/COPYRIGHT_POLICY.md](docs/COPYRIGHT_POLICY.md), [docs/THIRD_PARTY_CONTENT.md](docs/THIRD_PARTY_CONTENT.md), [docs/COPYRIGHT_COMPLAINTS.md](docs/COPYRIGHT_COMPLAINTS.md) and [docs/PRIVACY.md](docs/PRIVACY.md).

Streams from add-ons can also be a file inside a RAR (stored, the way release groups pack video), ZIP or TAR archive, in one or many volumes on the web, or a Usenet post (an NZB and the add-on's news servers); they play with seeking, without unpacking first ([src/packed/README.md](src/packed/README.md)). A Live TV add-on with a channel guide adds a Live TV page: a row per channel with its programmes on a timeline, and a click plays the channel. The player's Cast button sends what plays to a Chromecast or a TV with Chromecast built in, on the same network; torrents and local files are served to that TV by the app ([src/cast/README.md](src/cast/README.md)).

To play a torrent, choose "Open a link…" (U on the pages) and paste a magnet link, drop it on the window, or pass it on the command line. While it loads, the window says what it is doing: looking for peers, getting the file list, buffering with a percentage, or waiting for peers when the swarm goes quiet.

## Using it

Open a file from Local or the file icon at the top of the pages, by dropping it on the window, or by passing its path on the command line. Drop a subtitle file on a playing video to add it.

Over the video, the keyboard is mpv's: every key goes to mpv and does what mpv's standard [input.conf](https://github.com/mpv-player/mpv/blob/master/etc/input.conf) says, so the app's keys and mpv's never clash. Options › Keyboard shortcuts lists the common ones. These keys differ from mpv:

| Key | Action |
| --- | --- |
| Q, Ctrl+W | Close the video and go back to Home (mpv quits) |
| I | The app's stats: decoder, codec, resolution, FPS, dropped frames |
| Del, ` | Nothing (mpv's on-screen controller and console) |
| Space | A tap pauses; held, the video plays at 2× until you let go |
| A | Original, Crop to screen, Fit to screen in turn; the next video keeps the choice |

The bar under the video is one row of icons, each with a tooltip: play, the time, the seek bar, the speaker (hover or click it for a volume slider up to 130%; its waves show the level, and it turns green above 100%), subtitles and audio tracks (with Load subtitle file), Browse, Options (speed, upscaling, picture, screenshot, playback diagnostics, Settings), full screen and close. On the pages (Home, Discover, Library...), P opens Settings, O opens a file, U a link, / goes to the search box, and B or Esc closes them over a playing video. Esc also closes Settings.

When a video has chapters, the seek bar shows a small break at each chapter start and the chapter's name under the pointer, and the bar adds next chapter and a list of every chapter with its start time; pick one to jump there.

A title's page has a Trailer button when its add-on names one: a direct link plays in the app, a YouTube video opens on YouTube. On Discover, rest the pointer on a poster to see what it is about.

The app speaks English, Hebrew, Spanish, French, German and Russian: Settings > Appearance > Language, or your system's language at first. In Hebrew the pages read from right to left. The words are in [i18n](i18n/README.md), one file per language; corrections are welcome.

Settings > Appearance has three looks: olive dark (the default), OLED black and bright. Each look's accent, background, panel and text colours can be changed, and restored.

## Reading the code for the first time

Start with an action you already know from using the player.

| If you want to understand… | Start here | What to look for |
| --- | --- | --- |
| What happens when you press Play on a search result | [PlayFromCatalog.cpp](src/sources/PlayFromCatalog.cpp) | `CatalogBrowser::play` finds the stream you picked. Once the player accepts it, the browser remembers the episode and asks for subtitles. |
| How the player remembers where you stopped | [PlaybackSession.cpp](src/session/PlaybackSession.cpp) and [Library.cpp](src/storage/Library.cpp) | `emitResumePoint` reports the video and its position. The library saves them and looks them up next time. |
| What the arrow keys do over a video | [PlayerKeyboard.cpp](src/targets/PlayerKeyboard.cpp) | `keyName` turns a keyboard press into the name understood by mpv, the engine that plays the video. |
| Where subtitle settings live | [SubtitleSettings.qml](src/ui/SubtitleSettings.qml) | Each row has a title, the current value and an action when you pick a value. The preview is drawn when you open this group. |
| How a torrent link becomes a video | [ReadTorrentLink.cpp](src/transports/ReadTorrentLink.cpp) | `resolve` reads the link and identifies the file. The torrent engine can then fetch the pieces of that file as the player needs them. |
| What happens when you save a download | [Downloads.cpp](src/app/Downloads.cpp) and [DownloadFiles.cpp](src/app/DownloadFiles.cpp) | `saveTorrentToFolder` gets the stream. `copyTorrentBytes` writes a temporary file. Only a finished download gets its final name. |
| What is inside a library backup | [LibraryBackupFormat.cpp](src/storage/LibraryBackupFormat.cpp) | Each pair of functions writes and reads the same named fields, including the title, episode, and playback position. |

A `.qml` file describes what appears on screen and what happens when you use it. A `.cpp` file supplies the steps the program follows. Its `.h` file lists the actions and information that other parts of the app can use. In these files, `emit` announces that something happened. Search for that announcement's name to find who responds.

## Layout

One folder per layer under `src/`. Each folder's README says what the layer owns and what it must never do.

```
src/app         entry point
src/launcher    Windows launcher at the top of the shipped folder
src/ui          Qt/QML interface
src/session     Playback Session
src/targets     playback targets (mpv)
src/sources     source adapters (Stremio, local files)
src/transports  how readers reach the broker
src/packed      files inside archives, and Usenet posts
src/cast        Chromecast: finding devices, the Cast protocol, the media server
src/broker      torrent stream broker
src/storage     SQLite storage
src/common      logging, crash reports, app folders
i18n/           the app's words in each language
tests/          Qt Test suites, run by ctest
```

## Building

You need CMake 3.21+, Ninja, a C++20 compiler, and Qt 6, libmpv, SQLite, Boost headers and OpenSSL with their development files. libtorrent is built from source with a small patch (see below).

**Windows**: install [MSYS2](https://www.msys2.org), open the *UCRT64* shell, and run:

```sh
pacman -S --needed mingw-w64-ucrt-x86_64-{toolchain,cmake,ninja,pkgconf,qt6-base,qt6-declarative,qt6-tools,mpv,boost,openssl,sqlite3}
```

**macOS**:

```sh
brew install qt mpv boost openssl@3 ninja pkgconf
export CMAKE_PREFIX_PATH="$(brew --prefix qt)"
```

**Linux (Ubuntu 24.04)**:

```sh
sudo apt install ninja-build pkg-config qt6-base-dev qt6-declarative-dev \
  qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtqml-workerscript \
  qml6-module-qtquick-controls qml6-module-qtquick-templates qml6-module-qtquick-dialogs \
  qml6-module-qtquick-layouts qml6-module-qt-labs-folderlistmodel qml6-module-qtquick-shapes \
  libmpv-dev libboost-dev libssl-dev libsqlite3-dev
```

Then, on any platform, build libtorrent once (about four minutes), and the app against it:

```sh
third_party/libtorrent/build.sh "$HOME/cj-libtorrent"
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$HOME/cj-libtorrent"
cmake --build build
ctest --test-dir build -LE bench --output-on-failure
ctest --test-dir build -L bench -V    # the torrent benchmark (docs/BROKER_CONTRACT.md)
```

On macOS add the Qt prefix: `-DCMAKE_PREFIX_PATH="$(brew --prefix qt);$HOME/cj-libtorrent"`. The patch keeps playback from stalling when a seeder leaves ([docs/ENGINE.md](docs/ENGINE.md)). Any other libtorrent 2.x still builds and works, with a configure warning, and CI passes `-DCJ_REQUIRE_PATCHED_LIBTORRENT=ON` to make that an error.

CI builds with `-DCJ_WARNINGS_AS_ERRORS=ON`, so any compiler warning fails the build, and runs the tests a second time on Linux built with `-DCJ_SANITIZE=ON` (AddressSanitizer and UndefinedBehaviorSanitizer). `tst_ui` loads the real window against a fake player and fails on any QML warning; set `CJ_UI_SHOTS` to a folder to get a picture of each page.

## Downloading a CI build

Every push builds Windows and macOS packages. Open the latest run under **Actions**, and download `CorporalJackie-windows-x64` or `CorporalJackie-macos-arm64` from its Artifacts section.

The Windows folder holds `CorporalJackie.exe` (start this one), the license files and an `app` folder with the real program and everything it needs. Keep `app` next to the exe. The top `CorporalJackie.exe` is a small launcher, because Windows only finds a program's DLLs when they sit next to it.

The builds are not signed yet. On macOS, right-click the app and choose **Open** the first time. On Windows, choose **More info → Run anyway** if SmartScreen asks.

## Logs

Set `CJ_MPV_LOG=v` to include mpv's detailed log, and `CJ_MPV_OPTS="name=value,..."` to pass extra mpv options.

Logs are written to the `logs` folder inside the app's data folder (for example `%APPDATA%\Corporal Jackie\logs` or `~/Library/Application Support/Corporal Jackie/logs`). Turn on detailed logs for a layer with `QT_LOGGING_RULES="cj.broker.debug=true"`.

## License

GPL-3.0-or-later. See [LICENSE](LICENSE) and [docs/DEPENDENCIES.md](docs/DEPENDENCIES.md).

Where borrowed code and assets come from: [docs/PROVENANCE.md](docs/PROVENANCE.md). Each package also holds a `Legal & Privacy` folder with the app's `LICENSE.txt`, `THIRD_PARTY_NOTICES.txt`, a `licenses` folder with the license files of every library it ships, and `SOURCE.txt`, which links the exact source of the build and of each library.
