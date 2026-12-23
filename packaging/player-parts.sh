# What the Windows and macOS builds of libmpv share: the versions, the
# choices that make the player's features, and the steps that are the same.
# Read by packaging/windows/build-mpv.sh and packaging/macos/build-mpv.sh,
# after they set PREFIX. Raise the last number of both scripts' STAMP when
# something here changes.

FFMPEG_VERSION=n7.1.5
LIBPLACEBO_VERSION=v7.349.0
MPV_VERSION=v0.41.0
SDL_VERSION=release-3.4.22

# Playback only: every decoder, demuxer and parser, the image encoders
# screenshots use, and nothing for encoding video. LGPL: no --enable-gpl and
# no --enable-version3. FFmpeg, libplacebo and mpv's other libraries go inside
# libmpv, where the link drops what nothing calls.
#
# Filters: only the ones mpv can reach in this app. FFmpeg adds format,
# scale and resample filters to a filter graph by itself when formats differ;
# deinterlacing (mpv's "d" key) uses yadif or bwdif. The app sets no other
# filter (MpvPlayer's only "vf" is mpv's own d3d11vpp, on Windows), so the
# 400-odd others were never loaded (avfilter 4.0 MB -> under 1 MB).
FFMPEG_FILTERS=format,aformat,scale,aresample,null,anull,yadif,bwdif
FFMPEG_OPTIONS=(
    --disable-shared --enable-static
    --disable-programs --disable-doc --disable-debug
    --disable-avdevice --disable-postproc
    --disable-encoders --enable-encoder=png,mjpeg,bmp
    --disable-muxers --disable-filters
    --disable-autodetect --enable-zlib --enable-libdav1d
)
LIBPLACEBO_OPTIONS=(
    --buildtype=release --default-library=static
    -Dvulkan=disabled -Dglslang=disabled -Dopengl=enabled -Dlcms=enabled
    -Ddemos=false -Dtests=false
)
MPV_OPTIONS=(
    --buildtype=release
    -Dlibmpv=true -Dcplayer=false -Dtests=false -Dgpl=false
    -Dlua=disabled -Djavascript=disabled -Dlibarchive=disabled
    -Drubberband=disabled -Dlibbluray=disabled -Ddvdnav=disabled -Dcdda=disabled
    -Dvulkan=disabled -Dopenal=disabled -Dlibavdevice=disabled -Djpeg=disabled -Dvapoursynth=disabled
    -Dsdl2-audio=disabled -Dsdl2-video=disabled -Dsdl2-gamepad=disabled
    -Dlcms2=enabled -Duchardet=enabled -Dzimg=enabled -Diconv=enabled
)

SRC=$(mktemp -d)
PACKAGING=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)
export PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig:${PKG_CONFIG_PATH:-}"
export PATH="$PREFIX/bin:$PATH"

# get <folder> <version> <GitHub project> [git option...]: its source, and into it.
get() {
    local folder=$SRC/$1 version=$2 project=$3
    shift 3
    git clone --depth 1 --branch "$version" "$@" "https://github.com/$project.git" "$folder"
    cd "$folder"
}

give_needs() { local pc; for pc in "$@"; do bash "$PACKAGING/give-needs.sh" "$PREFIX/lib/pkgconfig/$pc.pc"; done; }

get_ffmpeg() {
    get ffmpeg "$FFMPEG_VERSION" FFmpeg/FFmpeg
    # CVE-2026-70628: the DVB subtitle parser checks the room left in its
    # 64 KiB buffer with a sum that can overflow, so a crafted subtitle
    # stream in a torrent writes past the buffer. FFmpeg fixed it upstream
    # after n7.1.5 with this one line (subtract instead of add). Remove it when
    # FFMPEG_VERSION moves past the fix: git apply stops the build then.
    git apply "$PACKAGING/ffmpeg-dvbsub-overflow.patch"
}

# build_ffmpeg [configure option...]
build_ffmpeg() {
    ./configure --prefix="$PREFIX" "${FFMPEG_OPTIONS[@]}" "$@"
    make -j"$(getconf _NPROCESSORS_ONLN)"
    make install
    grep -q '^#define CONFIG_GPL 0$' config.h && grep -q '^#define CONFIG_VERSION3 0$' config.h \
        || { echo "FFmpeg was configured as GPL; the package must be LGPL" >&2; exit 1; }
    give_needs libavcodec libavfilter libavformat libavutil libswresample libswscale
}

# meson_install [meson option...]: builds the folder it is called in.
meson_install() {
    meson setup build --prefix="$PREFIX" "$@"
    meson compile -C build
    meson install -C build
}

# build_libplacebo [meson option...]
build_libplacebo() {
    get libplacebo "$LIBPLACEBO_VERSION" haasn/libplacebo --recurse-submodules --shallow-submodules
    meson_install "${LIBPLACEBO_OPTIONS[@]}" "$@"
    give_needs libplacebo
}

# build_mpv [meson option...]: in mpv's folder.
build_mpv() {
    meson_install "${MPV_OPTIONS[@]}" "$@"
    # LGPL mode leaves HAVE_GPL at 0 in mpv's generated config.
    grep -q '^#define HAVE_GPL 0$' build/config.h \
        || { echo "mpv was built as GPL; the package must be LGPL" >&2; exit 1; }
}

# build_sdl [cmake option...]: gamepads only (docs/CONTROLLERS.md), inside the
# player. SDL's sound, video, drawing, cameras and dialogs are left out.
build_sdl() {
    get sdl "$SDL_VERSION" libsdl-org/SDL
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=MinSizeRel \
        -DSDL_SHARED=OFF -DSDL_STATIC=ON -DSDL_TEST_LIBRARY=OFF \
        -DSDL_AUDIO=OFF -DSDL_VIDEO=OFF -DSDL_GPU=OFF -DSDL_RENDER=OFF -DSDL_CAMERA=OFF \
        -DSDL_HAPTIC=OFF -DSDL_SENSOR=OFF -DSDL_DIALOG=OFF -DSDL_TRAY=OFF "$@"
    cmake --build build
    cmake --install build
}
