#!/usr/bin/env bash
# Builds a playback-only FFmpeg, libplacebo and libmpv for the Windows package,
# inside MSYS2 UCRT64. MSYS2's own mpv links every encoder and graphics
# library FFmpeg can use (x265, AV1 encoders, SVG, JPEG XL, Vulkan shader
# compilers...), about 70 MB the player never loads. This build keeps the
# decoders and demuxers in packaging/ffmpeg-formats.txt, every parser, the
# image encoders screenshots use, Direct3D
# 11 hardware decoding, HTTPS through Windows' own TLS (schannel), and nothing for encoding video.
#
# Both FFmpeg and mpv are built as LGPL (FFmpeg without --enable-gpl, mpv with
# -Dgpl=false), so the app ships no GPL code. The build stops if either one
# ends up GPL anyway (see the checks after each build).
#
# Usage: build-mpv.sh <prefix>   (installs into <prefix>; skips if done)
set -euo pipefail

PREFIX=$1
FFMPEG_VERSION=n7.1.5
LIBPLACEBO_VERSION=v7.349.0
MPV_VERSION=v0.41.0
HERE="$(cd "$(dirname "$0")" && pwd)"
PATCHES="$HERE/mpv-patches"
FORMATS=(); while IFS= read -r option; do FORMATS+=("$option"); done < <(bash "$HERE/../ffmpeg-formats.sh")
[ ${#FORMATS[@]} -eq 4 ] || { echo "packaging/ffmpeg-formats.sh failed" >&2; exit 1; }
FORMATS_ID=$(sha1sum "$HERE/../ffmpeg-formats.txt" | cut -c1-8)
STAMP="$PREFIX/.built-$FFMPEG_VERSION-$LIBPLACEBO_VERSION-$MPV_VERSION-12-$FORMATS_ID"

if [ -f "$STAMP" ]; then
    echo "Using cached build in $PREFIX"
    exit 0
fi

SRC=$(mktemp -d)
JOBS=$(nproc)
export PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
export PATH="$PREFIX/bin:$PATH"

echo "::group::FFmpeg $FFMPEG_VERSION"
git clone --depth 1 --branch "$FFMPEG_VERSION" https://github.com/FFmpeg/FFmpeg.git "$SRC/ffmpeg"
cd "$SRC/ffmpeg"
# CVE-2026-70628: the DVB subtitle parser checks the room left in its
# 64 KiB buffer with a sum that can overflow, so a crafted subtitle stream in
# a torrent writes past the buffer. FFmpeg fixed it upstream after n7.1.5;
# this applies the same one-line fix (subtract instead of add). Remove it
# when FFMPEG_VERSION moves past the fix. The build stops if the line is not
# there, so a version bump cannot drop the fix without anyone noticing.
DVBSUB_OLD='if (buf_size - buf_pos + pc->packet_index > PARSE_BUF_SIZE)'
DVBSUB_NEW='if (buf_size - buf_pos > PARSE_BUF_SIZE - pc->packet_index)'
grep -qF "$DVBSUB_OLD" libavcodec/dvbsub_parser.c \
    || { echo "dvbsub_parser.c changed: check whether CVE-2026-70628 is fixed upstream" >&2; exit 1; }
# Neither string holds a character sed treats as special.
sed -i "s/$DVBSUB_OLD/$DVBSUB_NEW/" libavcodec/dvbsub_parser.c
grep -qF "$DVBSUB_NEW" libavcodec/dvbsub_parser.c
# Filters: only the ones mpv can reach in this app. FFmpeg adds format,
# scale and resample filters to a filter graph by itself when formats differ;
# deinterlacing (mpv's "d" key) uses yadif or bwdif.
# The app sets no other filter (MpvPlayer's only "vf" is mpv's own d3d11vpp),
# so the 400-odd others were never loaded (avfilter 4.0 MB -> under 1 MB).
./configure --prefix="$PREFIX" \
    --enable-shared --disable-static \
    --disable-programs --disable-doc --disable-debug \
    --disable-avdevice --disable-postproc \
    --disable-encoders --enable-encoder=png,mjpeg,bmp \
    --disable-muxers \
    --disable-filters --enable-filter=format,aformat,scale,aresample,null,anull,yadif,bwdif \
    "${FORMATS[@]}" \
    --disable-autodetect \
    --enable-d3d11va --enable-dxva2 --enable-w32threads \
    --enable-zlib --enable-libdav1d --enable-schannel
make -j"$JOBS"
make install
# The LGPL build: no GPL-only filters or libraries, no version 3 upgrade.
grep -q '^#define CONFIG_GPL 0$' config.h && grep -q '^#define CONFIG_VERSION3 0$' config.h \
    || { echo "FFmpeg was configured as GPL; the package must be LGPL" >&2; exit 1; }
echo "::endgroup::"

echo "::group::libplacebo $LIBPLACEBO_VERSION"
git clone --depth 1 --branch "$LIBPLACEBO_VERSION" --recurse-submodules --shallow-submodules \
    https://github.com/haasn/libplacebo.git "$SRC/libplacebo"
cd "$SRC/libplacebo"
meson setup build --prefix="$PREFIX" --buildtype=release \
    -Dvulkan=disabled -Dshaderc=enabled -Dglslang=disabled \
    -Dopengl=enabled -Dd3d11=enabled \
    -Dlcms=enabled -Dlibdovi=enabled \
    -Ddemos=false -Dtests=false
meson compile -C build
meson install -C build
echo "::endgroup::"

echo "::group::mpv $MPV_VERSION"
# Direct3D 11 output (shaderc and spirv-cross, both Apache-2.0, turn mpv's
# shaders into Direct3D's): mpv's own video window (docs/NATIVE_VIDEO.md)
# presents through a DXGI flip-model swap chain, as VLC does. Its OpenGL
# output tore on a laptop running NVIDIA VSR on battery, where the NVIDIA
# card's frames reach a screen wired to the Intel chip (2026-12-07).
git clone --depth 1 --branch "$MPV_VERSION" https://github.com/mpv-player/mpv.git "$SRC/mpv"
cd "$SRC/mpv"
# Our patches (see mpv-patches/README.md): a D3D11 hwdec for the OpenGL
# render API, which NVIDIA/Intel Video Super Resolution needs.
for patch in "$PATCHES"/*.patch; do
    git apply --verbose "$patch"
done
meson setup build --prefix="$PREFIX" --buildtype=release \
    -Dlibmpv=true -Dcplayer=false -Dtests=false -Dgpl=false \
    -Dlua=disabled -Djavascript=disabled -Dlibarchive=disabled \
    -Drubberband=disabled -Dlibbluray=disabled -Ddvdnav=disabled -Dcdda=disabled \
    -Dvulkan=disabled -Dshaderc=enabled -Dspirv-cross=enabled \
    -Dsdl2-audio=disabled -Dsdl2-video=disabled -Dsdl2-gamepad=disabled -Dopenal=disabled \
    -Dlibavdevice=disabled -Djpeg=disabled -Dvapoursynth=disabled \
    -Dvaapi=disabled -Dcuda-hwaccel=disabled -Dcuda-interop=disabled \
    -Degl-angle=disabled -Degl-angle-lib=disabled -Degl-angle-win32=disabled \
    -Dgl=enabled -Dgl-win32=enabled -Dd3d11=enabled -Dd3d-hwaccel=enabled \
    -Dwasapi=enabled -Dlcms2=enabled -Duchardet=enabled -Dzimg=enabled -Diconv=enabled
meson compile -C build
meson install -C build
# LGPL mode leaves HAVE_GPL at 0 in mpv's generated config.
grep -q '^#define HAVE_GPL 0$' build/config.h \
    || { echo "mpv was built as GPL; the package must be LGPL" >&2; exit 1; }
echo "::endgroup::"

touch "$STAMP"
