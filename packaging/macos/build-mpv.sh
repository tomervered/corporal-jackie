#!/usr/bin/env bash
# Builds a playback-only libmpv, with FFmpeg and libplacebo inside, for the macOS package,
# from the same versions, options and steps as packaging/windows/build-mpv.sh
# (packaging/player-parts.sh), LGPL too.
# Homebrew's mpv and FFmpeg are GPL builds (x264, x265 and other GPL parts),
# so the package uses these instead.
#
# Needs from Homebrew: meson ninja nasm pkgconf dav1d libass lcms2 uchardet
# zimg. (Homebrew has no libdovi, so Dolby Vision metadata handling is left out on macOS.)
#
# Usage: build-mpv.sh <prefix>   (installs into <prefix>; skips if done)
set -euo pipefail

PREFIX=$1
. "$(dirname "$0")/../player-parts.sh"
STAMP="$PREFIX/.built-$FFMPEG_VERSION-$LIBPLACEBO_VERSION-$MPV_VERSION-5"

if [ -f "$STAMP" ]; then
    echo "Using cached build in $PREFIX"
    exit 0
fi

echo "::group::FFmpeg $FFMPEG_VERSION"
get_ffmpeg
# VideoToolbox does the hardware decoding (and has a deinterlacer of its own),
# Secure Transport (Apple's TLS) the HTTPS; OpenSSL would need version 3 of the LGPL.
build_ffmpeg --enable-filter="$FFMPEG_FILTERS,yadif_videotoolbox" --enable-videotoolbox --enable-securetransport
echo "::endgroup::"

echo "::group::libplacebo $LIBPLACEBO_VERSION"
build_libplacebo -Dshaderc=disabled -Dd3d11=disabled -Dlibdovi=auto
echo "::endgroup::"

echo "::group::mpv $MPV_VERSION"
get mpv "$MPV_VERSION" mpv-player/mpv
LDFLAGS="-Wl,-dead_strip -Wl,-exported_symbol,_mpv_*" build_mpv -Dshaderc=disabled -Dspirv-cross=disabled
echo "::endgroup::"

echo "::group::SDL $SDL_VERSION"
build_sdl -DCMAKE_INSTALL_PREFIX="$PREFIX"
echo "::endgroup::"

touch "$STAMP"
