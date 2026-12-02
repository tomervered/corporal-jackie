#!/usr/bin/env python3
"""Makes every app icon from logo-1024.png (run from the repository root):
the side bar logo and window icon (src/ui/images, 256 px), the Windows .exe
icon (corporal-jackie.ico) and the macOS app icon (corporal-jackie.icns).
Needs Pillow."""
from PIL import Image

master = Image.open("packaging/icons/logo-1024.png").convert("RGBA")
master.save("packaging/icons/corporal-jackie.ico",
            sizes=[(n, n) for n in (16, 20, 24, 32, 40, 48, 64, 128, 256)])
master.save("packaging/icons/corporal-jackie.icns")
small = master.resize((256, 256), Image.LANCZOS)
for name in ("logo.png", "app-icon.png"):
    small.save("src/ui/images/" + name, optimize=True)
