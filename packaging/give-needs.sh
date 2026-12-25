#!/usr/bin/env bash
# Makes pkg-config give a static library's own needs to whoever links it. They
# are listed apart ("Requires.private", "Libs.private"), and only a fully
# static link reads those; libmpv is a shared library with FFmpeg and others
# inside it.
#
# Usage: give-needs.sh <file.pc>...
set -euo pipefail
for pc in "$@"; do
    awk '/^(Requires|Libs)(\.private)?:/ {
             key = $0; sub(/(\.private)?:.*/, "", key)
             list = $0; sub(/^[^:]*:/, "", list)
             if (key == "Requires" && all[key] ~ /[^ ]/ && list ~ /[^ ]/) all[key] = all[key] ","
             all[key] = all[key] list; next }
         { print }
         END { for (key in all) print key ":" all[key] }' "$pc" > "$pc.new"
    mv "$pc.new" "$pc"
done
