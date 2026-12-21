#!/usr/bin/env bash
# Uses the ICU that is part of macOS in place of the packaged copy.
#
# Qt sorts text, reads time zones and converts old encodings with ICU.
# Homebrew's ICU is over 30 MB, nearly all of it language data. macOS has ICU
# and its data built in (libicucore), with the same C functions but without
# the version at the end of each name ("ucol_open", not "ucol_open_78").
#
# This replaces libicuuc and libicui18n with small libraries of the same
# names, in which each function jumps to the macOS one. Only the functions
# the bundle uses are there; a name macOS does not have stops the build.
#
# Usage: use-macos-icu.sh <the .app>
set -euo pipefail

contents=$1/Contents
temp=$(mktemp -d)
{ find "$contents" -type f ! -name 'libicu*' -exec nm -um {} + 2>/dev/null || true; } \
    | sed -n 's/.*external \([^ ]*\) (from \(libicu[a-z0-9]*\)[^)]*)/\2 \1/p' | sort -u > "$temp/uses"
[ -s "$temp/uses" ] || {
    echo "Nothing in the bundle uses ICU: has Qt changed?" >&2
    find "$contents" -name 'libicu*' -o -name 'QtCore' >&2
    nm -um "$contents/Frameworks/QtCore.framework/Versions/A/QtCore" 2>&1 | grep -i '_u[a-z]*_' | head -5 >&2
    exit 1
}
if grep -vE '^libicu(uc|i18n) _[A-Za-z_]+_[0-9]+$' "$temp/uses"; then
    echo "These ICU symbols have no C function in macOS" >&2
    exit 1
fi
for library in "$contents"/Frameworks/libicu*.dylib; do
    name=$(basename "$library" | cut -d. -f1)
    functions=$(awk -v n="$name" '$1 == n {print $2}' "$temp/uses")
    if [ -z "$functions" ]; then
        rm -f "$library"
        echo "$name: dropped"
        continue
    fi
    for f in $functions; do
        plain=${f%_*}
        printf '%s\n' "    .globl $f" '    .p2align 2' "$f:" "    adrp x16, $plain@GOTPAGE" \
            "    ldr x16, [x16, $plain@GOTPAGEOFF]" '    br x16'
    done > "$temp/$name.s"
    versions=$(otool -L "$library" | sed -n 2p)
    clang -dynamiclib -arch arm64 -mmacosx-version-min="${MACOSX_DEPLOYMENT_TARGET:-13.0}" -o "$temp/$name.dylib" "$temp/$name.s" -licucore \
        -install_name "$(otool -D "$library" | tail -1)" \
        -compatibility_version "$(echo "$versions" | sed -E 's/.*compatibility version ([0-9.]+).*/\1/')" \
        -current_version "$(echo "$versions" | sed -E 's/.*current version ([0-9.]+).*/\1/')"
    mv "$temp/$name.dylib" "$library"
    echo "$name: $(echo "$functions" | wc -l | tr -d ' ') functions from macOS' ICU"
done
rm -r "$temp"
