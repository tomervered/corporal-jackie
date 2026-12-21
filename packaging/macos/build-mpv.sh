#!/usr/bin/env bash
# Builds a playback-only libmpv, with FFmpeg and libplacebo inside, for the macOS package,
# the same versions and the same LGPL licensing as packaging/windows/build-mpv.sh.
# Homebrew's mpv and FFmpeg are GPL builds (x264, x265 and other GPL parts),
# so the package uses these instead.
#
# Needs from Homebrew: meson ninja nasm pkgconf dav1d libass lcms2 uchardet
# zimg. (Homebrew has no libdovi, so Dolby Vision metadata handling is left out on macOS.)
#
# Usage: build-mpv.sh <prefix>   (installs into <prefix>; skips if done)
set -euo pipefail

PREFIX=$1
FFMPEG_VERSION=n7.1.5
LIBPLACEBO_VERSION=v7.349.0
MPV_VERSION=v0.41.0
SDL_VERSION=release-3.4.22
HERE="$(cd "$(dirname "$0")" && pwd)"
FORMATS=(); while IFS= read -r option; do FORMATS+=("$option"); done < <(bash "$HERE/../ffmpeg-formats.sh")
[ ${#FORMATS[@]} -eq 4 ] || { echo "packaging/ffmpeg-formats.sh failed" >&2; exit 1; }
FORMATS_ID=$(shasum "$HERE/../ffmpeg-formats.txt" | cut -c1-8)
STAMP="$PREFIX/.built-$FFMPEG_VERSION-$LIBPLACEBO_VERSION-$MPV_VERSION-4s-$FORMATS_ID"

if [ -f "$STAMP" ]; then
    echo "Using cached build in $PREFIX"
    exit 0
fi

SRC=$(mktemp -d)
JOBS=$(sysctl -n hw.ncpu)
export PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
export PATH="$PREFIX/bin:$PATH"

# FFmpeg and libplacebo go inside libmpv, where the link drops what nothing calls.
GIVE_NEEDS="$(cd "$(dirname "$0")/.." && pwd)/give-needs.sh"
give_needs() { for pc in "$@"; do "$GIVE_NEEDS" "$PREFIX/lib/pkgconfig/$pc.pc"; done; }

echo "::group::FFmpeg $FFMPEG_VERSION"
git clone --depth 1 --branch "$FFMPEG_VERSION" https://github.com/FFmpeg/FFmpeg.git "$SRC/ffmpeg"
cd "$SRC/ffmpeg"
# The same fix as the Windows build (CVE-2026-70628, DVB subtitle parser).
DVBSUB_OLD='if (buf_size - buf_pos + pc->packet_index > PARSE_BUF_SIZE)'
DVBSUB_NEW='if (buf_size - buf_pos > PARSE_BUF_SIZE - pc->packet_index)'
grep -qF "$DVBSUB_OLD" libavcodec/dvbsub_parser.c \
    || { echo "dvbsub_parser.c changed: check whether CVE-2026-70628 is fixed upstream" >&2; exit 1; }
sed -i '' "s/$DVBSUB_OLD/$DVBSUB_NEW/" libavcodec/dvbsub_parser.c
grep -qF "$DVBSUB_NEW" libavcodec/dvbsub_parser.c
# Filters: only the ones mpv can reach in this app. FFmpeg adds format,
# scale and resample filters to a filter graph by itself when formats differ;
# deinterlacing (mpv's "d" key) uses yadif or bwdif, or yadif_videotoolbox on
# VideoToolbox frames.
# The app sets no other filter (its only "vf" is mpv's own d3d11vpp, on Windows),
# so the 400-odd others were never loaded (avfilter 4.0 MB -> under 1 MB).
# LGPL: no --enable-gpl, no --enable-version3. VideoToolbox does the hardware
# decoding, Secure Transport (Apple's TLS) the HTTPS; OpenSSL would need version3.
./configure --prefix="$PREFIX" \
    --disable-shared --enable-static \
    --disable-programs --disable-doc --disable-debug \
    --disable-avdevice --disable-postproc \
    --disable-encoders --enable-encoder=png,mjpeg,bmp \
    --disable-muxers \
    --disable-filters --enable-filter=format,aformat,scale,aresample,null,anull,yadif,bwdif,yadif_videotoolbox \
    "${FORMATS[@]}" \
    --disable-autodetect \
    --enable-videotoolbox --enable-securetransport \
    --enable-zlib --enable-libdav1d
make -j"$JOBS"
make install
grep -q '^#define CONFIG_GPL 0$' config.h && grep -q '^#define CONFIG_VERSION3 0$' config.h \
    || { echo "FFmpeg was configured as GPL; the package must be LGPL" >&2; exit 1; }
give_needs libavcodec libavfilter libavformat libavutil libswresample libswscale
echo "::endgroup::"

echo "::group::libplacebo $LIBPLACEBO_VERSION"
git clone --depth 1 --branch "$LIBPLACEBO_VERSION" --recurse-submodules --shallow-submodules \
    https://github.com/haasn/libplacebo.git "$SRC/libplacebo"
cd "$SRC/libplacebo"
meson setup build --prefix="$PREFIX" --buildtype=minsize --default-library=static \
    -Dvulkan=disabled -Dshaderc=disabled -Dglslang=disabled \
    -Dopengl=enabled -Dd3d11=disabled \
    -Dlcms=disabled -Dlibdovi=disabled \
    -Ddemos=false -Dtests=false
meson compile -C build
meson install -C build
give_needs libplacebo
echo "::endgroup::"

echo "::group::mpv $MPV_VERSION"
git clone --depth 1 --branch "$MPV_VERSION" https://github.com/mpv-player/mpv.git "$SRC/mpv"
cd "$SRC/mpv"
LDFLAGS="-Wl,-dead_strip -Wl,-exported_symbol,_mpv_*" meson setup build --prefix="$PREFIX" --buildtype=minsize \
    -Dlibmpv=true -Dcplayer=false -Dtests=false -Dgpl=false \
    -Dlua=disabled -Djavascript=disabled -Dlibarchive=disabled \
    -Drubberband=disabled -Dlibbluray=disabled -Ddvdnav=disabled -Dcdda=disabled \
    -Dvulkan=disabled -Dshaderc=disabled -Dspirv-cross=disabled \
    -Dsdl2-audio=disabled -Dsdl2-video=disabled -Dsdl2-gamepad=disabled -Dopenal=disabled \
    -Dlibavdevice=disabled -Djpeg=disabled -Dvapoursynth=disabled \
    -Dlcms2=disabled -Duchardet=enabled -Dzimg=disabled -Diconv=enabled
meson compile -C build
meson install -C build
grep -q '^#define HAVE_GPL 0$' build/config.h \
    || { echo "mpv was built as GPL; the package must be LGPL" >&2; exit 1; }
echo "::endgroup::"

echo "::group::SDL $SDL_VERSION"
# Gamepads only (docs/CONTROLLERS.md), inside the player: SDL's sound, video,
# drawing, cameras and dialogs are left out, as in the Windows build.
git clone --depth 1 --branch "$SDL_VERSION" https://github.com/libsdl-org/SDL.git "$SRC/sdl"
cd "$SRC/sdl"
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_INSTALL_PREFIX="$PREFIX" \
    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF \
    -DSDL_AUDIO=OFF -DSDL_VIDEO=OFF -DSDL_GPU=OFF -DSDL_RENDER=OFF -DSDL_CAMERA=OFF \
    -DSDL_HAPTIC=OFF -DSDL_SENSOR=OFF -DSDL_DIALOG=OFF -DSDL_TRAY=OFF
cmake --build build
cmake --install build
echo "::endgroup::"

touch "$STAMP"
