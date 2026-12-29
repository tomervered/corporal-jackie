# What Corporal Jackie sends and keeps

Corporal Jackie has no account. There is no telemetry, update check or crash upload (a crash leaves a note in the local log, nothing more). Everything below is traffic to services the user chose (add-ons, links, torrents) and files on the user's own disk. The app comes with two add-ons: WikiMaze, run by the app's author, and Public Domain Movies, run on Stremio's server. Neither is contacted before the user answers the first-run screen, and its switch removes both.

## Who is responsible, and where the data goes

The author of Corporal Jackie runs one server, the WikiMaze add-on (on Vercel), and receives only the WikiMaze requests listed below, and only while WikiMaze is installed. The app's defaults and code decide which third parties are contacted, which is why the first-run screen exists: nothing optional is contacted before the person answers. Questions and requests: open an issue at https://github.com/tomervered/corporal-jackie/issues. WikiMaze's hosting (Vercel) and data sources (Wikidata, TVmaze), Stremio's server that runs Public Domain Movies, the trackers and the DHT nodes are run by others, under their own policies and in places this project has not checked, so the data may leave the user's country, and the European Economic Area, when the user allows these connections. Torrent peers are ordinary computers anywhere in the world.

## The first-run choices

On first start, and once more on an install that answered an earlier version of the screen, a window asks about six choices before the app makes any optional connection. The built-in add-ons' switch starts on, because those add-ons come installed; the other five start off. Each is a switch of its own; there is no "allow all". An install that answered before starts from its earlier answers for the first four, with torrents and uploads off. "Continue with these choices" saves the switches as set. Settings (key P) has the same six switches, and each applies at once, with no restart:

