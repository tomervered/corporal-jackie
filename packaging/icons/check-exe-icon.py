"""Fails unless each .exe has the app icon built in.

    check-exe-icon.py <icon.ico> <exe>...

A Windows icon resource keeps each image of the .ico byte for byte (only the
.ico's directory is rebuilt), so the largest image is looked for in the .exe.
The CI's Windows package step runs this on the launcher and on the app.
"""
import struct
import sys


def largest_image(ico_path):
    data = open(ico_path, "rb").read()
    _, kind, count = struct.unpack_from("<HHH", data, 0)
    if kind != 1 or count == 0:
        sys.exit(f"{ico_path} is not an icon file")
    best = None
    for i in range(count):
        size, offset = struct.unpack_from("<II", data, 6 + i * 16 + 8)
        if best is None or size > best[0]:
            best = (size, offset)
    size, offset = best
    return data[offset:offset + size]


def main():
    if len(sys.argv) < 3:
        sys.exit(__doc__)
    image = largest_image(sys.argv[1])
    missing = [exe for exe in sys.argv[2:] if image not in open(exe, "rb").read()]
    for exe in missing:
        print(f"{exe} does not carry the app icon")
    sys.exit(1 if missing else 0)


if __name__ == "__main__":
    main()
