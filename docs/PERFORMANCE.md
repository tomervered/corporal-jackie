# Performance

Step 8 of the build plan: measure every scenario first, set a budget for each number from that first run, compare with Stremio and VLC on the same machine, then fix the three worst results and measure again.

Use the same computer, the same test files and the same torrents on every run. Close other heavy programs. Plug a laptop in.

## Tools

**Timing lines in the app's log.** The log is `logs/corporal-jackie.log` in the data folder (on Windows, `%APPDATA%\Corporal Jackie\logs`). The lines are tagged `[cj.timing]`:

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
Windows: Jackie has two columns of numbers where the graphics chip matters: **Intel** is build 389, which drew on the built-in Intel UHD Graphics; **NVIDIA** is build 394 (10a7d83), which asks the drivers for the RTX 4060 (d98ca29).

| # | Number | Linux | Windows: Jackie | Windows: Stremio | Windows: VLC | Budget |
| --- | --- | --- | --- | --- | --- | --- |
| 1 | Window shown | 340 ms (no add-ons) | Intel 797 to 978 ms (4,721 ms on the first start of a new build); NVIDIA 2,088 to 2,764 ms | not logged | | 1,000 ms |
| 1 | Home all rows | | 151 to 415 ms (12 rows, 0 failed) | not logged | | 500 ms |
| 1 | Idle CPU | | 0.0 % (peak 0.4 %); no frames drawn after the first 5 s | 0.1 % (peak 1.3 %) | | 0.5 % |
| 1 | Idle RAM | about 110 MB | 237 MB (Intel) | 508 MB (10 processes, web view included) | | 200 MB |
| 2 | First frame (1080p) | 150 ms (small test file) | Intel 130 ms (10 s clip); NVIDIA 368 ms (Big Buck Bunny) | not measured | not logged | 250 ms |
| 2 | CPU / RAM (1080p, full screen) | | NVIDIA 3.3 % / 829 MB (d3d11va-copy, FSR to 1440p); Intel 1.6 % / 399 MB (10 s clip, in a window) | not measured | 1.1 % / 340 MB | 2 % / 450 MB |
| 3 | CPU / RAM / dropped (4K HDR) | | NVIDIA 3.4 % / 1,429 MB (full screen); Intel 2.2 % / 1,165 MB (window) / not logged | not measured | 1.2 % / 1,262 MB | 3 % / 1,200 MB / 0 |
| 4 | First frame (torrent) | about 1.1 s to first byte | 2,826 ms (Sintel, nothing cached, 4 peers at the start, 27 after 7 s) | | | 3,000 ms |
| 4 | Seek recovery | 98 to 365 ms (median) | 157 ms and 135 ms (+5 min twice, but the whole 129 MB film was on disk by then) | | | 2,000 ms |
| 4 | Buffering pauses | 0 with a seeder leaving | 0 in 120 s | | | 0 |
| 4 | Peak RAM | 78 to 97 MB | Intel 421 MB; NVIDIA 756 MB (whole app) | | | 450 MB |
| 5 | First frame, pauses (weak swarm) | Bench, disk mode: first byte 1.3 s; two seeders at 2 MB/s against 8 MB/s of playback: 47 stalls, 20.4 s stalled in all, longest 0.6 s; kept playing to the end | not run: no legal weak-swarm torrent at hand | | | no stall over 1 s |
| 6 | Frame gaps while scrolling | | not measured (see below) | | | 95 % under 20 ms |

### First Windows run, 7 December 2026

Tomer's laptop: Intel Core i5-13450HX (10 cores, 16 threads), 31.7 GB RAM, Intel UHD Graphics and an NVIDIA GeForce RTX 4060 Laptop GPU, Windows 11 Pro build 26300, a 2560×1440 screen at 175 %, the upscaler set to AMD FSR 1. Started with `CJ_FRAME_TIMES=1`. The raw CSVs, logs and screenshots are in `D:\CorporalJackie\perf` on that computer.

