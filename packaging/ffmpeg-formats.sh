# Prints the FFmpeg configure options for packaging/ffmpeg-formats.txt, one
# per line: --disable-decoders --enable-decoder=a,b,... and the same for
# demuxers. Read by packaging/{windows,macos}/build-mpv.sh and
# packaging/android/build-apk.sh.
list="$(dirname "${BASH_SOURCE[0]}")/ffmpeg-formats.txt"
for kind in decoder demuxer; do
    names=$(sed -n "s/^$kind //p" "$list" | tr -s ' \n' ',' | sed 's/,$//')
    [ -n "$names" ] || { echo "ffmpeg-formats.txt has no ${kind}s" >&2; exit 1; }
    echo "--disable-${kind}s"
    echo "--enable-$kind=$names"
done
