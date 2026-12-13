#!/usr/bin/env bash
# Pictures of the window at every size the interface is checked at
# (docs/GUI_SCALING.md): the 11 desktop and TV sizes of tst_ui's
# interfaceFollowsTheWindow, a phone upright and sideways, and an Android TV.
# Usage: tests/gallery/all-sizes.sh <build dir> <out dir> [pad]
#   pad: 1 to show a connected gamepad's button hints
set -euo pipefail
build=$1; out=$2; pad=${3:-0}
mkdir -p "$out"
# name width height interface-size display-scaling layout
while read -r name w h setting factor layout; do
  [ -z "$name" ] && continue
  echo "== $name"
  QT_QPA_PLATFORM=offscreen CJ_NO_GAMEPAD=1 CJ_GALLERY_PAD=$pad QT_SCALE_FACTOR=$factor \
  CJ_GALLERY_OUT="$out" CJ_GALLERY_SIZE="$name,$w,$h,$setting" CJ_GALLERY_LAYOUT=$layout \
    "$build/tests/gallery/ui_gallery" > "$out/$name.log" 2>&1 || { echo "failed: $name"; tail -5 "$out/$name.log"; }
done <<'SIZES'
10in 853 454 auto 1.5 desktop
11in 1366 689 auto 1 desktop
13in 1280 721 auto 1.5 desktop
14in 1280 641 auto 1.5 desktop
15in 1536 785 auto 1.25 desktop
24in 1920 1001 auto 1 desktop
27in 2560 1361 auto 1 desktop
32in 3840 2081 auto 1 desktop
tv-4k-at-300pc 1280 641 tv 3 desktop
tv-1080p 1920 1001 tv 1 desktop
tv-4k-at-150pc 2560 1361 tv 1.5 desktop
android-tv-1080p 960 540 auto 2 tv
phone-portrait 412 915 auto 2.625 phone
phone-landscape 915 412 auto 2.625 phone
SIZES
