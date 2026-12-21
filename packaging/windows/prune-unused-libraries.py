"""Remove DLLs from the Windows package that nothing in it can load.

windeployqt copies the libraries of every plugin it deploys, and the package
step later removes plugins the player never uses (other control styles, image
formats such as TIFF). Their libraries stay behind: libtiff, liblzma, LERC,
JBIG and libdeflate came to about 1.7 MB in 0.4.4 and nothing loaded them.

A DLL stays when the player, a Qt plugin or a QML plugin needs it, directly or
through another DLL that stays (the import tables, delay-loaded imports too).
Run it on the staged app folder before organize-libraries.py:

    python prune-unused-libraries.py dist/app

It prints what it removes and keeps the rest unchanged.
"""
from pathlib import Path
import struct
import sys


def imports(path):
    """The DLL names a PE file imports, normal and delay-loaded, lower case."""
    data = path.read_bytes()
    if data[:2] != b"MZ":
        return set()
    pe = struct.unpack_from("<I", data, 0x3C)[0]
    if data[pe:pe + 4] != b"PE\0\0":
        return set()
    sections_count = struct.unpack_from("<H", data, pe + 6)[0]
    optional_size = struct.unpack_from("<H", data, pe + 20)[0]
    optional = pe + 24
    magic = struct.unpack_from("<H", data, optional)[0]
    directories = optional + (112 if magic == 0x20B else 96)
    sections = []
    table = optional + optional_size
    for i in range(sections_count):
        virtual_size, virtual_address, raw_size, raw_pointer = struct.unpack_from("<IIII", data, table + 40 * i + 8)
        sections.append((virtual_address, max(virtual_size, raw_size), raw_pointer))

    def offset(rva):
        for address, size, raw in sections:
            if address <= rva < address + size:
                return rva - address + raw
        return None

    def name_at(rva):
        start = offset(rva)
        if start is None:
            return None
        return data[start:data.index(b"\0", start)].decode("ascii", "replace").lower()

    names = set()
    # Directory 1: imports (20-byte entries, name at +12).
    # Directory 13: delay-load imports (32-byte entries, name at +4).
    for index, entry_size, name_field in ((1, 20, 12), (13, 32, 4)):
        rva, size = struct.unpack_from("<II", data, directories + 8 * index)
        start = offset(rva) if rva else None
        while start is not None and start + entry_size <= len(data):
            name_rva = struct.unpack_from("<I", data, start + name_field)[0]
            if name_rva == 0:
                break
            name = name_at(name_rva)
            if name:
                names.add(name)
            start += entry_size
    return names


def prune(folder):
    files = {path.name.lower(): path for path in folder.rglob("*") if path.suffix.lower() in (".dll", ".exe")}
    # Loaded by name at run time: the programs, and every plugin in a
    # subfolder (platforms, image formats, TLS, QML modules).
    roots = [name for name, path in files.items()
             if path.suffix.lower() == ".exe" or path.parent != folder]
    needed = set()
    pending = list(roots)
    while pending:
        name = pending.pop()
        if name in needed or name not in files:
            continue
        needed.add(name)
        pending.extend(imports(files[name]))
    removed = 0
    for name, path in sorted(files.items()):
        if name not in needed and path.parent == folder:
            print(f"Not needed, removed: {path.name} ({path.stat().st_size // 1024} KB)")
            removed += path.stat().st_size
            path.unlink()
    print(f"Removed {removed / 1048576:.1f} MB of libraries nothing loads.")


if __name__ == "__main__":
    prune(Path(sys.argv[1]).resolve())
