# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""Build Neo98 for 64-bit ARM Linux on a Linux x64 PC: NEO98_CROSS=linux-arm64.

The build calls clang, clang++, pkg-config and sdl2-config by name. For the
cross build these names are small scripts in build/arm64-cross/bin, first on
PATH, that add the target and the folder with its headers and libraries
(tools/arm64_sysroot.py). Everything else of the build stays as it is.
docs/LINUX-ARM64.md."""
import os
from pathlib import Path
import platform
import shutil
import sys

ROOT = Path(__file__).resolve().parents[1]
SYSROOT = ROOT / 'build/arm64-sysroot'
BIN = ROOT / 'build/arm64-cross/bin'
TRIPLE = 'aarch64-linux-gnu'
# The oldest processor the build is for: the Cortex-A53 of the Raspberry Pi 3
# and Zero 2 W, ARMv8.0 with CRC32 and without LSE atomics.
MACHINE = ('-march=armv8-a+crc', '-mtune=cortex-a53')


def requested():
    value = os.environ.get('NEO98_CROSS', '')
    if value not in ('', 'linux-arm64'):
        raise RuntimeError('NEO98_CROSS can only be linux-arm64')
    return value == 'linux-arm64'


def target_arm64():
    """The program this build makes is one for 64-bit ARM Linux."""
    return sys.platform == 'linux' and (requested() or platform.machine() in ('aarch64', 'arm64'))


def _script(name, text):
    path = BIN / name
    if path.is_file() and path.read_text() == text:
        return
    temporary = path.with_name(f'.{name}.{os.getpid()}')
    temporary.write_text(text)
    temporary.chmod(0o755)
    os.replace(temporary, path)


def _llvm():
    """The LLVM tools of this machine and what they need to start."""
    folder = os.environ.get('NEO98_LLVM_BIN')
    if not folder:
        found = shutil.which('clang-18') or shutil.which('clang', path=os.pathsep.join(
            p for p in os.environ.get('PATH', '').split(os.pathsep) if Path(p) != BIN))
        if not found:
            raise RuntimeError('Missing clang. Install clang-18, llvm-18 and lld-18, or set NEO98_LLVM_BIN')
        folder = Path(found).resolve().parent
    folder = Path(folder)
    # An LLVM unpacked without root (NEO98_SYSROOT) finds its library beside it.
    libraries = [folder.parent / 'lib']
    if os.environ.get('NEO98_SYSROOT'):
        libraries.append(Path(os.environ['NEO98_SYSROOT']) / 'usr/lib/x86_64-linux-gnu')
    return folder, os.pathsep.join(map(str, libraries))


def environment(env):
    """env for the cross build: the scripts first on PATH, and nothing left
    that names headers or libraries of this machine."""
    if not requested():
        return env
    if not (SYSROOT / 'neo98-sysroot.json').is_file():
        raise RuntimeError('The ARM64 headers and libraries are missing. Run python3 tools/arm64_sysroot.py')
    folder, libraries = _llvm()
    BIN.mkdir(parents=True, exist_ok=True)
    libs = f'export LD_LIBRARY_PATH="{libraries}"\n'
    # Named, or clang finds it through the link lib -> usr/lib, and the paths
    # with .. it then prints do not lead where the object cache looks.
    gcc = max((SYSROOT / 'usr/lib/gcc' / TRIPLE).iterdir(), key=lambda p: int(p.name))
    common = f'--target={TRIPLE} --sysroot="{SYSROOT}" --gcc-install-dir="{gcc}" {" ".join(MACHINE)}'
    for name in ('clang', 'clang++'):
        # A caller that names a target of its own builds one of the small
        # Windows programs the host puts on drive C: (build_host_devices.py).
        _script(name, f'#!/bin/sh\n{libs}for a; do case "$a" in --target=*) exec "{folder / name}" "$@";; esac; done\n'
                      f'exec "{folder / name}" {common} -fuse-ld=lld -Wno-unused-command-line-argument "$@"\n')
    for name in ('llvm-ar', 'llvm-ranlib', 'llvm-strip', 'llvm-nm', 'llvm-objdump', 'llvm-objcopy', 'llvm-readelf', 'llvm-cxxfilt', 'ld.lld',
                 'llvm-rc', 'llvm-dlltool', 'llvm-lib', 'lld-link'):
        if (folder / name).exists():
            _script(name, f'#!/bin/sh\n{libs}exec "{folder / name}" "$@"\n')
    config = f'{SYSROOT}/usr/lib/{TRIPLE}/pkgconfig:{SYSROOT}/usr/share/pkgconfig'
    program = next((str(Path(p) / 'pkg-config') for p in os.environ.get('PATH', '').split(os.pathsep)
                    if Path(p) != BIN and (Path(p) / 'pkg-config').is_file()), None)
    if not program:
        raise RuntimeError('Missing pkg-config')
    _script('pkg-config', f'#!/bin/sh\nunset PKG_CONFIG_PATH\nexport PKG_CONFIG_LIBDIR="{config}" PKG_CONFIG_SYSROOT_DIR="{SYSROOT}"\n'
                          f'exec "{program}" "$@"\n')
    _script('sdl2-config', '#!/bin/sh\ncase "$1" in --cflags|--libs) exec "$(dirname "$0")/pkg-config" "$1" sdl2;; '
                           '*) exec "$(dirname "$0")/pkg-config" --modversion sdl2;; esac\n')
    for name in ('CPATH', 'C_INCLUDE_PATH', 'CPLUS_INCLUDE_PATH', 'LIBRARY_PATH', 'LD_LIBRARY_PATH',
                 'PKG_CONFIG_PATH', 'PKG_CONFIG_LIBDIR', 'PKG_CONFIG_SYSROOT_DIR'):
        env.pop(name, None)
    env['PATH'] = os.pathsep.join(dict.fromkeys([str(BIN), *env.get('PATH', '').split(os.pathsep)]))
    return env


def cmake_arguments():
    """What a CMake project needs to know about the target of the cross build."""
    if not requested():
        return []
    return ['-DCMAKE_SYSTEM_NAME=Linux', '-DCMAKE_SYSTEM_PROCESSOR=aarch64',
            f'-DCMAKE_C_COMPILER={BIN / "clang"}', f'-DCMAKE_CXX_COMPILER={BIN / "clang++"}',
            f'-DCMAKE_ASM_COMPILER={BIN / "clang"}', f'-DCMAKE_AR={BIN / "llvm-ar"}',
            f'-DCMAKE_RANLIB={BIN / "llvm-ranlib"}', f'-DCMAKE_FIND_ROOT_PATH={SYSROOT}',
            '-DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER', '-DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY',
            '-DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY', '-DCMAKE_FIND_ROOT_PATH_MODE_PACKAGE=ONLY']


def run_prefix():
    """What starts a program of the target on this machine."""
    if not requested():
        return []
    return ['qemu-aarch64', '-cpu', 'cortex-a53', '-L', str(SYSROOT)]
