#!/usr/bin/env bash
# Builds a test APK of Corporal Jackie for Android phones, tablets and
# Android TV (arm64-v8a only), on Linux x86_64. Every step skips work that is
# already done, so a second run only rebuilds the app.
#
# Usage: packaging/android/build-apk.sh <work-dir> [keystore]
#
# Needs: JDK 17+, cmake, ninja, meson, pkg-config, nasm, gperf, wget, python3 with
# pip (for aqtinstall), curl, zip, unzip, git.
#
# What it builds, and from where:
#   Android SDK + NDK r27c        dl.google.com (the NDK Qt 6.11 is built with)
#   Qt 6.11.3 for Android + host  download.qt.io, through aqtinstall
#   libmpv + FFmpeg               mpv-android's build scripts at a pinned commit,
#                                 changed to build LGPL only: FFmpeg without
#                                 --enable-gpl, mpv with -Dgpl=false, no Lua
#                                 and no libcurl (the app uses neither)
#   libtorrent 2.1.2              with our patch (third_party/libtorrent),
#                                 static, no OpenSSL (built-in SHA-1/RC4)
#   SQLite                        the amalgamation, static
#   OpenSSL 3                     KDAB's android_openssl at a pinned commit
#                                 (prebuilt libssl_3.so / libcrypto_3.so):
#                                 Qt needs it for https on Android
#
# Without a keystore the APK is signed with a throwaway key made in
# <work-dir>; an update then only installs over a build signed with that same key.
set -euo pipefail

WORK=$(mkdir -p "$1" && cd "$1" && pwd)
KEYSTORE=${2:-$WORK/test-signing-key.jks}
REPO=$(cd "$(dirname "$0")/../.." && pwd)

QT_VERSION=6.11.3
NDK_VERSION=27.2.12479018
SDK_TOOLS=commandlinetools-linux-9862592_latest.zip
MPV_ANDROID_COMMIT=2353421a51399e751780e90ef594dd72f781ef26
BOOST=1.92.0
SQLITE=sqlite-amalgamation-3500400
SQLITE_URL=https://www.sqlite.org/2025/$SQLITE.zip
LT_VERSION=2.1.2
LT_SHA256=3362546d9cd71b9e49ee6cac7d3f1f914ce9cdb217c86b63d5b22cbed0334dbc
OPENSSL_COMMIT=b71f1470962019bd89534a2919f5925f93bc5779

SDK=$WORK/sdk
NDK=$SDK/ndk/$NDK_VERSION
QT=$WORK/qt/$QT_VERSION
PREFIX=$WORK/prefix                       # libtorrent, SQLite
MPV_PREFIX=$WORK/mpv-android/buildscripts/prefix/arm64
SRC=$WORK/src
mkdir -p "$SRC" "$PREFIX/lib" "$PREFIX/include"

step() { printf '\n== %s\n' "$*"; }

# --- Android SDK and NDK -----------------------------------------------------
if [ ! -d "$NDK" ]; then
    step "Android SDK and NDK"
    curl -fsSL -o "$WORK/cmdline.zip" "https://dl.google.com/android/repository/$SDK_TOOLS"
    mkdir -p "$SDK/cmdline-tools"
    unzip -qo "$WORK/cmdline.zip" -d "$SDK/cmdline-tools"
    rm -rf "$SDK/cmdline-tools/latest"
    mv "$SDK/cmdline-tools/cmdline-tools" "$SDK/cmdline-tools/latest"
    yes | "$SDK/cmdline-tools/latest/bin/sdkmanager" --sdk_root="$SDK" --licenses >/dev/null || true
    "$SDK/cmdline-tools/latest/bin/sdkmanager" --sdk_root="$SDK" \
        "platform-tools" "platforms;android-36" "build-tools;36.0.0" "ndk;$NDK_VERSION"
fi

# --- Qt ------------------------------------------------------------------------
if [ ! -d "$QT/android_arm64_v8a" ]; then
    step "Qt $QT_VERSION"
    python3 -m pip install -q aqtinstall
    aqt install-qt linux desktop "$QT_VERSION" linux_gcc_64 -O "$WORK/qt" -m qtimageformats qtshadertools
    aqt install-qt all_os android "$QT_VERSION" android_arm64_v8a -O "$WORK/qt" -m qtimageformats qtshadertools
