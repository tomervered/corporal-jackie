#!/usr/bin/env bash
# Builds a playback-only libmpv for the Windows package, inside MSYS2 UCRT64,
# and the few other libraries whose MSYS2 builds carry far more than the
# player uses. MSYS2's own mpv links every encoder and graphics library FFmpeg
# can use (x265, AV1 encoders, SVG, JPEG XL, Vulkan shader compilers...),
# about 70 MB the player never loads. This build keeps the decoders and
# demuxers in packaging/ffmpeg-formats.txt, every parser, the image encoders
# screenshots use, Direct3D 11 hardware decoding, HTTPS through Windows' own
# TLS (schannel), and nothing for encoding video.
#
# FFmpeg, libplacebo, libass and everything else only mpv uses go inside
# libmpv-2.dll, where the link drops what nothing calls: one file to load at
# the start in place of 20. The libraries Qt uses too stay on their own.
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
LIBASS_VERSION=0.17.5
SHADERC_VERSION=v2026.5
SPIRV_CROSS_VERSION=vulkan-sdk-1.4.370.0
SDL_VERSION=release-3.4.22
# HarfBuzz stays a library of its own (Qt uses it too): the version MSYS2's Qt
# and FreeType were built with.
HARFBUZZ_VERSION=$(pacman -Q mingw-w64-ucrt-x86_64-harfbuzz | sed 's/.* //; s/-.*//')
# MSYS2 packages whose static libraries go into libmpv-2.dll or the player.
# collect-licenses.sh reads this list.
STATIC_PACKAGES="dav1d lcms2 uchardet zimg libdovi fribidi libunibreak libiconv"
HERE="$(cd "$(dirname "$0")" && pwd)"
PATCHES="$HERE/mpv-patches"
FORMATS=(); while IFS= read -r option; do FORMATS+=("$option"); done < <(bash "$HERE/../ffmpeg-formats.sh")
[ ${#FORMATS[@]} -eq 4 ] || { echo "packaging/ffmpeg-formats.sh failed" >&2; exit 1; }
FORMATS_ID=$(sha1sum "$HERE/../ffmpeg-formats.txt" | cut -c1-8)
STAMP="$PREFIX/.built-$FFMPEG_VERSION-$LIBPLACEBO_VERSION-$MPV_VERSION-$HARFBUZZ_VERSION-12-$FORMATS_ID"

if [ -f "$STAMP" ]; then
    echo "Using cached build in $PREFIX"
    exit 0
fi

SRC=$(mktemp -d)
JOBS=$(nproc)
export PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
export PATH="$PREFIX/bin:$PATH"
# Sections let the last link drop single functions.
SECTIONS="-ffunction-sections -fdata-sections"
CMAKE="cmake -G Ninja -DCMAKE_INSTALL_PREFIX=$(cygpath -m "$PREFIX") -DCMAKE_INSTALL_LIBDIR=lib"
mkdir -p "$PREFIX/lib/pkgconfig" "$PREFIX/include"

# Makes pkg-config give a static library's own needs to whoever links it: they
# are listed apart (".private"), and only a fully static link reads them.
give_needs() {
    for pc in "$@"; do
        awk -F': *' '/^(Requires|Libs)(\.private)?:/ { sub(/\.private/, "", $1); all[$1] = all[$1] " " $2; next } { print }
            END { for (k in all) print k ":" (k == "Requires" ? commas(all[k]) : all[k]) }
            function commas(list) { gsub(/,/, " ", list); return list }' "$PREFIX/lib/pkgconfig/$pc.pc" > "$SRC/pc"
        mv "$SRC/pc" "$PREFIX/lib/pkgconfig/$pc.pc"
    done
}

echo "::group::Static libraries from MSYS2"
# Copied without their import libraries, so a link finds only the static ones.
for package in $STATIC_PACKAGES; do
    for file in $(pacman -Qlq "mingw-w64-ucrt-x86_64-$package" | grep -E '/(include/.*[^/]|lib/[^/]*\.a|lib/pkgconfig/[^/]*\.pc)$' | grep -v '\.dll\.a$'); do
        install -D "$file" "$PREFIX/${file#/ucrt64/}"
        case $file in *.pc) give_needs "$(basename "$file" .pc)" ;; esac
    done
done
ls "$PREFIX/lib"
# For the libraries without a pkg-config file (libiconv).
export LIBRARY_PATH="$PREFIX/lib" CPATH="$PREFIX/include"
echo "::endgroup::"

echo "::group::HarfBuzz $HARFBUZZ_VERSION"
# Without GLib and Graphite, which nothing here uses and which bring PCRE2,
# libintl and libiconv.
git clone --depth 1 --branch "$HARFBUZZ_VERSION" https://github.com/harfbuzz/harfbuzz.git "$SRC/harfbuzz"
cd "$SRC/harfbuzz"
meson setup build --prefix="$PREFIX" --buildtype=release --default-library=shared \
    -Dauto_features=disabled -Dtests=disabled -Ddocs=disabled -Dutilities=disabled -Dfreetype=enabled
meson install -C build
echo "::endgroup::"

echo "::group::libass $LIBASS_VERSION"
# Fonts through DirectWrite, as before: mpv asks it first on Windows, so
# Fontconfig (and expat) only came along.
git clone --depth 1 --branch "$LIBASS_VERSION" https://github.com/libass/libass.git "$SRC/libass"
cd "$SRC/libass"
meson setup build --prefix="$PREFIX" --buildtype=release --default-library=static \
    -Dfontconfig=disabled -Ddirectwrite=enabled -Dasm=enabled -Dlibunibreak=enabled \
    -Dtest=disabled -Dcompare=disabled -Dprofile=disabled -Dfuzz=disabled -Dcheckasm=disabled
meson install -C build
give_needs libass
echo "::endgroup::"

echo "::group::shaderc $SHADERC_VERSION"
# Turns mpv's shaders into SPIR-V. Without the HLSL reader (they are GLSL).
# Its parts at the revisions shaderc names.
git clone --depth 1 --branch "$SHADERC_VERSION" https://github.com/google/shaderc.git "$SRC/shaderc"
cd "$SRC/shaderc"
for part in glslang=KhronosGroup/glslang spirv-headers=KhronosGroup/SPIRV-Headers spirv-tools=KhronosGroup/SPIRV-Tools; do
    name=${part%%=*}
    git init -q "third_party/$name"
    git -C "third_party/$name" fetch -q --depth 1 "https://github.com/${part#*=}.git" \
        "$(sed -n "s/.*'${name//-/_}_revision': '\(.*\)'.*/\1/p" DEPS)"
    git -C "third_party/$name" checkout -q FETCH_HEAD
done
$CMAKE -S . -B build -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_CXX_FLAGS="$SECTIONS" \
    -DSHADERC_SKIP_TESTS=ON -DSHADERC_SKIP_EXAMPLES=ON -DSHADERC_SKIP_COPYRIGHT_CHECK=ON \
    -DENABLE_HLSL=OFF -DENABLE_GLSLANG_BINARIES=OFF -DSPIRV_SKIP_EXECUTABLES=ON
cmake --build build --target shaderc_combined
cp build/libshaderc/libshaderc_combined.a "$PREFIX/lib/"
cp -r libshaderc/include/shaderc "$PREFIX/include/"
cat > "$PREFIX/lib/pkgconfig/shaderc.pc" <<PC
prefix=$PREFIX
Name: shaderc
Description: Shader compiler, static
Version: ${SHADERC_VERSION#v}
Libs: -L\${prefix}/lib -lshaderc_combined -lstdc++
Cflags: -I\${prefix}/include
PC
echo "::endgroup::"

echo "::group::SPIRV-Cross $SPIRV_CROSS_VERSION"
# Turns SPIR-V into Direct3D's HLSL. Without its Metal, C++ and JSON writers.
git clone --depth 1 --branch "$SPIRV_CROSS_VERSION" https://github.com/KhronosGroup/SPIRV-Cross.git "$SRC/spirv-cross"
cd "$SRC/spirv-cross"
$CMAKE -S . -B build -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_CXX_FLAGS="$SECTIONS" \
    -DSPIRV_CROSS_SHARED=OFF -DSPIRV_CROSS_CLI=OFF -DSPIRV_CROSS_ENABLE_TESTS=OFF \
    -DSPIRV_CROSS_ENABLE_MSL=OFF -DSPIRV_CROSS_ENABLE_CPP=OFF -DSPIRV_CROSS_ENABLE_REFLECT=OFF
cmake --build build
cmake --install build
# libplacebo and mpv look for the shared library's pkg-config name.
cat > "$PREFIX/lib/pkgconfig/spirv-cross-c-shared.pc" <<PC
prefix=$PREFIX
Name: spirv-cross-c-shared
Description: C API for SPIRV-Cross, static
Version: $(sed -n 's/^Version: //p' "$PREFIX/lib/pkgconfig/spirv-cross-c.pc")
Libs: -L\${prefix}/lib -lspirv-cross-c -lspirv-cross-hlsl -lspirv-cross-glsl -lspirv-cross-core -lstdc++
Cflags: -I\${prefix}/include/spirv_cross
PC
echo "::endgroup::"

echo "::group::SDL $SDL_VERSION"
# Gamepads only (docs/CONTROLLERS.md), inside the player: SDL's sound, video,
# drawing, cameras and dialogs are left out.
git clone --depth 1 --branch "$SDL_VERSION" https://github.com/libsdl-org/SDL.git "$SRC/sdl"
cd "$SRC/sdl"
$CMAKE -S . -B build -DCMAKE_BUILD_TYPE=MinSizeRel -DCMAKE_C_FLAGS="$SECTIONS" \
    -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF \
    -DSDL_AUDIO=OFF -DSDL_VIDEO=OFF -DSDL_GPU=OFF -DSDL_RENDER=OFF -DSDL_CAMERA=OFF \
    -DSDL_HAPTIC=OFF -DSDL_SENSOR=OFF -DSDL_DIALOG=OFF -DSDL_TRAY=OFF
cmake --build build
cmake --install build
echo "::endgroup::"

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
    --disable-shared --enable-static --extra-cflags="$SECTIONS" \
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
give_needs libavcodec libavfilter libavformat libavutil libswresample libswscale
# The LGPL build: no GPL-only filters or libraries, no version 3 upgrade.
grep -q '^#define CONFIG_GPL 0$' config.h && grep -q '^#define CONFIG_VERSION3 0$' config.h \
    || { echo "FFmpeg was configured as GPL; the package must be LGPL" >&2; exit 1; }
echo "::endgroup::"

echo "::group::libplacebo $LIBPLACEBO_VERSION"
git clone --depth 1 --branch "$LIBPLACEBO_VERSION" --recurse-submodules --shallow-submodules \
    https://github.com/haasn/libplacebo.git "$SRC/libplacebo"
cd "$SRC/libplacebo"
CFLAGS=$SECTIONS CXXFLAGS=$SECTIONS meson setup build --prefix="$PREFIX" --buildtype=release --default-library=static \
    -Dvulkan=disabled -Dshaderc=enabled -Dglslang=disabled \
    -Dopengl=enabled -Dd3d11=enabled \
    -Dlcms=enabled -Dlibdovi=enabled \
    -Ddemos=false -Dtests=false
meson compile -C build
meson install -C build
give_needs libplacebo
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
CFLAGS=$SECTIONS LDFLAGS=-Wl,--gc-sections meson setup build --prefix="$PREFIX" --buildtype=release \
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

echo "libmpv-2.dll loads:"
objdump -p "$PREFIX/bin/libmpv-2.dll" | sed -n 's/.*DLL Name: //p' | tr '\n' ' '; echo
ls -l "$PREFIX"/bin/*.dll
touch "$STAMP"