- Test files: Big Buck Bunny 1080p 30 fps (blender.org, H.264); *The Hunger Games: The Ballad of Songbirds and Snakes* (HEVC Main 10, 3832×1600, HDR10 and Dolby Vision); the Sintel magnet from webtorrent.io. The Intel 1080p numbers come from a 10 s game capture, played on a loop for 30 s in a window.
- Full screen and the seeks went through mpv, not keys: `CJ_MPV_OPTS=fullscreen=yes,input-ipc-server=\\.\pipe\cjperf`, then `seek 300 relative` through the pipe, timed until the position moved again. Sintel is 14.8 minutes, so the seeks were 5 minutes, not 20. Seeks sent through mpv do not set the app's own `Seek arrived` timer.
- Frames: the window draws more often than the video changes. 1080p at 30 fps: about 50 frames a second on NVIDIA (gaps median 30.7 ms, so some frames come in pairs), about 45 on Intel. 4K at 23.976 fps: 29 to 32 frames a second on either chip, gaps median 35 to 41 ms, slowest 56 ms.
- NVIDIA compared with Intel: the window shows about 1.3 s later (2.1 to 2.8 s), and the app holds 260 to 430 MB more while playing. The frame gaps did not get better.
- `hwdec=nvdec` (zero-copy on NVIDIA) is not in our Windows mpv (`Unsupported hwdec: nvdec`); with it requested mpv decoded in software at the same CPU and RAM, so the copy back from the graphics card is not where the 1080p RAM goes.
- Stremio: measured with every process it starts (`stremio-shell-ng`, `stremio-runtime` and their `msedgewebview2` children; `D:\CorporalJackie\perf\measure-tree.ps1`), since this Stremio (shell-ng 5) has no `stremio` or `QtWebEngineProcess` processes. It does not open a file given on its command line, and playing a local file needs dragging it into the window, so its scenarios 2 and 3 are missing.
- Scrolling Discover was not measured: Windows Firewall's "allow this app on networks?" box for the new build covered the window and takes the input, and that choice is Tomer's.
- CPU is a share of all 16 threads, so 1 % is about one sixth of one core.

### GPU use as the stand-in for power draw, 7 December 2026

`measure.ps1` records the GPU share Windows reports (the busiest engine of one card, per second). Build 399, full screen, 60 s each, the upscaler on AMD FSR 1 to the 2560×1440 screen:

| Run | Card | CPU avg / peak | GPU avg / peak | RAM avg |
| --- | --- | --- | --- | --- |
| Jackie 1080p | Intel UHD | 1.4 / 2.4 % | 68.0 / 69.3 % | 458 MB |
| Jackie 4K HDR | Intel UHD | 2.2 / 5.1 % | 73.2 / 74.8 % | 1,169 MB |
| Jackie 1080p | RTX 4060 | 2.8 / 4.8 % | 17.2 / 21.8 % | 834 MB |
| Jackie 4K HDR | RTX 4060 | 3.4 / 6.0 % | 15.4 / 25.9 % | 1,452 MB |
| VLC 1080p (chose Intel itself) | Intel UHD | 1.2 / 1.9 % | 11.7 / 15.4 % | 369 MB |
| VLC 4K HDR (chose Intel itself) | Intel UHD | 1.1 / 2.5 % | 8.7 / 11.7 % | 1,260 MB |

On the same Intel card Jackie keeps the GPU about 6 times busier than VLC. The percentages across cards cannot be compared 1:1 (a share of a bigger card), and a laptop's RTX draws power just by being on. With the upscaler off (same files, 60 s, full screen) the Intel card saves only a little, so the upscaler is not the cause:

| Run | Card | Upscaler | CPU avg / peak | GPU avg / peak | RAM avg |
| --- | --- | --- | --- | --- | --- |
| 1080p | Intel UHD | FSR 1 | 1.4 / 2.4 % | 68.0 / 69.3 % | 458 MB |
| 1080p | Intel UHD | Off | 0.7 / 1.8 % | 59.2 / 74.2 % | 456 MB |
| 4K HDR | Intel UHD | FSR 1 | 2.2 / 5.1 % | 73.2 / 74.8 % | 1,169 MB |
| 4K HDR | Intel UHD | Off | 1.6 / 2.6 % | 69.1 / 73.5 % | 1,136 MB |
| 1080p | RTX 4060 | FSR 1 | 2.8 / 4.8 % | 17.2 / 21.8 % | 834 MB |
| 1080p | RTX 4060 | Off | 3.4 / 8.5 % | 17.7 / 27.6 % | 771 MB |
| 4K HDR | RTX 4060 | FSR 1 | 3.4 / 6.0 % | 15.4 / 25.9 % | 1,452 MB |
| 4K HDR | RTX 4060 | Off | 3.5 / 9.2 % | 17.3 / 100 % (one 1 s spike) | 1,465 MB |

The window draws 30 frames a second for a 30 fps video and 24 for a 24 fps one, so redraw count is not the cause either. Jackie keeps the Intel card 5 to 8 times busier than VLC.

#### Where the Intel 3D load comes from (7 December 2026)

Intel UHD, 1080p, full screen, upscaler off, 30 s each (a repeated run moves by up to about 10 points). Video decode is only 4 to 6 %, copy 0 %: nearly all of it is the 3D engine.