fi

# --- libmpv and FFmpeg (LGPL) ------------------------------------------------
# A changed packaging/ffmpeg-formats.txt rebuilds FFmpeg (the cache key is this file).
FORMATS_ID=$(sha1sum "$REPO/packaging/ffmpeg-formats.txt" | cut -c1-8)
if [ ! -f "$MPV_PREFIX/lib/libmpv.so" ] || [ ! -f "$MPV_PREFIX/.formats-$FORMATS_ID" ]; then
    step "libmpv and FFmpeg"
    # A cache holds only the built prefix, not the sources: start clean.
    if [ ! -d "$WORK/mpv-android/.git" ]; then
        rm -rf "$WORK/mpv-android"
        git clone https://github.com/mpv-android/mpv-android "$WORK/mpv-android"
    fi
    git -C "$WORK/mpv-android" checkout -q -f "$MPV_ANDROID_COMMIT"   # -f: without an earlier run's changes
    cd "$WORK/mpv-android/buildscripts"
    sed -i 's/^dep_mpv=.*/dep_mpv=(ffmpeg libass libplacebo)/' include/depinfo.sh
    sed -i 's/--enable-{gpl,version3}/--enable-version3/' scripts/ffmpeg.sh
    # Only the filters mpv can reach in this app (as in
    # packaging/windows/build-mpv.sh): FFmpeg adds format, scale and resample
    # filters to a graph by itself, deinterlacing uses yadif or bwdif.
    sed -i 's/--disable-{muxers,encoders,devices}/--disable-{muxers,encoders,devices,filters} --enable-filter=format,aformat,scale,aresample,null,anull,yadif,bwdif/' scripts/ffmpeg.sh
    grep -q -- '--enable-filter=format' scripts/ffmpeg.sh || { echo "mpv-android's ffmpeg.sh changed: the filter list was not applied" >&2; exit 1; }
    # The decoders and demuxers in packaging/ffmpeg-formats.txt, as on the desktop.
    bash "$REPO/packaging/ffmpeg-formats.sh" | python3 -c '
import sys
p = "scripts/ffmpeg.sh"
s = open(p).read()
anchor = "--enable-filter=format,aformat,scale,aresample,null,anull,yadif,bwdif\n"
assert anchor in s, "ffmpeg.sh filter line not found"
lines = "".join("\t\x27%s\x27\n" % o for o in sys.stdin.read().split())
open(p, "w").write(s.replace(anchor, anchor + lines, 1))
'
    grep -q -- "--enable-demuxer=matroska" scripts/ffmpeg.sh || { echo "the format list was not applied to ffmpeg.sh" >&2; exit 1; }
    sed -i 's/-D{lua,libcurl}=enabled/-Dlua=disabled -Dlibcurl=disabled -Dgpl=false/' scripts/mpv.sh
    python3 - <<'EOF'
import re
p = 'include/download-deps.sh'
s = open(p).read()
for name in ('lua', 'curl'):
    s = re.sub(r'# %s\nif \[ ! -d %s \]; then.*?\nfi\n' % (name, name), '', s, flags=re.S)
open(p, 'w').write(s)
EOF
    # FFmpeg goes inside libmpv.so, where the link drops what nothing calls:
    # one library to load at the start in place of seven. Only mpv's API and
    # FFmpeg's JNI hooks (src/targets/AndroidSupport.cpp) are seen from outside.
    echo '{ global: mpv_*; av_jni_set_*; local: *; };' > libmpv.map
    REPO=$REPO python3 - <<'EOF'
import os
def change(path, old, new):
    s = open(path).read()
    assert s.count(old) == 1, path + ' changed: ' + old
    open(path, 'w').write(s.replace(old, new))
change('scripts/ffmpeg.sh', '--disable-static --enable-shared', '--enable-static --disable-shared --enable-pic --ar=llvm-ar --ranlib=llvm-ranlib')
change('buildall.sh', '\texport AR=', '\texport CFLAGS="-O2 -ffunction-sections -fdata-sections"\n\texport CXXFLAGS="$CFLAGS"\n\texport AR=')
change('scripts/mpv.sh', 'meson setup ', os.environ['REPO'] + '/packaging/give-needs.sh "$prefix_dir"/lib/pkgconfig/lib{av,sw}*.pc\nmeson setup ')
change('scripts/mpv.sh', '\t--default-library shared \\\n', '\t--default-library shared \\\n'
       '\t-Dc_link_args="$LDFLAGS -Wl,--gc-sections -Wl,--version-script=$PWD/../../libmpv.map" \\\n')
