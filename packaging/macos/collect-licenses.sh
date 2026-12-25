#!/usr/bin/env bash
# Adds the app's license, the third-party notices, every bundled library's
# license files, SOURCE.txt and the privacy and copyright documents to the
# macOS package, all in its "Legal & Privacy" folder next to the app.
# Runs after macdeployqt.
#
# Usage: collect-licenses.sh <dist> <libtorrent-prefix> <mpv-prefix>
#   <dist>              the folder that holds CorporalJackie.app
#   <libtorrent-prefix> where third_party/libtorrent/build.sh installed libtorrent
#   <mpv-prefix>        where build-mpv.sh installed the playback libraries
set -euo pipefail

DIST=$1
TORRENT=$2
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
# The legal texts go in one folder, beside the app.
LEGAL="$DIST/Legal & Privacy"
LIC="$LEGAL/licenses"
BREW=$(brew --prefix)
REPO_URL="${GITHUB_SERVER_URL:-https://github.com}/${GITHUB_REPOSITORY:-tomervered/corporal-jackie}"
COMMIT="${GITHUB_SHA:-$(git -C "$ROOT" rev-parse HEAD)}"

rm -rf "$LEGAL" && mkdir -p "$LIC"
cp "$ROOT/LICENSE" "$LEGAL/LICENSE.txt"
cp "$ROOT/packaging/THIRD_PARTY_NOTICES.txt" "$LEGAL/THIRD_PARTY_NOTICES.txt"
# What the app sends and keeps, for the person who installs it.
cp "$ROOT/docs/PRIVACY.md" "$LEGAL/PRIVACY.md"
for doc in COPYRIGHT_POLICY THIRD_PARTY_CONTENT COPYRIGHT_COMPLAINTS; do
    cp "$ROOT/docs/$doc.md" "$LEGAL/$doc.md"
done

# Resolve Qt's umbrella symlinks to the packages that supplied the files.
# The custom mpv, FFmpeg and libplacebo builds are credited separately below.
formulae=$(python3 "$HERE/bundled-formulae.py" "$DIST/CorporalJackie.app/Contents" \
    "$(brew --cellar)" "$3/lib")

# libtorrent is linked into the app (static), patched by us.
LIBTORRENT_VERSION=v$(sed -n 's/^VERSION=//p' "$ROOT/third_party/libtorrent/build.sh")
mkdir -p "$LIC/libtorrent"
cp "$TORRENT/share/corporal-jackie/libtorrent-COPYING" "$LIC/libtorrent/COPYING"
cp "$TORRENT"/share/corporal-jackie/0*.patch "$LIC/libtorrent/"

# mpv, FFmpeg and libplacebo are built by packaging/macos/build-mpv.sh, not
# Homebrew: license files from their sources at the same tags.
version() { sed -n "s/^$1=//p" "$HERE/build-mpv.sh" "$HERE/../player-parts.sh"; }
FFMPEG_VERSION=$(version FFMPEG_VERSION)
LIBPLACEBO_VERSION=$(version LIBPLACEBO_VERSION)
MPV_VERSION=$(version MPV_VERSION)
fetch() {  # fetch <folder> <github owner/repo> <tag> <file>...
    local dir="$LIC/$1" repo=$2 tag=$3
    shift 3
    mkdir -p "$dir"
    for f in "$@"; do
        local url="https://raw.githubusercontent.com/$repo/$tag/$f"
        curl -fsSL --retry 3 -o "$dir/$f" "$url" || { echo "Could not fetch $url" >&2; exit 1; }
    done
}
fetch ffmpeg FFmpeg/FFmpeg "$FFMPEG_VERSION" LICENSE.md COPYING.LGPLv2.1
fetch libplacebo haasn/libplacebo "$LIBPLACEBO_VERSION" LICENSE
fetch mpv mpv-player/mpv "$MPV_VERSION" Copyright LICENSE.LGPL
SDL_VERSION=$(version SDL_VERSION)
fetch sdl3 libsdl-org/SDL "$SDL_VERSION" LICENSE.txt

missing=""
for f in $formulae; do
    keg="$BREW/opt/$f"
    found=$(find -L "$keg" -maxdepth 1 -type f \( -iname 'LICEN[CS]E*' -o -iname 'COPYING*' \
        -o -iname 'COPYRIGHT*' -o -iname 'NOTICE*' -o -iname 'Copyright' \) 2>/dev/null || true)
    if [ -d "$keg/share/licenses" ]; then
        found="$found $(find -L "$keg/share/licenses" -type f)"
    fi
    if [ -z "${found//[[:space:]]/}" ]; then
        # A few packages ship no license file; packaging/licenses has them.
        fallback="$ROOT/packaging/licenses/$f"
        case $f in qt*) fallback="$ROOT/packaging/licenses/qt" ;; esac
        if [ -d "$fallback" ]; then
            mkdir -p "$LIC/$f" && cp "$fallback"/* "$LIC/$f/"
        else
            missing="$missing $f"
        fi
        continue
    fi
    mkdir -p "$LIC/$f"
    for file in $found; do cp "$file" "$LIC/$f/"; done
done

{
    echo "Where to get the source code of this package"
    echo
    echo "Corporal Jackie (GPL-3.0-or-later), the exact source of this build:"
    echo "  $REPO_URL/tree/$COMMIT"
    echo
    echo "libtorrent $LIBTORRENT_VERSION (BSD-3-Clause), linked into the app, with one patch of ours:"
    echo "  https://github.com/arvidn/libtorrent/tree/$LIBTORRENT_VERSION"
    echo "  $REPO_URL/tree/$COMMIT/third_party/libtorrent (build script and patch)"
    echo
    echo "mpv $MPV_VERSION, FFmpeg $FFMPEG_VERSION and libplacebo $LIBPLACEBO_VERSION (LGPL-2.1-or-later), built by us:"
    echo "  https://github.com/mpv-player/mpv/tree/$MPV_VERSION"
    echo "  https://github.com/FFmpeg/FFmpeg/tree/$FFMPEG_VERSION"
    echo "  https://github.com/haasn/libplacebo/tree/$LIBPLACEBO_VERSION"
    echo "  $REPO_URL/tree/$COMMIT/packaging (macos/build-mpv.sh builds them, with one security fix to FFmpeg)"
    echo
    echo "SDL $SDL_VERSION (zlib License), its gamepad part, linked into the app:"
    echo "  https://github.com/libsdl-org/SDL/tree/$SDL_VERSION"
    echo
    echo "Unmodified Homebrew packages. Each formula page links the upstream"
    echo "source archive for its version: https://formulae.brew.sh/formula/<name>"
    for f in $formulae; do
        echo "  $(brew list --versions "$f")"
    done
    echo
    echo "If any of these links stops working, open an issue at $REPO_URL/issues"
    echo "and we will send you the source code for this build."
} > "$LEGAL/SOURCE.txt"

echo "License folders: $(ls "$LIC" | wc -l)"
ls "$LIC" | tr '\n' ' '; echo
if [ -n "$missing" ]; then
    echo "::error::No license files found for these formulae:$missing"
    exit 1
fi
