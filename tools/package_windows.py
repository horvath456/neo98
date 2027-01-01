#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Make a Windows ARM64 zip that can install Windows 98 from the user's own ISO.

The zip contains Neo98, the setup tools and the corresponding source of the
GPL libraries. It does not contain a Windows ISO, an installed drive C:, or a
product key.
"""
from __future__ import annotations

import os
import shutil
import subprocess
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / "build" / "package-windows"
STAGE = OUT / "Neo98"
ZIP = Path(os.environ.get("NEO98_PACKAGE_ZIP") or Path.home() / "Downloads" / "Neo98-windows-arm64.zip")

HOST_DLLS = (
    "SDL2.dll", "SDL3.dll", "libiconv-2.dll", "libc++.dll", "libunwind.dll",
    "libwinpthread-1.dll", "libz-1.dll", "libunicorn.dll", "unicorn.dll",
    "dosbox-pure.dll",
)
SOURCE_DIRS = ("src", "tools", "sdk", "fex", "unicorn", "platform", "LICENSES", "docs",
               "third_party")
SOURCE_FILES = ("CMakeLists.txt", "neo98.py", "Run.command", "COPYING", "README.md",
                "ARCHITECTURE.md", "THIRD_PARTY.md", ".gitignore", ".gitattributes")
SKIP_NAMES = {".git", "__pycache__", "build"}
SYSTEM_DLLS = {
    "kernel32.dll", "user32.dll", "gdi32.dll", "advapi32.dll", "shell32.dll",
    "ole32.dll", "oleaut32.dll", "comdlg32.dll", "ws2_32.dll", "winmm.dll",
    "imm32.dll", "version.dll", "setupapi.dll", "shlwapi.dll", "comctl32.dll",
    "bcrypt.dll", "crypt32.dll", "iphlpapi.dll", "wlanapi.dll", "mfplat.dll",
    "mfreadwrite.dll", "mf.dll", "dwmapi.dll", "uxtheme.dll", "rpcrt4.dll",
    "secur32.dll", "normaliz.dll", "dnsapi.dll", "nsi.dll", "dhcpcsvc.dll",
    "winhttp.dll", "wldap32.dll", "ncrypt.dll", "bcryptprimitives.dll",
    "msvcrt.dll", "ucrtbase.dll", "vulkan-1.dll", "opengl32.dll", "glu32.dll",
    "d3d11.dll", "dxgi.dll", "cfgmgr32.dll", "powrprof.dll", "avrt.dll",
    "ksuser.dll", "hid.dll", "winspool.drv", "propsys.dll", "oleacc.dll",
    "usp10.dll", "imm32.dll", "msimg32.dll", "shcore.dll",
}


def copy_file(source: Path, destination: Path) -> None:
    destination.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(source, destination)


def copy_tree(source: Path, destination: Path) -> None:
    if not source.exists():
        return
    for path in source.rglob("*"):
        if any(part in SKIP_NAMES for part in path.parts):
            continue
        if path.is_file():
            copy_file(path, destination / path.relative_to(source))


def dll_names(binary: Path) -> list[str]:
    dump = subprocess.check_output(["llvm-objdump", "-p", str(binary)], text=True, errors="replace")
    names = []
    for line in dump.splitlines():
        if "DLL Name:" in line:
            names.append(line.split("DLL Name:", 1)[1].strip())
    return names


def copy_runtime(binary: Path, destination: Path, search: list[Path]) -> None:
    copy_file(binary, destination / binary.name)
    pending = [binary]
    seen = {binary.name.lower()}
    while pending:
        current = pending.pop()
        try:
            imports = dll_names(current)
        except subprocess.CalledProcessError:
            continue
        for name in imports:
            key = name.lower()
            if key in seen or key in SYSTEM_DLLS or key.startswith("api-ms-") or key.startswith("ext-ms-"):
                continue
            seen.add(key)
            found = next((folder / name for folder in search if (folder / name).is_file()), None)
            if found is None:
                system = Path(os.environ.get("SystemRoot", r"C:\Windows")) / "System32" / name
                if system.is_file():
                    continue
                raise SystemExit(f"Missing runtime library {name} for {current.name}")
            copy_file(found, destination / found.name)
            pending.append(found)


def write_start_here(folder: Path) -> None:
    (folder / "START-HERE.txt").write_text(
        "Neo98 for Windows 11 ARM64\r\n"
        "\r\n"
        "This zip is Neo98 only. It does not contain Windows 98, a CD image, or a product key.\r\n"
        "Neo98 is free software under the GNU GPL, version 2 or later. The source is in this folder.\r\n"
        "\r\n"
        "You need:\r\n"
        "- A Windows 11 ARM64 PC\r\n"
        "- Your own Windows 98 Second Edition CD image (.iso), English, German or Spanish\r\n"
        "- The product key that came with that copy of Windows\r\n"
        "\r\n"
        "1. Extract this zip.\r\n"
        "2. Open Neo98\\build\\native-app\\neo98-host.exe.\r\n"
        "3. Choose your Windows 98 ISO and type the product key. The key is not saved.\r\n"
        "4. Leave the setup window open until it finishes. The first install takes a while.\r\n"
        "5. Windows 98 Explorer then starts in the Neo98 window.\r\n"
        "\r\n"
        "Keep the ISO and the product key yourself. Do not put them in this zip if you pass Neo98 on.\r\n",
        encoding="utf-8",
    )


def scan(folder: Path) -> None:
    banned_suffixes = {".iso", ".img", ".cue"}
    for path in folder.rglob("*"):
        if not path.is_file():
            continue
        lower = path.name.lower()
        if path.suffix.lower() in banned_suffixes or lower in {"explorer.exe", "kernel32.dll", "user.exe"}:
            raise SystemExit(f"Refusing to package Microsoft or disc content: {path}")
        if "win98-c" in path.parts or "setup-win98" in path.parts:
            raise SystemExit(f"Refusing to package an installed Windows folder: {path}")


def main() -> int:
    host = ROOT / "build" / "native-app" / "neo98-host.exe"
    if not host.is_file():
        raise SystemExit("Build the host first: python neo98.py build")
    if OUT.exists():
        shutil.rmtree(OUT)
    STAGE.mkdir(parents=True)

    for name in SOURCE_DIRS:
        copy_tree(ROOT / name, STAGE / name)
    for name in SOURCE_FILES:
        source = ROOT / name
        if source.is_file():
            copy_file(source, STAGE / name)
    for extra in (ROOT / "build" / "fex-host" / "source", ROOT / "build" / "unicorn-host" / "source",
                  ROOT / "build" / "dosbox-pure-host" / "source"):
        if extra.is_dir():
            copy_tree(extra, STAGE / "corresponding-source" / extra.parent.name)

    native = STAGE / "build" / "native-app"
    native.mkdir(parents=True)
    copy_file(host, native / host.name)
    for name in HOST_DLLS:
        source = ROOT / "build" / "native-app" / name
        if not source.is_file():
            raise SystemExit(f"Missing {source}")
        copy_file(source, native / name)

    clang = Path(r"C:\msys64\clangarm64\bin")
    ucrt = Path(r"C:\msys64\ucrt64\bin")
    toolkit = STAGE / "toolkit"
    for program in ("qemu-system-i386.exe", "cabextract.exe", "tesseract.exe"):
        copy_runtime(clang / program, toolkit / "bin", [clang])
    # QEMU links the SDL2 compatibility library, which loads SDL3 at startup.
    copy_runtime(clang / "SDL3.dll", toolkit / "bin", [clang])
    for program in ("mtools.exe", "mformat.exe", "mcopy.exe", "mdel.exe", "mmd.exe", "mdir.exe"):
        copy_runtime(ucrt / program, toolkit / "mtools", [ucrt])
    firmware = toolkit / "share" / "qemu"
    for name in ("bios-256k.bin", "bios.bin", "vgabios-cirrus.bin", "vgabios.bin", "kvmvapic.bin"):
        source = Path(r"C:\msys64\clangarm64\share\qemu") / name
        if source.is_file():
            copy_file(source, firmware / name)
    tess = Path(r"C:\msys64\clangarm64\share\tessdata\eng.traineddata")
    copy_file(tess, toolkit / "share" / "tessdata" / "eng.traineddata")

    python = STAGE / "python"
    copy_runtime(clang / "python.exe", python / "bin", [clang])
    copy_runtime(clang / "libpython3.14.dll", python / "bin", [clang])
    stdlib = Path(r"C:\msys64\clangarm64\lib\python3.14")
    skip = {"test", "site-packages", "idlelib", "turtledemo", "tkinter"}
    for path in stdlib.rglob("*"):
        relative = path.relative_to(stdlib)
        if path.is_file() and skip.isdisjoint(relative.parts) and path.suffix != ".pyc":
            copy_file(path, python / "lib" / "python3.14" / relative)
    # Extension modules such as binascii load libraries from the Python folder.
    for module in (python / "lib" / "python3.14" / "lib-dynload").glob("*.pyd"):
        copy_runtime(module, python / "bin", [clang])
        (python / "bin" / module.name).unlink(missing_ok=True)

    write_start_here(STAGE)
    scan(STAGE)
    ZIP.parent.mkdir(parents=True, exist_ok=True)
    if ZIP.exists():
        ZIP.unlink()
    with zipfile.ZipFile(ZIP, "w", compression=zipfile.ZIP_DEFLATED) as archive:
        for path in STAGE.rglob("*"):
            if path.is_file():
                archive.write(path, path.relative_to(OUT))
    print(ZIP)
    print(f"{ZIP.stat().st_size} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
