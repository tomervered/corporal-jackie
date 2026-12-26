#!/usr/bin/env bash
# Builds a test APK of Corporal Jackie for Android phones, tablets and
# Android TV, on Linux x86_64. Every step skips work that is already done, so
# a second run only rebuilds the app.
#
# Usage: [CJ_ANDROID_ABI=armeabi-v7a] packaging/android/build-apk.sh <work-dir> [keystore]
#
# CJ_ANDROID_ABI picks the processor: arm64-v8a (default: phones and newer
# TV boxes) or armeabi-v7a (32-bit: TV boxes such as the Xiaomi Mi Box S,
# whose Android runs only 32-bit apps even on a 64-bit chip). One APK holds
# one of them; both can be built into the same work dir.
#
# Needs: JDK 17+, cmake, ninja, meson, pkg-config, nasm, gperf, wget, python3 with
# pip (for aqtinstall), curl, zip, unzip, git.
#
# What it builds, and from where:
#   Android SDK + NDK r27c        dl.google.com (the NDK Qt 6.11 is built with)
#   Qt 6.11.3 for Android + host  download.qt.io, through aqtinstall
#   libmpv + FFmpeg               mpv-android's build scripts at a pinned commit,
#                                 with mpv-android.patch, to build LGPL only: FFmpeg without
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
MPV_COMMIT=af4a2cd74959d5f734f3d772dae7362c661cf740
BOOST=1.92.0
SQLITE=sqlite-amalgamation-3500400
SQLITE_URL=https://www.sqlite.org/2025/$SQLITE.zip
OPENSSL_COMMIT=b71f1470962019bd89534a2919f5925f93bc5779

ABI=${CJ_ANDROID_ABI:-arm64-v8a}
case $ABI in
    # Qt's folder, mpv-android's --arch, the NDK compiler's name, the APK's name
    arm64-v8a)   QT_ABI=android_arm64_v8a MPV_ARCH=arm64  CLANG=aarch64-linux-android28-clang     TAG=arm64 ;;
    armeabi-v7a) QT_ABI=android_armv7     MPV_ARCH=armv7l CLANG=armv7a-linux-androideabi28-clang TAG=armv7 ;;
    *) echo "unknown CJ_ANDROID_ABI: $ABI" >&2; exit 1 ;;
esac

SDK=$WORK/sdk
NDK=$SDK/ndk/$NDK_VERSION
QT=$WORK/qt/$QT_VERSION
PREFIX=$WORK/prefix-$TAG                  # libtorrent, SQLite
MPV_PREFIX=$WORK/mpv-android/buildscripts/prefix/$MPV_ARCH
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
if [ ! -d "$QT/$QT_ABI" ]; then
    step "Qt $QT_VERSION"
    python3 -m pip install -q aqtinstall
    [ -d "$QT/gcc_64" ] || aqt install-qt linux desktop "$QT_VERSION" linux_gcc_64 -O "$WORK/qt" -m qtimageformats qtshadertools
    aqt install-qt all_os android "$QT_VERSION" "$QT_ABI" -O "$WORK/qt" -m qtimageformats qtshadertools
    # The armv7 archive comes without the execute bit on its scripts.
    chmod +x "$QT/$QT_ABI/bin/"qt-cmake*
fi

