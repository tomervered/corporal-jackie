#!/usr/bin/env python3
"""Makes every app icon from logo-1024.png (run from the repository root):
the side bar logo and window icon (src/ui/images, 256 px), the Windows .exe
icon (corporal-jackie.ico), the macOS app icon (corporal-jackie.icns), the
Android launcher icons (packaging/android/res/mipmap-*) and the logo half of
the Android TV banner (its text half is kept as it is). Needs Pillow."""
from PIL import Image

master = Image.open("packaging/icons/logo-1024.png").convert("RGBA")
master.save("packaging/icons/corporal-jackie.ico",
            sizes=[(n, n) for n in (16, 20, 24, 32, 40, 48, 64, 128, 256)])
master.save("packaging/icons/corporal-jackie.icns")
small = master.resize((256, 256), Image.LANCZOS)
for name in ("logo.png", "app-icon.png"):
    small.save("src/ui/images/" + name, optimize=True)

android = "packaging/android/res/"
for density, size in (("mdpi", 48), ("hdpi", 72), ("xhdpi", 96), ("xxhdpi", 144), ("xxxhdpi", 192)):
    master.resize((size, size), Image.LANCZOS).save(android + "mipmap-" + density + "/ic_launcher.png", optimize=True)

# Android TV banner, 320 x 180: the logo at 120 px, 18 px from the left and
# 30 px from the top, on the app's background; the name to its right stays.
banner = Image.open(android + "drawable-xhdpi/banner.png").convert("RGB")
banner.paste((24, 26, 20), (0, 0, 145, 180))
logo = master.resize((120, 120), Image.LANCZOS)
banner.paste(logo, (18, 30), logo)
banner.save(android + "drawable-xhdpi/banner.png", optimize=True)