EOF
    IN_CI=1 WGET="wget -q" ./include/download-deps.sh
    mkdir -p sdk
    ln -sfn "$NDK" "sdk/android-ndk-$(. include/depinfo.sh; echo "$v_ndk")"
    ./buildall.sh --arch arm64 mpv
    grep -q 'FFMPEG_LICENSE "LGPL' deps/ffmpeg/_build_arm64/config.h || { echo "FFmpeg is not LGPL" >&2; exit 1; }
    touch "$MPV_PREFIX/.formats-$FORMATS_ID"
fi

# --- libtorrent ----------------------------------------------------------------
PATCH_HASH=$(cat "$REPO"/third_party/libtorrent/0*.patch | sha256sum | cut -c1-12)
LT_STAMP=$PREFIX/share/corporal-jackie/libtorrent-$LT_VERSION-$PATCH_HASH-3
if [ ! -f "$LT_STAMP" ]; then
    step "libtorrent $LT_VERSION"
    [ -d "$SRC/boost_${BOOST//./_}" ] || curl -fsSL "https://archives.boost.io/release/$BOOST/source/boost_${BOOST//./_}.tar.bz2" | tar -xj -C "$SRC"
    curl -fsSL -o "$SRC/lt.tar.gz" "https://github.com/arvidn/libtorrent/releases/download/v$LT_VERSION/libtorrent-rasterbar-$LT_VERSION.tar.gz"
    echo "$LT_SHA256  $SRC/lt.tar.gz" | sha256sum -c -
    rm -rf "$SRC/libtorrent-rasterbar-$LT_VERSION"
    tar -xzf "$SRC/lt.tar.gz" -C "$SRC"
    cd "$SRC/libtorrent-rasterbar-$LT_VERSION"
    for p in "$REPO"/third_party/libtorrent/0*.patch; do git apply --ignore-whitespace "$p"; done
    cmake -S . -B build-android -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
        -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-28 \
        -DCMAKE_INSTALL_PREFIX="$PREFIX" -DCMAKE_INSTALL_LIBDIR=lib \
        -DBUILD_SHARED_LIBS=OFF -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
        "-DCMAKE_CXX_FLAGS_RELEASE=-Os -DNDEBUG" \
        -Dwebtorrent=OFF -Dlogging=OFF -Di2p=OFF -Dbuild_tests=OFF -Dbuild_examples=OFF -Dbuild_tools=OFF -Dpython-bindings=OFF \
        -DBoost_INCLUDE_DIR="$SRC/boost_${BOOST//./_}" -DCMAKE_FIND_ROOT_PATH="$SRC/boost_${BOOST//./_}" \
        -DCMAKE_DISABLE_FIND_PACKAGE_OpenSSL=ON
    cmake --build build-android
    cmake --install build-android
    mkdir -p "$PREFIX/share/corporal-jackie"
    cp COPYING "$PREFIX/share/corporal-jackie/libtorrent-COPYING"
    echo "libtorrent $LT_VERSION with $(cd "$REPO/third_party/libtorrent" && ls 0*.patch)" > "$LT_STAMP"
fi

# --- SQLite --------------------------------------------------------------------
if [ ! -f "$PREFIX/lib/libsqlite3.a" ]; then
    step "SQLite"
    curl -fsSL -o "$SRC/sqlite.zip" "$SQLITE_URL"
    unzip -qo "$SRC/sqlite.zip" -d "$SRC"
    TC=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin
    "$TC/aarch64-linux-android28-clang" -O2 -fPIC -DSQLITE_THREADSAFE=1 -DSQLITE_DQS=0 \
        -c "$SRC/$SQLITE/sqlite3.c" -o "$SRC/sqlite3.o"
    "$TC/llvm-ar" rcs "$PREFIX/lib/libsqlite3.a" "$SRC/sqlite3.o"
    cp "$SRC/$SQLITE/sqlite3.h" "$SRC/$SQLITE/sqlite3ext.h" "$PREFIX/include/"
fi

