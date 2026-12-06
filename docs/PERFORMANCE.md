# Performance

Step 8 of the build plan: measure every scenario first, set a budget for each number from that first run, compare with Stremio and VLC on the same machine, then fix the three worst results and measure again.

Use the same computer, the same test files and the same torrents on every run. Close other heavy programs. Plug a laptop in.

## Tools

**Timing lines in the app's log.** The log is `logs/corporal-jackie.log` in the data folder (on Windows, `%LOCALAPPDATA%\Corporal Jackie\logs`). The lines are tagged `[cj.timing]`:

| Line | What it measures |
| --- | --- |
| `Window shown after N ms` | From the start of the program until the window's first frame was on screen |
| `Home first row after N ms` / `Home all N rows after N ms (N failed)` | From asking every add-on for its Home row until the first and the last one answered |
| `First frame after N ms` | From pressing play until the video is playing |
| `Buffering pause lasted N ms` | Each time playback stopped to wait for data |
| `Seek arrived after N ms` | From a seek until playback reached the new place |
| `Playback ended: decoder X \| dropped N drawing, N decoding` | The decoder used (`software` or the hardware one) and the frames dropped in that video |
| `Frames in 5 s: N \| gap median, 95%, slowest` | Only when the app was started with `CJ_FRAME_TIMES=1`. Frames the window drew in 5 s and the gaps between them. An idle window should draw none. A smooth scroll on a 60 Hz screen keeps the gaps near 16.7 ms |

**`tools/perf/measure.ps1`** records CPU and RAM once a second for a named app, writes a CSV and prints the average and peak. It adds up every process of that name, so Stremio's several processes count as one app.

```powershell
cd <repository>\tools\perf
powershell -ExecutionPolicy Bypass -File .\measure.ps1 -Name CorporalJackie -Seconds 120 -Label jackie-idle
```

For Stremio use `-Name stremio,stremio-runtime,QtWebEngineProcess`; for VLC, `-Name vlc`. CPU is a share of the whole machine (100% is every core busy). RAM is private memory, what the app itself holds.

## Scenarios

| # | Scenario | Steps | Record |
| --- | --- | --- | --- |
| 1 | Idle on Home | Start the app, wait until Home has loaded, leave it alone for 2 minutes while `measure.ps1` runs | CPU %, RAM, `Window shown`, `Home all rows`, frames drawn while idle |
| 2 | Local 1080p file | Play the same 1080p file for 2 minutes in full screen | CPU %, RAM, `First frame`, decoder, dropped frames |
| 3 | Local 4K HDR file | The same with a 4K HDR file | As 2 |
| 4 | Torrent, healthy swarm | A popular film's torrent with many seeders. Play 2 minutes, then seek forward 20 minutes twice | `First frame`, buffering pauses, `Seek arrived`, RAM, disk used |
| 5 | Torrent, weak swarm | A torrent with 1 to 3 seeders. Play 3 minutes | As 4, and whether the pauses were shown clearly and recovered |
| 6 | Scrolling Discover | Start with `CJ_FRAME_TIMES=1`, open Discover, scroll down a long catalog for 30 seconds | Frame gaps while scrolling, RAM before and after |

Stremio and VLC run scenarios 1 to 3 (VLC only 2 and 3), with the same files.

## Results

Linux numbers come from `tst_bench` in CI-like conditions (a local seeder, no real swarm). Windows numbers come from Tomer's computer.

| # | Number | Linux | Windows: Jackie | Windows: Stremio | Windows: VLC | Budget |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Window shown | 340 ms (no add-ons) | | | | |
| 1 | Home all rows | | | | | |
| 1 | Idle CPU | | | | | |
| 1 | Idle RAM | about 110 MB | about 250 MB | | | |
| 2 | First frame (1080p) | 150 ms (small test file) | | | | |
| 2 | CPU / RAM (1080p) | | | | | |
| 3 | CPU / RAM / dropped (4K HDR) | | | | | |
| 4 | First frame (torrent) | about 1.1 s to first byte | | | | |
| 4 | Seek recovery | 98 to 365 ms (median) | | | | |
| 4 | Buffering pauses | 0 with a seeder leaving | | | | |
| 4 | Peak RAM | 78 to 97 MB | | | | |
| 5 | First frame, pauses (weak swarm) | | | | | |
| 6 | Frame gaps while scrolling | | | | | |

## Known costs, before measuring

- The disk cache's size is found by walking every file in it on every open, close and once a minute: 19 ms at 10,000 files, 184 ms at 100,000 (`diskUsage`, complexity review of 26 November).
- Idle RAM on Windows was about 250 MB in November; the target is under 200 MB.