| Setup | Intel 3D | RAM |
| --- | --- | --- |
| Jackie as built (build 399) | 52 to 53 % | 387 MB |
| Dithering off, 8-bit frame buffer, swap interval 0, sigmoid scaling off | no change | |
| Zero-copy `d3d11va` through the OpenGL bridge | 53 % and a visible staircase glitch | |
| Simple scaler (`scale=bilinear`) alone | 36 to 44 % | 337 MB |
| mpv's `fast` profile | 25.5 % (twice) | 288 MB |
| The same mpv library drawing straight through Direct3D 11 in its own window, default quality | 14.8 % | 281 MB |
| The same, with the `fast` profile | 6.3 % | 222 MB |
| VLC | 6.1 % | 369 MB |

**Correction (same day, later):** the two "own window" rows above came from a test host that was not DPI-aware, so at 175 % scaling mpv drew only 1463 x 823 and Windows stretched it to 2560 x 1440. Drawn at full size, mpv alone with `fast` costs 10.7 % (6.0 % in the same run when not DPI-aware). VLC measured 9.5 % in that later session (6.1 % earlier; runs move by a few points). The native video spike (PR #43, `docs/NATIVE_VIDEO.md`) measured:

| Setup (Intel UHD, 1080p file, 2560 x 1440 full screen, 30 s) | Intel 3D | Video processing | RAM |
| --- | --- | --- | --- |
| As built with `fast` | 28 to 31 % | 0 % | 290 MB |
| Native window under a see-through app window, zero-copy `d3d11va` | 12 to 14.7 % | 4 to 4.6 % | 330 to 456 MB |
| The same with copy-back decoding | 20 to 21 % | 0 % | 296 MB |
| The same, app window cut to an empty region while the bar is hidden | 14.0 % | 4.4 % | 313 MB |
| mpv alone in its own window, full size | 10.7 % | 3.5 % | 305 MB |
| VLC, same session | 9.5 % | 0 % | 353 MB |

The see-through window on top costs little (cutting it away saved nothing); zero-copy decoding is worth about 6 points.

4K HDR: 74 % as built, 46 % with `fast`. Decode is not the cause. The `fast` profile (simple scaler, no dithering, no peak detection) is now the Windows default. The rest of the gap is the drawing path: mpv's OpenGL render API, converted to Direct3D and composited by Qt, costs about 3.5 times as much as mpv drawing with Direct3D itself.

### The three worst results

1. **RAM while playing on the NVIDIA card**: 829 MB at 1080p against VLC's 340 MB, and 756 MB on a torrent (budget 450). Only 260 to 430 MB of it appeared with the switch to NVIDIA.
2. **Window shown on the NVIDIA card**: 2.1 to 2.8 s (budget 1 s; 0.8 to 1.0 s on Intel). Loading NVIDIA's OpenGL driver happens before the first frame.
3. **CPU while playing**: 3.3 % at 1080p against VLC's 1.1 %, with the window drawing about 50 frames a second for a 30 fps video.

Idle RAM (237 MB against 200) is next.

### After the fixes, 7 December 2026

The fixes: eeedcc8 stops asking the drivers for the NVIDIA card (1 and 2; Windows' own per-app graphics setting still picks it), and c278b71 passes the position to the window at most about four times a second and takes the faded control bar out of the scene (3). Build 399 (the pull request at 3965e8b), same laptop, files and settings, full screen, 120 s each; the app ran on the Intel graphics.

| Number | Before (NVIDIA, build 394) | After (build 399) | VLC | Budget |
| --- | --- | --- | --- | --- |
| Window shown | 2,088 to 2,764 ms | 890 to 943 ms (1,149 ms on the first start of the new build) | | 1,000 ms |
| 1080p CPU / RAM | 3.3 % / 829 MB | 1.2 % / 418 MB | 1.1 % / 340 MB | 2 % / 450 MB |
| 1080p frames drawn | about 50 a second for 30 fps | 31 a second (gaps median 33.2 ms, 95 % 35.5 ms, slowest 42 ms after the start) | | |
| 1080p first frame | 368 ms | 229 ms | | 250 ms |
| 4K HDR CPU / RAM | 3.4 % / 1,429 MB | 2.1 % / 1,157 MB | 1.2 % / 1,262 MB | 3 % / 1,200 MB |
| 4K HDR frames drawn | 29 to 30 a second for 23.976 fps | 24.4 a second (gaps median 41.7 ms, slowest 49.6 ms) | | |
| 4K HDR first frame | 315 ms | 180 ms | | 250 ms |
| Idle CPU / RAM | | 0.0 % / 253 MB (216 MB at the end) | | 0.5 % / 200 MB |

All three are within budget now. Still over: idle RAM (253 MB on average against 200 MB). Not measured again: the torrent and scrolling Discover.

## Known costs, before measuring

- The disk cache's size is found by walking every file in it on every open, close and once a minute: 19 ms at 10,000 files, 184 ms at 100,000 (`diskUsage`, complexity review of 26 November).
- Idle RAM on Windows was about 250 MB in November; the target is under 200 MB.