1. **Play torrents.** Off: a torrent is refused before it reaches the player, and the torrent engine never starts, so no port is opened and no peer, tracker or DHT node is contacted.
2. **Upload to other peers** (only with torrents on). Off: no piece data is sent to anyone (see below).
3. **The built-in add-ons**, WikiMaze (a catalog add-on with data from Wikidata and TVmaze) and Public Domain Movies (films and their torrents, on Stremio's server). They are installed from the start and are not contacted before the answer. Off: both are removed from Add-ons; on again: both come back. An install that said no to WikiMaze before keeps that answer. An install that said yes gets Public Domain Movies once, when it first starts version 0.3.1. Cinemeta, Stremio's catalog server and the default before 2026-11-17, is removed once from installs that had it; pasting its link adds it again.
4. **DHT and local-network discovery**, one switch.
5. **The app's eight public trackers.** Off: they are not added to any torrent, and they are taken off torrents already open.
6. **Router port mapping** (UPnP and NAT-PMP).

While a torrent engine is running, the app listens for incoming peer connections on a random port on every network interface. This happens whatever switches 4 to 6 say (with port mapping off, only peers that can already reach the computer can connect). The engine starts the first time a torrent plays, and only with torrents on. What the screen does not offer: whether a torrent's own trackers and peers are used, which is part of playing a torrent. A link or file named on the command line, and anything dropped on the window, waits for the answer. With switches 4 to 6 off, only the peers and trackers in a magnet link are used, so some torrents will not start.

The answers are stored in the local database (`privacy/*`). A missing answer counts as no, except for the built-in add-ons, whose switch starts on.

## Who receives what

| Recipient | What it receives | When |
|---|---|---|
| WikiMaze (`wikimaze-seven.vercel.app`, run by the app's author on Vercel), installed by default. It asks Wikidata and TVmaze for the data, from its own server | The IMDb-style id of each title opened, catalog and search requests (search words included), the user's IP address | Browsing Home and Search, opening a title |
| Public Domain Movies (`caching.stremio.net`, Stremio's server), installed by default | Its catalog and search requests (search words included), the IMDb-style id of a movie whose streams are asked for, the user's IP address | Browsing Home and Search, pressing Find streams on a movie (or opening it, with "Automatically search for streams" on) |
| Each installed add-on | The same requests, for the types and id prefixes its manifest claims; the add-on's own install link, which may hold settings or a key the user pasted | Browsing, opening a title, asking for streams or subtitles. Near the end of an episode the next-episode card asks nothing by itself: the next episode's streams are asked for on Watch now, or when its countdown ends with "Play next episode by itself" on (off by default) |
| The add-on store's directory (`v3-cinemeta.strem.io`, Stremio's server) | One request for its list of community add-ons, the user's IP address. Not what is typed in the store's search or which add-ons are looked at: that happens on this computer | Opening the add-on store, at most once an hour while the app runs, or pressing Try again. Never before that |
| The add-ons in that list | The user's IP address, for an add-on's logo when it names one; then, once installed, as each installed add-on below | Looking at the store; installing one, after the same question as for a pasted link |
| The add-on of each series in the library | The series' id, the user's IP address | Opening the calendar: a series that still airs at most every 12 hours and one that does not at most weekly. Nothing is asked in the background |
| The add-on of a title in Discover | The title's id, the user's IP address (what opening the title sends) | Resting the pointer on a poster for about two thirds of a second, with "Previews on Discover" on (Settings, Posters; on by default). Touch screens and TVs have no previews |
| YouTube | What a visit to that video's page sends, from the user's own browser or YouTube app, not from Corporal Jackie | Pressing Trailer when the add-on names a YouTube video. A trailer with a direct link plays in the app instead, as a web stream |
| An add-on's setup page | Opened in the user's own browser by the add-on's Configure button, with the add-on's install link (and the settings in it) in the address | Pressing Configure, or installing an add-on that must be set up first |
| VLC, or on Android the app picked under "Open with…" | The video's link (web address or file path), its title and the current time; for a web stream, the User-Agent or Referer the add-on attached to it | Pressing Open in VLC or Open with… in the player's settings. Not offered for torrents, or for a stream that needs other headers |
| A Live TV add-on's guide | The guide's catalog requests: the UTC dates shown (yesterday to tomorrow at most) and the page of channels, the user's IP address | Only while the Live TV page is open, and again every 15 minutes while it stays open |
| Usenet servers an add-on names | The login the add-on put in the stream (user name and password), the message ids of the post being played, the IP address. The login stays on this computer as part of the stream, in watch history like a web stream's headers (only while "Save watch history" is on); it never goes in a log or a shareable export (`LibraryDatabase::shareable` drops such entries) | Playing a Usenet stream |
| The web servers of a RAR, ZIP or TAR stream | Range requests for the archive's volumes, the IP address, and any headers the add-on attached (same origin rule as web streams) | Playing a file inside an archive |
| Cast devices on the local network | mDNS questions for `_googlecast._tcp.local` (multicast to 224.0.0.251, and only from this computer's network); nothing else is sent until a device is picked | Only while the Cast card in the player is open, for at most 30 seconds |
| The Cast device picked | The video's title and where to read it: a plain web link as it is, or an address on this computer's media server for torrents, local files, archives, Usenet posts and links with a login or headers. Subtitles go to it as WebVTT text. The login and headers of a web link stay on this computer | While casting. The media server listens only while casting, only on the local address that reaches that device, answers only that device's address, and every path holds a random 128-bit token that changes with every video |
| Image hosts named by add-ons | Requests for poster and background images, the IP address | Showing lists and details |
| The server of a web stream or subtitle | The request, the IP address, and the headers or login the add-on attached to that stream. Those go only to the stream's own origin (scheme, host and port), at every redirect; a hop to another server gets none of them | Playing |
| Torrent peers | The IP address, the torrent's info hash, which pieces are wanted and held, and, only with uploads on, pieces of the video | While a torrent is open. With uploads off, for 2 minutes after; with uploads on, until about a second after |
| The DHT and LAN discovery | The info hash and the IP address and port | While a torrent is open, only if the user allows it |
| Trackers | The info hash, IP, port and amounts transferred, with user agent `CorporalJackie/0.1 libtorrent/<version>` | A torrent's own trackers always. Eight public trackers (`kPublicTrackers` in `BrokerEngine.h`) are added only if the user allows it, and only to torrents whose file list shows they are not private (or a .torrent file that already says so); never to a magnet link before its file list is here |
| The router | UPnP and NAT-PMP port mapping requests | While the torrent engine runs, only if the user allows it |

Add-ons never receive local file paths: a local video's id stays with the local folder adapter (`tst_sources localPathsStayOnThisComputer`).

### Peer IP visibility and uploading

Torrenting is public. Every peer in a swarm sees the user's IP address and which torrent it is in, and anyone can join a swarm to collect those addresses. Corporal Jackie does not hide the IP address; a VPN does that.

Uploading is off unless the user turns it on. While it is off, the app chokes every peer, offers no "allowed fast" pieces, and drops any request a peer sends anyway, so no piece data leaves the computer (`UploadGuard.h`; `tst_broker uploadsOffSendsNothing`). Pieces still come from seeders, but peers that trade only with those who share send less, so some torrents start slower. A torrent nobody is watching keeps its peers for 2 minutes, so the next episode starts quickly, and is then paused.

With uploading on, the app shares pieces with other peers while a video plays, with no upload limit (`uploadLimit = 0`). About a second after the last reader of a torrent closes, the torrent is paused: it stops uploading and drops its peers. The app does not seed after that.

### Downloads

A download shares pieces with other peers only if its "Share with peers" switch is on. The switch starts as the upload choice above says, so with uploading off nothing is sent unless the user turns sharing on for that one download (`UploadGuard::setSharing`; `tst_downloads normalTorrentIsSavedAndCanShare`). A streamable download shares only while it runs. A download made the normal way (Settings > Downloads > Advanced) keeps sharing after it finishes while its switch is on, until the switch goes off or the app closes; it uses a second torrent session with the same network choices.

A web download sends the stream's headers only to the server its link names: a redirect to another server is refused (`tst_downloads headersNeverFollowARedirectElsewhere`).

The app stores the download folder and the normal-torrent choice, and the list of downloads (each one's name, size, state, where the file is, the link it came from and which film or episode it was) in the local database, so the list is there after a restart and a paused download can be resumed; one still running when the app closes comes back as paused, with its half-written file kept, and nothing resumes by itself. A web link with a password or headers of its own is never stored: after a restart that download can't be resumed and its half-written file is deleted (`tst_downloads aLinkWithHeadersIsNotKept`). The list is kept only while "Save watch history" is on (with it off, closing the app cancels running downloads and deletes what they wrote), and "Clear finished" removes the finished, failed and cancelled entries (`tst_downloads theListSurvivesARestart`, `aWebDownloadPausesAndResumesAfterARestart`). Delete on a finished download moves its file to the Recycle Bin (Trash on a Mac). The log says that download number N started or ended, without its name or link; a streamable torrent download goes through the stream broker, which logs the torrent's info hash as it does for playback.

## What stays on this computer

The data folder is `QStandardPaths::AppDataLocation` and the cache folder `QStandardPaths::CacheLocation` (on Windows, both under `%LOCALAPPDATA%`). Settings can move the torrent cache.

| Data | Where | Kept until |
|---|---|---|
| Watch history: titles, add-on item ids, episode, position, the stream link and any headers the add-on gave it | `corporal-jackie.sqlite` in the data folder (plus `-wal` and `-shm` while running) | The newest 2000 entries are kept. Forget (Continue Watching) or Clear (Settings) removes them |
| Series records (0.4.3): for each series with watch history, its episode list as the add-on behind its details page sent it (episode ids, numbers, titles, air dates), that add-on, when the list was taken, and which episodes are watched. Kept so Continue Watching can show the next episode without asking the add-on again; nothing is fetched for it in the background. Opening a series that has no history stores nothing | `series` table, same database | Clear history and Forget remove them; with history off none are made; unmarking every episode of a series with no other history removes its record; at most 500, the least recently changed go first |
| Library, add-on list with install links, local folders, settings | Same database | Removed by the user |
| The calendar's dates: for each series in the library, its episodes from 3 months back to about a year ahead (ids, numbers, titles, days) and when its add-on was asked, so the calendar shows at once the next time | `calendar/shows` in the settings table, same database. Not in exports | Taking the series out of the library removes them |
| The app's language | `ui/language` in the settings table, same database. It is sent to nobody | Changed in Settings; at first the system's language, read on this computer |
| Track picks (the audio and subtitle track picked in a series: language, track name, or subtitles off), so the next episode starts with the same ones | `player/showTracks` in the settings table, same database | Clear history removes them; with history off they are kept only until the app closes; at most 200 shows, the oldest pick goes first |
| Logs: what played (file names, the info hash of each torrent opened, and servers as `https://host/…`, never paths, queries or logins), errors | `logs/corporal-jackie.log` in the data folder, and the previous run's `corporal-jackie.1.log` | Two runs; Clear history empties both |
| Poster images | `images/` in the cache folder | The size cap in Settings (100 MB to 1 GB); Clear in Settings |
| Torrent pieces (disk mode, default) | `torrents/` in the cache folder, or the folder chosen in Settings | The cache cap (10 GB default), oldest torrent first; Clear in Settings |
| Torrent pieces (RAM mode) | Memory only; each torrent's file list is written to the torrent cache | Closing the torrent |
| Exports | A file the user picks | The user deletes it |
| Windows only: the Start menu shortcut, and with "Open magnet and Stremio links from the browser" on, the link handler entries (`magnet`, `stremio`, `CorporalJackie.Link` under `HKEY_CURRENT_USER\Software\Classes`, plus `Software\CorporalJackie` and `RegisteredApplications`). They hold the program's path, nothing about what was watched | `%APPDATA%\Microsoft\Windows\Start Menu\Programs\Corporal Jackie.lnk` and the current user's registry | Turning the switch off in Settings removes them (another program's earlier link handler is put back) |
| Downloaded videos | The download folder (default: "Corporal Jackie" in the user's Downloads), chosen in Settings | The user deletes them (Delete on the Downloads page moves one to the Recycle Bin). An unfinished download's file is deleted when it is cancelled or restarted; a paused one's stays until it is resumed, cancelled or restarted |

On an Android TV the app can list files on the device and on USB drives, to load a subtitle or a video. Android asks you first, and only when you pick "Allow access to files" in that list. The list stays on the device; nothing in it is kept or sent.

### Turning history off

"Save watch history" in Settings stops new history entries. Nothing that plays is recorded (a trailer never is, with history on or off), Continue Watching does not change, and resume positions are not saved. Entries already saved stay until the user forgets or clears them. Logs are still written; Clear history empties them.

### Deleting

Forget and Clear delete the rows, overwrite them on disk (`PRAGMA secure_delete`), and truncate the write-ahead log, so the titles are not left readable in the database files (`tst_storage clearedHistoryLeavesNoTrace`). Clear history also empties the logs.

Copies the app does not manage are out of its reach: export files, the operating system's backups (Time Machine, File History, cloud-synced folders), and the poster images in the image cache, which show what was browsed until that cache is cleared.

### Exports

The default export is meant to be shareable. It leaves out request headers, add-on stream links, signed links (any link with a query or a login), magnet trackers, and the install links of add-ons that hold settings, which it lists by name instead. History entries keep their item ids, so Continue Watching still resumes after an import: the add-on is asked for a stream again. Export in Settings always writes this shareable form. The storage code also has a full mode that keeps all of it (`ExportMode::Full`), but the app does not offer it. `src/storage/README.md` has the details.

## What is not covered

- Add-ons are third-party services with their own logging; what they keep is up to them.
- The credentials an add-on attaches to a stream are stored in the history so that the stream can resume. They are kept in the database, not in the operating system's credential store.
