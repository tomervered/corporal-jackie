# Native video window on Windows

Status: step 1 spike measured (PR #43): Intel 3D 28 % -> 12-14.7 %, VLC 9.5 %, mpv alone 10.7 % (table in `docs/PERFORMANCE.md`). The route holds; step 2 is built (below), waiting for a hand test.

Our Windows libmpv is built with `-Dd3d11=disabled`: `gpu-api=d3d11` is rejected and mpv draws with OpenGL (`win` context) in its window. The saving comes from leaving Qt's composition out, not from Direct3D. The `d3d11` mode for Qt Quick's own window showed a white block over the video and is dropped.

## Why

On Tomer's laptop (Intel UHD, 1080p, full screen) the Intel 3D engine is busy
about 53 % while Jackie plays, 25 % with mpv's `fast` profile (shipped in
0.4.3), and 6 % in VLC. The same libmpv drawing through Direct3D 11 in its own
window, outside Qt, uses 14.8 % with default quality and 6.3 % with `fast`
(table in `docs/PERFORMANCE.md`). The difference is the path: mpv's OpenGL
render API, the dxinterop bridge to Direct3D, then Qt's own OpenGL
composition. Zero-copy decoding cannot be used on that path (visible
glitch), so the frames are also copied back to RAM.

## What changes

Today `MpvVideoItem` (QQuickFramebufferObject) asks libmpv to render into a Qt
framebuffer. The native route lets mpv own a window and draw there:

- `vo=gpu-next`, `gpu-api=d3d11`, `hwdec=d3d11va` (zero-copy), `wid=<HWND>`.
- Windows. Android has its own layer since 0.4.6 (below); Linux and macOS keep
  the render API path, drawn straight into the window since 0.4.6.

## The hard part: controls on top of the video

A native child window always paints over Qt's own surface, so the QML control
bar, subtitles, toasts and dialogs cannot simply be drawn above it. Two ways:

1. **Overlay window.** The mpv window sits behind, the Qt Quick window above it
   is frameless, translucent (alpha buffer, transparent clear colour) and
   follows the main window's position and size. Everything stays QML. Risks:
   focus and keyboard routing between two windows, resize and move jitter,
   full screen on several monitors, DWM composition cost of a translucent Qt
   window (must be measured: it may eat part of the saving).
2. **Qt window behind, mpv child on top, overlay as a separate top-level.** Same
   cost, more window juggling. Not preferred.

Subtitles stay drawn by the app (they are scaled to the video, see
`docs/GUI_SCALING.md`), not by mpv, so they live in the overlay.

## Step 1: measure before building

A throwaway spike that answers the one question that decides the route: with a
translucent Qt Quick window over an mpv `d3d11` window, is the Intel 3D load
still near 6 % while the control bar is idle and while it fades? If the
overlay's composition cost brings it back to 25 % or more, the route is not
worth its risk and the work stops here. Measured on Tomer's PC with
`tools/perf/measure.ps1` (1080p, full screen, 30 s, upscaler off).

The spike ran with `CJ_NATIVE_VIDEO=gl` (Qt Quick on OpenGL) and `d3d11`
(Qt Quick on Direct3D 11), 1080p, full screen, 30 s, bar hidden and shown,
on Tomer's laptop; results in `docs/PERFORMANCE.md`.

## Step 2: built (PR #43)

- Settings > Picture > **Lighter video drawing** (Windows only, on by
  default since 2026-12-13, after the laptop tests against VLC; read at
  start, "Restart the app to switch").
  `CJ_NATIVE_VIDEO=on` or `off` overrides the setting for one run.
- `MpvPlayer::Mode::NativeWindow`: `vo=gpu-next`, `hwdec=d3d11va`
  (zero-copy; also after the hardware-decoding switch or an upscaler
  change), mpv's input on its window off, and the `fast` profile as before.
  Loads start at once (nothing waits for the Qt framebuffer).