# --- libmpv and FFmpeg (LGPL) ------------------------------------------------
export PACKAGING=$REPO/packaging
export FFMPEG_FILTERS=$(sed -n 's/^FFMPEG_FILTERS=//p' "$PACKAGING/player-parts.sh")
MPV_STAMP=$MPV_PREFIX/.built-$( (echo "$MPV_ANDROID_COMMIT $MPV_COMMIT $FFMPEG_FILTERS"; cat "$PACKAGING/android/"mpv-*.patch) | sha256sum | cut -c1-12)
if [ ! -f "$MPV_STAMP" ]; then
    step "libmpv and FFmpeg"
    # A CI cache brings back only what was built, not the scripts.
    [ -d "$WORK/mpv-android/.git" ] || { rm -rf "$WORK/mpv-android"; git clone https://github.com/mpv-android/mpv-android "$WORK/mpv-android"; }
    cd "$WORK/mpv-android"
    git checkout -q -f "$MPV_ANDROID_COMMIT"
    git clean -fdq
    # Our choices: LGPL, no Lua and curl, only the filters mpv can reach, and
    # FFmpeg inside libmpv.so, where the link drops what nothing calls (one
    # library to load at the start in place of seven). Only mpv's API and
    # FFmpeg's JNI hooks (src/targets/AndroidSupport.cpp) are seen from outside.
    git apply "$PACKAGING/android/mpv-android.patch"
    cd buildscripts
    IN_CI=1 WGET="wget -q" ./include/download-deps.sh
    # mpv-decoder-buffers.patch: mpv held on to frames that are the decoder's
    # own buffers. With few of them a jump or a picture setting froze the video.
    git -C deps/mpv checkout -q -f "$MPV_COMMIT"
    git -C deps/mpv apply "$PACKAGING/android/mpv-decoder-buffers.patch"
    mkdir -p sdk
    ln -sfn "$NDK" "sdk/android-ndk-$(. include/depinfo.sh; echo "$v_ndk")"
    ./buildall.sh --clean --arch "$MPV_ARCH" mpv
    grep -q 'FFMPEG_LICENSE "LGPL' "deps/ffmpeg/_build_$MPV_ARCH/config.h" || { echo "FFmpeg is not LGPL" >&2; exit 1; }
    touch "$MPV_STAMP"
fi

# --- libtorrent ----------------------------------------------------------------
step "libtorrent"
BOOST_DIR=$SRC/boost_${BOOST//./_}
[ -d "$BOOST_DIR" ] || curl -fsSL "https://archives.boost.io/release/$BOOST/source/$(basename "$BOOST_DIR").tar.bz2" | tar -xj -C "$SRC"
"$REPO/third_party/libtorrent/build.sh" "$PREFIX" \
    -DCMAKE_TOOLCHAIN_FILE="$NDK/build/cmake/android.toolchain.cmake" \
    -DANDROID_ABI="$ABI" -DANDROID_PLATFORM=android-28 \
    -DBoost_INCLUDE_DIR="$BOOST_DIR" -DCMAKE_FIND_ROOT_PATH="$BOOST_DIR" \
    -DCMAKE_DISABLE_FIND_PACKAGE_OpenSSL=ON

# --- SQLite --------------------------------------------------------------------
if [ ! -f "$PREFIX/lib/libsqlite3.a" ]; then
    step "SQLite"
    curl -fsSL -o "$SRC/sqlite.zip" "$SQLITE_URL"
    unzip -qo "$SRC/sqlite.zip" -d "$SRC"
    TC=$NDK/toolchains/llvm/prebuilt/linux-x86_64/bin
    "$TC/$CLANG" -O2 -fPIC -DSQLITE_THREADSAFE=1 -DSQLITE_DQS=0 \
        -c "$SRC/$SQLITE/sqlite3.c" -o "$SRC/sqlite3.o"
    "$TC/llvm-ar" rcs "$PREFIX/lib/libsqlite3.a" "$SRC/sqlite3.o"
    cp "$SRC/$SQLITE/sqlite3.h" "$SRC/$SQLITE/sqlite3ext.h" "$PREFIX/include/"
fi

# --- OpenSSL -------------------------------------------------------------------
if [ ! -f "$WORK/android_openssl/ssl_3/$ABI/libssl_3.so" ]; then
    step "OpenSSL"
    rm -rf "$WORK/android_openssl"
    git clone -q https://github.com/KDAB/android_openssl "$WORK/android_openssl"
    git -C "$WORK/android_openssl" checkout -q "$OPENSSL_COMMIT"
fi

# --- The app -------------------------------------------------------------------
step "Corporal Jackie"
export ANDROID_SDK_ROOT=$SDK ANDROID_NDK_ROOT=$NDK
export PKG_CONFIG_SYSROOT_DIR=$MPV_PREFIX PKG_CONFIG_LIBDIR=$MPV_PREFIX/lib/pkgconfig
"$QT/$QT_ABI/bin/qt-cmake" -S "$REPO" -B "$WORK/build-app-$TAG" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DQT_HOST_PATH="$QT/gcc_64" -DANDROID_SDK_ROOT="$SDK" -DANDROID_NDK_ROOT="$NDK" \
    -DCJ_BUILD_TESTS=OFF -DCJ_REQUIRE_PATCHED_LIBTORRENT=ON \
    -DLibtorrentRasterbar_DIR="$PREFIX/lib/cmake/LibtorrentRasterbar" \
    -DSQLite3_INCLUDE_DIR="$PREFIX/include" -DSQLite3_LIBRARY="$PREFIX/lib/libsqlite3.a" \
    -DBoost_INCLUDE_DIR="$BOOST_DIR" \
    -DCJ_ANDROID_OPENSSL_DIR="$WORK/android_openssl/ssl_3/$ABI"
cmake --build "$WORK/build-app-$TAG" --target apk

# --- Sign ----------------------------------------------------------------------
step "Signing"
BT=$SDK/build-tools/36.0.0
if [ ! -f "$KEYSTORE" ]; then
    keytool -genkeypair -keystore "$KEYSTORE" -storepass cjtest123 -keypass cjtest123 -alias cjtest \
        -keyalg RSA -keysize 2048 -validity 3650 -dname "CN=Corporal Jackie test build"
fi
VERSION=$(sed -n 's/^set(CJ_VERSION_LABEL *"\(.*\)")/\1/p' "$REPO/CMakeLists.txt")
OUT=$WORK/CorporalJackie-$VERSION-android-$TAG-test.apk
APK_IN=$WORK/build-app-$TAG/src/app/android-build/corporal-jackie.apk
APK_LIST=$(unzip -l "$APK_IN")   # not into grep -q: it stops early, and pipefail calls that an error
grep -q 'libplugins_platforms_qtforandroid' <<<"$APK_LIST" || { echo "the Android platform plugin is missing" >&2; exit 1; }
grep -q 'libplugins_imageformats_qjpeg' <<<"$APK_LIST" || { echo "the JPEG plugin is missing: posters would not load" >&2; exit 1; }
"$BT/zipalign" -f -p 4 "$APK_IN" "$WORK/aligned.apk"
"$BT/apksigner" sign --ks "$KEYSTORE" --ks-pass pass:cjtest123 --ks-key-alias cjtest --out "$OUT" "$WORK/aligned.apk"
rm -f "$WORK/aligned.apk"
echo "Built $OUT"
