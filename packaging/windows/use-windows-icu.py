"""Use the ICU that is part of Windows in place of the packaged copy.

Qt sorts text, reads time zones and converts old encodings with ICU. MSYS2's
ICU is 20 MB, nearly all of it language data. Windows 10 (since 1703) and 11
have ICU and its data built in, with the same C functions but without the
version at the end of each name ("ucol_open", not "ucol_open_79").

This replaces libicuuc and libicuin with small DLLs of the same names. Each
function in them finds the Windows one on its first call and jumps to it. Only
the functions the packaged files import are there, so the build stops if a
new Qt needs a library this cannot replace.

Usage: use-windows-icu.py <dist/app>    (needs objdump and gcc on the PATH)
"""
from pathlib import Path
import re
import subprocess
import sys
from tempfile import TemporaryDirectory

ASSEMBLY_START = r"""
    .text
/* %eax: the function's number. Keeps the caller's arguments, asks find()
   for the function and goes on in it. */
    .seh_proc first_call
first_call:
    subq $0x88, %rsp
    .seh_stackalloc 0x88
    .seh_endprologue
    movq %rcx, 0x20(%rsp)
    movq %rdx, 0x28(%rsp)
    movq %r8, 0x30(%rsp)
    movq %r9, 0x38(%rsp)
    movaps %xmm0, 0x40(%rsp)
    movaps %xmm1, 0x50(%rsp)
    movaps %xmm2, 0x60(%rsp)
    movaps %xmm3, 0x70(%rsp)
    movl %eax, %ecx
    call find
    movq 0x20(%rsp), %rcx
    movq 0x28(%rsp), %rdx
    movq 0x30(%rsp), %r8
    movq 0x38(%rsp), %r9
    movaps 0x40(%rsp), %xmm0
    movaps 0x50(%rsp), %xmm1
    movaps 0x60(%rsp), %xmm2
    movaps 0x70(%rsp), %xmm3
    addq $0x88, %rsp
    jmp *%rax
    .seh_endproc
"""
ASSEMBLY_FUNCTION = r"""
    .globl {name}
{name}:
    movq found+{offset}(%rip), %rax
    testq %rax, %rax
    jz 1f
    jmp *%rax
1:  movl ${number}, %eax
    jmp first_call
    .section .drectve
    .ascii " -export:{name}"
    .text
"""
FIND = r"""
#include <windows.h>

static const char *const names[] = { %s };
void *found[sizeof names / sizeof *names];

/* For a function this Windows does not have: 0, "nothing" for every caller. */
static void *nothing(void) { return 0; }

void *find(unsigned number)
{
    /* One library since Windows 10 1903, two before. */
    static const wchar_t *const libraries[] = { L"icu.dll", L"icuuc.dll", L"icuin.dll" };
    void *function = 0;
    for (int i = 0; i < 3 && !function; ++i) {
        HMODULE library = LoadLibraryExW(libraries[i], 0, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (library) function = (void *)GetProcAddress(library, names[number]);
    }
    if (!function) function = (void *)nothing;
    return found[number] = function;
}
"""


def icu_imports(file):
    """{icu dll: {functions}} that a program or library imports."""
    listing = subprocess.run(["objdump", "-p", str(file)], check=True, capture_output=True, text=True).stdout
    found, library = {}, None
    for line in listing.splitlines():
        if match := re.match(r"\s*DLL Name: (\S+)", line):
            library = match[1].lower()
        elif library and library.startswith("libicu") and (match := re.match(r"\s+[0-9a-f]+\s.*?(\w+_\d+)$", line)):
            found.setdefault(library, set()).add(match[1])
    return found


def main(app):
    icu = {file.name.lower(): file for file in app.glob("libicu*.dll")}
    needed = {}
    for file in [*app.rglob("*.dll"), *app.glob("*.exe")]:
        if file.name.lower() not in icu:
            for library, functions in icu_imports(file).items():
                needed.setdefault(library, set()).update(functions)
    if not icu or not needed:
        raise SystemExit("No ICU found to replace: has Qt changed?")
    if data := [name for name in needed if name.startswith("libicudt")]:
        raise SystemExit(f"Something reads ICU's data directly: {data}")
    before = sum(file.stat().st_size for file in icu.values())
    with TemporaryDirectory() as temp:
        for library, functions in needed.items():
            functions = sorted(functions)
            plain = ", ".join(f'"{re.sub(r"_[0-9]+$", "", name)}"' for name in functions)
            source, assembly = Path(temp) / "find.c", Path(temp) / "functions.S"
            source.write_text(FIND % plain)
            assembly.write_text(ASSEMBLY_START + "".join(
                ASSEMBLY_FUNCTION.format(name=name, number=number, offset=number * 8)
                for number, name in enumerate(functions)))
            subprocess.run(["gcc", "-shared", "-s", "-Os", "-nostdlib", "-Wl,-e,0",
                            "-o", str(icu[library]), str(source), str(assembly), "-lkernel32"], check=True)
            print(f"{library}: {len(functions)} functions from Windows' ICU")
    for name, file in icu.items():
        if name not in needed:
            file.unlink()
            print(f"{name}: dropped")
    after = sum(file.stat().st_size for file in icu.values() if file.exists())
    print(f"ICU: {before / 1048576:.1f} MB -> {after / 1048576:.2f} MB")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
