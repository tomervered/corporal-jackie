# Native Direct3D 11 video on Windows

Status: step 1 spike measured (PR #43): Intel 3D 28 % -> 12-14.7 %, VLC 9.5 %, mpv alone 10.7 % (table in `docs/PERFORMANCE.md`). The route holds; step 2 next.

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
- Windows only. Linux, macOS and Android keep the render API path.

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

### Running the spike

Windows only, off unless asked for. Start the app with the environment
variable `CJ_NATIVE_VIDEO` set:

- `CJ_NATIVE_VIDEO=gl`: the app window is drawn with OpenGL, as today.
- `CJ_NATIVE_VIDEO=d3d11`: the app window is drawn with Direct3D 11 (Qt can
  then use DirectComposition for the see-through window).

mpv then uses `vo=gpu-next`, `gpu-api=d3d11`, `hwdec=d3d11va` and the `fast`
profile, drawing into a plain window kept under the app window (the app
window is its owned window, so Windows keeps it on top). The app window turns
see-through while a video plays and the pages are hidden; `VideoSurface` is
hidden. Subtitles are drawn by mpv in its window. Upscalers are untested in
this mode: keep them off.

Measure, for each of `gl` and `d3d11`, 1080p, full screen, 30 s:
control bar hidden, and control bar shown (mouse moved every few seconds).
Compare with the 6.3 % (mpv alone) and 25 % (as built with `fast`) rows.

Code: `prepareNativeVideoSpike` and `attachNativeVideoWindow` in
`src/app/main.cpp`, `MpvPlayer::nativeWindowRequest` / `setNativeWindow`, and
the `nativeVideo` context property in `Main.qml`. All of it goes if the
spike fails.

## Step 2: if the spike holds

- `MpvPlayer`: a `Mode::NativeWindow` that sets `wid` and the D3D11 options,
  falls back to the render API if the window cannot be created.
- A `NativeVideoWindow` class that owns the HWND, follows the overlay, handles
  full screen and DPI.
- Upscalers: the shader upscalers (FSR 1 and others) are mpv options and keep
  working; NVIDIA and Intel VSR go through `d3d11va` and become simpler.
- Settings: a switch to return to the old path while this is new.
- Tests: `tst_ui` still uses the old path (offscreen); the window logic needs a
  Windows-only test.

## Open

- Does the translucent overlay cost too much (Step 1)?
- Mouse and keyboard focus between the two windows, and the cursor hiding.
- Screen readers and the Windows taskbar thumbnail show only one of the two.
