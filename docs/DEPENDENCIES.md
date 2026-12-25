# Dependency register

Every library the app ships with or links. Rule 9 of the build plan: add a row here, and check its license, before merging anything that adds a dependency.

The app is licensed **GPL-3.0-or-later**, so every dependency must be GPL-3.0 compatible. All of the ones below are.

## Linked by our code

| Name | Version | License | How it's linked | How it arrives | Used by |
| --- | --- | --- | --- | --- | --- |
| Qt 6 (Core, Gui, Network, Qml, Quick, QuickTemplates2, QuickShapes, OpenGL) | 6.4 or newer; Windows CI has 6.12 | LGPL-3.0 | Dynamic | MSYS2 / Homebrew / apt | ui, app, all layers (QtCore); sources (Network, HTTPS through Qt's TLS plugin) |
| libmpv | Windows: mpv 0.41.0 built by us; elsewhere 0.37 or newer from the package manager | LGPL-2.1-or-later in the Windows and macOS packages (`-Dgpl=false`); apt's GPL build in the Linux CI jobs | Dynamic | Windows: `packaging/windows/build-mpv.sh`; macOS: `packaging/macos/build-mpv.sh`; apt on Linux | targets, transports (stream callback API) |
| libtorrent-rasterbar | 2.1.2 built by us with one patch; any 2.x works unpatched | BSD-3-Clause | Static | `third_party/libtorrent/build.sh` | broker only |
| SQLite | 3.x | Public domain | Dynamic | MSYS2 / macOS SDK / apt | storage (Step 6) |

## Pulled in by those

On Windows the package holds exactly what `ldd` finds; each CI run prints the full DLL list in its Package step. mpv's own parts (FFmpeg, libplacebo, libass, shaderc and the rest) are linked into `libmpv-2.dll`, and SDL and OpenSSL into the player, so the linker drops what neither uses.

| Name | Comes with | License |
| --- | --- | --- |
| FFmpeg 7.1.5 (avcodec, avformat, avfilter, avutil, swscale), decoders only, built by us on Windows and macOS with the upstream fix for CVE-2026-70628 applied (`packaging/player-parts.sh`, `docs/SECURITY.md`) | mpv | LGPL-2.1-or-later (built without `--enable-gpl`; both `build-mpv.sh` scripts stop if it is GPL) |
| libplacebo 7.349, built by us on Windows | mpv | LGPL-2.1-or-later |
| dav1d (AV1 decoder) | FFmpeg | BSD-2-Clause |
| libass, fribidi, libunibreak, HarfBuzz, FreeType; graphite2, Fontconfig, expat on macOS only | mpv (subtitles) | ISC, LGPL-2.1+, zlib License, MIT, FreeType License; LGPL-2.1+ or MPL, MIT-style, MIT |
| shaderc (with glslang and SPIRV-Tools), SPIRV-Cross (Windows, built by us) | mpv / libplacebo (Direct3D 11 shaders) | Apache-2.0, BSD-3-Clause and others, Apache-2.0, Apache-2.0 |
| SDL 3, its gamepad part (Windows and macOS, built by us) | the player | zlib License |
| Little CMS 2, libdovi, zimg, uchardet | mpv / libplacebo (color, Dolby Vision, scaling, subtitle encodings) | MIT, MIT, WTFPL, MPL-1.1 / GPL-2.0+ / LGPL-2.1+ |
| GLib, PCRE2, libintl (macOS only), libiconv | HarfBuzz / mpv | LGPL-2.1+, BSD-3-Clause, LGPL-2.1+, LGPL-2.1+ |
| libpng, libjpeg-turbo, zlib, zstd | Qt image plugins, FFmpeg | libpng License, IJG and BSD-3-Clause, zlib License, BSD-3-Clause |
| libwebp (with libsharpyuv) | Qt image plugin for WebP posters (qt6-imageformats; only the WebP, JPEG, GIF and ICO plugins ship) | BSD-3-Clause |
| OpenSSL 3 | libtorrent | Apache-2.0 |
| Boost | libtorrent (headers) | BSL-1.0 |
| GCC runtime (libstdc++, libgcc_s) | MinGW toolchain on Windows | GPL-3.0 with the GCC Runtime Library Exception |

The small `CorporalJackie.exe` launcher on Windows is plain C, linked statically, and needs no DLLs.

Not used, though the build plan named it: KDE MpvQt. Step 1 wrote its own bridge on mpv's render API instead, so it is not a dependency.

ICU, which Qt uses for sorting, time zones and old text encodings, is not in the packages: Windows (1703 or newer) and macOS have their own. Small libraries under ICU's names pass Qt's calls on to it: on Windows a list of forwards, on macOS one jump for each function (`packaging/windows/use-windows-icu.py`, `packaging/macos/use-macos-icu.sh`); `--smoke-test` checks the three uses.

## Notices in the packages

CI adds three things to each package, in its `Legal & Privacy` folder: `THIRD_PARTY_NOTICES.txt` (from `packaging/`), a `licenses` folder with the license files of every library in the package, and `SOURCE.txt` with the exact versions and where to get their source. `packaging/windows/collect-licenses.sh` finds the MSYS2 package behind each shipped DLL and fetches the license files of FFmpeg, libplacebo and mpv at the tags we build. `packaging/macos/collect-licenses.sh` does the same for the Homebrew formulae behind each bundled library. A few packages ship no license file (such as Homebrew's Qt and GLib); `packaging/licenses` holds theirs, taken from upstream. The Package step fails when a shipped library has no license file at all. When a dependency with a new license joins, add it to `THIRD_PARTY_NOTICES.txt` too.

## Version pinning

The mpv, FFmpeg, libplacebo and SDL versions for Windows and macOS are fixed in `packaging/player-parts.sh`, with the options and build steps both share. Everything else takes the package manager's current version, which keeps CI simple while nothing depends on exact versions. The app logs the version of each library it actually loaded at startup, and CI prints them, so any change shows up in the logs.

Before the first public release (Step 9), pin the rest: a fixed Qt, fixed libmpv builds on macOS, and fixed libtorrent and SQLite versions.

## Playback benchmark

`tests/bench/bench_decode.cpp` runs libmpv headless on three 1080p clips in `tests/data/bench` (H.264, HEVC 10-bit, AV1) and reports decode speed, CPU time, peak memory and seek time. The Windows CI job builds a baseline ref's libraries (cached) and benchmarks both on the same machine in the same run, then compares them (`compare_decode.sh`, tolerance 25 %, results in the job summary). It is opt-in, for changes to mpv, FFmpeg, their build flags or the playback path, and does not run on ordinary pushes and pull requests. To run it:

- **By hand:** Actions, CI, "Run workflow", pick the branch and set `bench_baseline` to a ref such as `main`. Ticking `benchmarks` runs it too, along with the torrent benchmarks (about 20 minutes more).
- **On a pull request:** add the label `benchmark`, then push. The label is read when CI starts, so it applies from the next push.
- **Weekly:** the Monday scheduled run on main includes it.

To make it run on every build again, set `CJ_DECODE_BENCH` to `true` at the top of `.github/workflows/ci.yml` (or revert the commit that made it opt-in).