# --- OpenSSL -------------------------------------------------------------------
if [ ! -f "$WORK/android_openssl/ssl_3/arm64-v8a/libssl_3.so" ]; then
    step "OpenSSL"
    rm -rf "$WORK/android_openssl"
    git clone -q https://github.com/KDAB/android_openssl "$WORK/android_openssl"
    git -C "$WORK/android_openssl" checkout -q "$OPENSSL_COMMIT"
fi

# --- The app -------------------------------------------------------------------
step "Corporal Jackie"
export ANDROID_SDK_ROOT=$SDK ANDROID_NDK_ROOT=$NDK
export PKG_CONFIG_SYSROOT_DIR=$MPV_PREFIX PKG_CONFIG_LIBDIR=$MPV_PREFIX/lib/pkgconfig
"$QT/android_arm64_v8a/bin/qt-cmake" -S "$REPO" -B "$WORK/build-app" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DQT_HOST_PATH="$QT/gcc_64" -DANDROID_SDK_ROOT="$SDK" -DANDROID_NDK_ROOT="$NDK" \
    -DCJ_BUILD_TESTS=OFF -DCJ_REQUIRE_PATCHED_LIBTORRENT=ON \
    -DLibtorrentRasterbar_DIR="$PREFIX/lib/cmake/LibtorrentRasterbar" \
    -DSQLite3_INCLUDE_DIR="$PREFIX/include" -DSQLite3_LIBRARY="$PREFIX/lib/libsqlite3.a" \
    -DBoost_INCLUDE_DIR="$SRC/boost_${BOOST//./_}" \
    -DCJ_ANDROID_OPENSSL_DIR="$WORK/android_openssl/ssl_3/arm64-v8a"
cmake --build "$WORK/build-app" --target apk

# --- Sign ----------------------------------------------------------------------
step "Signing"
BT=$SDK/build-tools/36.0.0
if [ ! -f "$KEYSTORE" ]; then
    keytool -genkeypair -keystore "$KEYSTORE" -storepass cjtest123 -keypass cjtest123 -alias cjtest \
        -keyalg RSA -keysize 2048 -validity 3650 -dname "CN=Corporal Jackie test build"
fi
VERSION=$(sed -n 's/^set(CJ_VERSION_LABEL *"\(.*\)")/\1/p' "$REPO/CMakeLists.txt")
OUT=$WORK/CorporalJackie-$VERSION-android-arm64-test.apk
# Plugins Qt deploys that the app never loads: QML debugging,
# image formats posters never use and the off-screen platform. Each is loaded
# by name only when asked for, and nothing asks (the desktop packages drop the
# same ones). The Qt libraries themselves stay: Qt's loader starts them all.
APK_IN=$WORK/build-app/src/app/android-build/corporal-jackie.apk
zip -q -d "$APK_IN" \
    'lib/arm64-v8a/libplugins_qmltooling_*' \
    'lib/arm64-v8a/libplugins_imageformats_qtiff_*' 'lib/arm64-v8a/libplugins_imageformats_qicns_*' \
    'lib/arm64-v8a/libplugins_imageformats_qtga_*' 'lib/arm64-v8a/libplugins_imageformats_qwbmp_*' \
    'lib/arm64-v8a/libplugins_imageformats_qpdf_*' 'lib/arm64-v8a/libplugins_imageformats_qmacheif_*' \
    'lib/arm64-v8a/libplugins_platforms_qoffscreen_*' || [ $? -eq 12 ]   # 12: none of them was there
APK_LIST=$(unzip -l "$APK_IN")   # not into grep -q: it stops early, and pipefail calls that an error
grep -q 'libplugins_platforms_qtforandroid' <<<"$APK_LIST" || { echo "the Android platform plugin is missing" >&2; exit 1; }
grep -q 'libplugins_imageformats_qjpeg' <<<"$APK_LIST" || { echo "the JPEG plugin is missing: posters would not load" >&2; exit 1; }
"$BT/zipalign" -f -p 4 "$APK_IN" "$WORK/aligned.apk"
"$BT/apksigner" sign --ks "$KEYSTORE" --ks-pass pass:cjtest123 --ks-key-alias cjtest --out "$OUT" "$WORK/aligned.apk"
rm -f "$WORK/aligned.apk"
echo "Built $OUT"