- `NativeVideoWindow` (src/targets, Windows): owns the plain window, keeps
  it straight under the app window (same geometry; `SetWindowPos` on every
  move, resize, activation and every 500 ms), hides it while the app window
  is minimized, reports the picture's height for the upscalers, and on quit
  lets mpv close its output (pumping window messages) before the window
  goes. A close sent to it goes to the app window; closing the app window
  ends the app (Qt 6's quit gives up if any window refuses to close).
- `NativeVideoWindow::prepareGraphics()`: an alpha channel for the app
  window, Qt Quick on OpenGL. `Main.qml` is transparent while a video
  shows and the pages are hidden; `VideoSurface` is hidden and never makes
  a render context.
- Shader upscalers are mpv options and keep working. NVIDIA and Intel VSR
  already decode with `d3d11va`; to be checked on Tomer's PC.
- Tests: `tst_app` covers the setting. The window logic needs Windows and a
  GPU: hand test.

- No border anywhere, in both drawing modes (Tomer, 2026-12-07; OLED
  screens). Qt's 1 px full-screen border (`setHasBorderInFullScreen`, its
  workaround for Windows' exclusive full screen) is gone, and Windows 11's
  own 1 px window border is turned off with `DWMWA_BORDER_COLOR` =
  `DWMWA_COLOR_NONE` (`removeWindowBorder`). Watch for a black flash or a
  stall entering or leaving full screen, which is what Qt's border guarded
  against. The video window is placed in physical pixels over the app
  window's client area (Qt's logical geometry at 175 % left it 2 px off),
  and the control bar's fade runs 1 px past the bottom, since at 175 % the
  last pixel row of the screen is past the window's logical height.
  Seen on 2026-12-13 on the Intel chip: in full screen the video came and
  went (fine with the Start menu open over it). A borderless OpenGL window
  that exactly fills a screen is taken out of composition by the driver,
  and the see-through app window goes black. `keepOutOfExclusiveFullScreen`
  grows the app window one pixel row past a screen edge that no other
  screen touches (bottom first) whenever it would fill a screen exactly;
  that row is drawn nowhere, so there is still no border. The video window
  is clipped to the screen.

- NVIDIA VSR follows its card (2026-12-07). On a laptop running Jackie on
  the Intel chip (Power saving, or Windows' own pick), NVIDIA VSR used to
  be dropped silently, with Intel VSR in its place (which tore on battery).
  Now Upscaling also lists the VSR of the other card; picking it sets the
  app's graphics card preference to that card and offers "Restart now"
  (`GraphicsCards::pickUpscalerOnOtherCard`, `relaunch`). A saved NVIDIA
  VSR on a run that is on the other card moves the preference and starts
  the app again at once, once (`CJ_RESTARTED` guards the loop; the new copy
  waits for the old one to end before it looks for a running copy).

- NVIDIA VSR on battery (2026-12-07): NVIDIA's driver turns RTX VSR off
  on battery on every laptop ("RTX VSR only works on laptops with a main
  power source"), yet mpv still logs it as enabled. MpvPlayer polls the
  power status every 3 s while NVIDIA VSR is picked; on battery it drops
  the VSR filter, upscales with AMD FSR 1 instead, and the badge says
  "NVIDIA VSR paused on battery"; on the charger VSR comes back. Intel
  VSR's compatibility copy (intel-copyback) tore with NVIDIA (5 of 101
  grabs) and is never used with it.
- Direct3D 11 output (2026-12-09, Tomer OK'd the two CI libraries). OpenGL
  on the NVIDIA card tore on Tomer's laptop on battery in BOTH drawing
  modes, with every vsync option (nv1-nv3), and not with the upscaler off; VLC (Direct3D 11, same card, same clip, VSR, on
  battery) was clean. OpenGL on the NVIDIA card of an Optimus laptop cannot
  sync to a screen the Intel chip drives (a known problem: Dolphin issue
  7671; mpv's FAQ recommends d3d11). build-mpv.sh now enables d3d11 in
  libplacebo and mpv (shaderc + spirv-cross), and mpv's own window picks it
  first (gpu-context auto). The Qt path stays OpenGL (libmpv's render API
  has no Direct3D 11), so NVIDIA VSR is clean only with Lighter video
  drawing on.

What the spike showed and dropped: the empty-region trick (no saving) and
Qt Quick on Direct3D 11 (opaque white block).

## Open

- Mouse and keyboard focus between the two windows, and the cursor hiding.
- Screen readers and the Windows taskbar thumbnail show only one of the two.

## Android: the decoder straight to the screen

`JackieActivity` puts a `SurfaceView` under Qt's window, which is see-through
where the video is. mpv gets that surface (`MpvPlayer::setSurface`) and has two
ways to fill it (`MpvPlayer::needsRenderer`):

- `vo=mediacodec_embed`: the decoder chip writes the picture into the layer and
  the display hardware scales it. No copy, no graphics chip. The default.
- `vo=gpu` in the same layer, when something changes the picture or the chip
  cannot decode it: crop, colours, upscalers, picture subtitles, turned videos,
  software decoding, and styled subtitles (not on the light version).

Text subtitles over the first are the app's own (`SubtitleLine.qml`), from
mpv's `sub-text`.

## The light version (32-bit Android)

`CJ_LIGHT` (LightVersion.h; `CJ_LIGHT=1` in the environment turns it on
anywhere for a test). For TV boxes such as the Mi Box S: 2 GB of RAM and a
Mali-450. No upscalers, animations or poster effects; torrents stay in RAM
(96 MB) and never touch the box's flash. A 4K video plays only as the decoder
gives it (`tooBigToDraw`), so crop, colours and picture subtitles work up to
1080p, and a 4K video no chip decodes is refused with a message.
