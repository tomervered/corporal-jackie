"""Use the ICU that is part of Windows in place of the packaged copy.

Qt sorts text, reads time zones and converts old encodings with ICU. MSYS2's
ICU is 37 MB, nearly all of it language data. Windows 10 (since 1703) and 11
have ICU and its data built in, with the same C functions but without the
version at the end of each name ("ucol_open", not "ucol_open_79").

This replaces libicuuc79.dll and libicuin79.dll with DLLs of the same names
that hold only a table: "ucol_open_79 is ucol_open in Windows' icuin.dll".
Windows itself follows such entries when it loads Qt. Only the functions the
packaged files import are in the table. A function Windows does not have
stops the app from starting, so the smoke test in CI would show it; the 43
that Qt 6.12 uses are all older than Windows 10.

Usage: use-windows-icu.py <dist/app>    (needs objdump and gcc on the PATH)
"""
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

IN_WINDOWS = {"libicuuc": "icuuc", "libicuin": "icuin"}


def icu_imports(file):
    """(ICU library, function) for each ICU function a program or library imports."""
    listing = subprocess.run(["objdump", "-p", str(file)], check=True, capture_output=True, text=True).stdout
    library = ""
    for line in listing.splitlines():
        if match := re.match(r"\s*DLL Name: (\S+)", line):
            library = match[1].lower()
        elif library.startswith("libicu") and (match := re.match(r"\s+[0-9a-f]+\s.*?(\w+_\d+)$", line)):
            yield library, match[1]


def main(app):
    icu = {file.name.lower(): file for file in app.glob("libicu*.dll")}
    needed = {}
    for file in [*app.rglob("*.dll"), *app.glob("*.exe")]:
        if file.name.lower() not in icu:
            for library, function in icu_imports(file):
                needed.setdefault(library, set()).add(function)
    if not needed:
        raise SystemExit("No ICU found to replace: has Qt changed?")
    for library, functions in needed.items():
        windows = IN_WINDOWS[re.match("[a-z]+", library)[0]]   # KeyError: ICU's data, read directly
        with TemporaryDirectory() as temp:
            table = Path(temp) / "icu.def"
            table.write_text("EXPORTS\n" + "".join(
                f"{name} = {windows}.{re.sub(r'_[0-9]+$', '', name)}\n" for name in sorted(functions)))
            subprocess.run(["gcc", "-shared", "-s", "-nostdlib", "-Wl,-e,0", "-o", str(icu[library]), str(table)], check=True)
        print(f"{library}: {len(functions)} functions from Windows' {windows}.dll")
    for name in icu.keys() - needed.keys():
        icu[name].unlink()
        print(f"{name}: dropped")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
