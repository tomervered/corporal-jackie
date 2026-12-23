#!/usr/bin/env bash
# Builds a playback-only libmpv for the Windows package, inside MSYS2 UCRT64,
# and the few other libraries whose MSYS2 builds carry far more than the
# player uses. MSYS2's own mpv links every encoder and graphics library FFmpeg
# can use (x265, AV1 encoders, SVG, JPEG XL, Vulkan shader compilers...),
# about 70 MB the player never loads. This build keeps every decoder, demuxer
# and parser, the image encoders screenshots use, Direct3D 11 hardware
# decoding, HTTPS through Windows' own TLS (schannel), and nothing for
# encoding video.
#
# FFmpeg, libplacebo, libass and everything else only mpv uses go inside
# libmpv-2.dll, where the link drops what nothing calls: one file to load at
# the start in place of 20. The libraries Qt uses too stay on their own.
#
# The versions, options and steps it shares with the macOS build are in
# packaging/player-parts.sh.
#
# Both FFmpeg and mpv are built as LGPL (FFmpeg without --enable-gpl, mpv with
# -Dgpl=false), so the app ships no GPL code. The build stops if either one
# ends up GPL anyway (see the checks after each build).
#
# Usage: build-mpv.sh <prefix>   (installs into <prefix>; skips if done)
set -euo pipefail

PREFIX=$1
. "$(dirname "$0")/../player-parts.sh"
LIBASS_VERSION=0.17.5
SHADERC_VERSION=v2026.5
SPIRV_CROSS_VERSION=vulkan-sdk-1.4.370.0
# HarfBuzz stays a library of its own (Qt uses it too): the version MSYS2's Qt
# and FreeType were built with.
HARFBUZZ_VERSION=$(pacman -Q mingw-w64-ucrt-x86_64-harfbuzz | sed 's/.* //; s/-.*//')
# MSYS2 packages whose static libraries go into libmpv-2.dll or the player.
# collect-licenses.sh reads this list.
STATIC_PACKAGES="dav1d lcms2 uchardet zimg libdovi fribidi libunibreak libiconv"
STAMP="$PREFIX/.built-$FFMPEG_VERSION-$LIBPLACEBO_VERSION-$MPV_VERSION-$HARFBUZZ_VERSION-14"

if [ -f "$STAMP" ]; then
    echo "Using cached build in $PREFIX"
    exit 0
fi

# Sections let the last link drop single functions. Data stays together:
# GCC's thread-local data on Windows does not go with -fdata-sections.
export CFLAGS=-ffunction-sections CXXFLAGS=-ffunction-sections
CMAKE_WHERE=(-DCMAKE_INSTALL_PREFIX="$(cygpath -m "$PREFIX")" -DCMAKE_INSTALL_LIBDIR=lib)
mkdir -p "$PREFIX/lib/pkgconfig" "$PREFIX/include"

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
get harfbuzz "$HARFBUZZ_VERSION" harfbuzz/harfbuzz
CFLAGS='' CXXFLAGS='' meson_install --buildtype=release --default-library=shared \
    -Dauto_features=disabled -Dtests=disabled -Ddocs=disabled -Dutilities=disabled -Dfreetype=enabled
echo "::endgroup::"

echo "::group::libass $LIBASS_VERSION"
# Fonts through DirectWrite, as before: mpv asks it first on Windows, so
# Fontconfig (and expat) only came along.
get libass "$LIBASS_VERSION" libass/libass
meson_install --buildtype=release --default-library=static \
    -Dfontconfig=disabled -Ddirectwrite=enabled -Dasm=enabled -Dlibunibreak=enabled \
    -Dtest=disabled -Dcompare=disabled -Dprofile=disabled -Dfuzz=disabled -Dcheckasm=disabled
give_needs libass
echo "::endgroup::"

echo "::group::shaderc $SHADERC_VERSION"
# Turns mpv's shaders into SPIR-V. Without the HLSL reader (they are GLSL).
# Its parts at the revisions shaderc names.
get shaderc "$SHADERC_VERSION" google/shaderc
for part in glslang=KhronosGroup/glslang spirv-headers=KhronosGroup/SPIRV-Headers spirv-tools=KhronosGroup/SPIRV-Tools; do
    name=${part%%=*}
    git init -q "third_party/$name"
    git -C "third_party/$name" fetch -q --depth 1 "https://github.com/${part#*=}.git" \
        "$(sed -n "s/.*'${name//-/_}_revision': '\(.*\)'.*/\1/p" DEPS)"
    git -C "third_party/$name" checkout -q FETCH_HEAD
done
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel "${CMAKE_WHERE[@]}" \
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
get spirv-cross "$SPIRV_CROSS_VERSION" KhronosGroup/SPIRV-Cross
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel "${CMAKE_WHERE[@]}" \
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
build_sdl "${CMAKE_WHERE[@]}"
echo "::endgroup::"

echo "::group::FFmpeg $FFMPEG_VERSION"
get_ffmpeg
build_ffmpeg --extra-cflags="$CFLAGS" --enable-filter="$FFMPEG_FILTERS" --enable-d3d11va --enable-dxva2 --enable-w32threads --enable-schannel
echo "::endgroup::"

echo "::group::libplacebo $LIBPLACEBO_VERSION"
build_libplacebo -Dshaderc=enabled -Dd3d11=enabled -Dlibdovi=enabled
echo "::endgroup::"

echo "::group::mpv $MPV_VERSION"
# Direct3D 11 output (shaderc and spirv-cross, both Apache-2.0, turn mpv's
# shaders into Direct3D's): mpv's own video window (docs/NATIVE_VIDEO.md)
# presents through a DXGI flip-model swap chain, as VLC does. Its OpenGL
# output tore on a laptop running NVIDIA VSR on battery, where the NVIDIA
# card's frames reach a screen wired to the Intel chip (2026-12-07).
get mpv "$MPV_VERSION" mpv-player/mpv
# Our patches (see mpv-patches/README.md): a D3D11 hwdec for the OpenGL
# render API, which NVIDIA/Intel Video Super Resolution needs.
git apply --verbose "$PACKAGING"/windows/mpv-patches/*.patch
LDFLAGS=-Wl,--gc-sections build_mpv \
    -Dshaderc=enabled -Dspirv-cross=enabled \
    -Dvaapi=disabled -Dcuda-hwaccel=disabled -Dcuda-interop=disabled \
    -Degl-angle=disabled -Degl-angle-lib=disabled -Degl-angle-win32=disabled \
    -Dgl=enabled -Dgl-win32=enabled -Dd3d11=enabled -Dd3d-hwaccel=enabled -Dwasapi=enabled
echo "::endgroup::"

echo "libmpv-2.dll loads:"
objdump -p "$PREFIX/bin/libmpv-2.dll" | sed -n 's/.*DLL Name: //p' | tr '\n' ' '; echo
ls -l "$PREFIX"/bin/*.dll
touch "$STAMP"
