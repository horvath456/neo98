#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""The folder for a 64-bit ARM Linux machine, a Raspberry Pi for one:
neo98-kms, neo98-cli and what they need beyond the packages of the system
(docs/LINUX-ARM64.md). It contains no Windows files.

    NEO98_CROSS=linux-arm64 build/analysis-venv/bin/python tools/linux_arm64_package.py [--no-build]
"""
import argparse
import os
from pathlib import Path
import shutil
import subprocess
import sys
import tarfile

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]

# Debian's names of the libraries the two programs link.
PACKAGES = ('libsdl2-2.0-0', 'libinput10', 'libdrm2', 'libgbm1', 'libegl1', 'libgles2', 'libwayland-server0',
            'libglib2.0-0', 'libjpeg62-turbo', 'zlib1g')
LAUNCHER = '''#!/bin/sh
# neo98 [options]        Windows on the screen; start it from a text console.
# neo98 --web [options]  the same in a web browser of the home network.
# neo98 --cli [options]  a console program in this terminal.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$(readlink -f -- "$0")")" && pwd)
export NEO98_WIN98_ROOT="${NEO98_WIN98_ROOT:-$HOME/win98-c}"
if [ ! -d "$NEO98_WIN98_ROOT/WINDOWS" ]; then
    echo "No Windows 98 in $NEO98_WIN98_ROOT; copy the folder there or set NEO98_WIN98_ROOT." >&2
    exit 1
fi
if [ "${1-}" = --cli ]; then
    shift
    exec "$here/usr/bin/neo98-cli" "$@"
fi
if [ "${1-}" = --web ]; then
    shift
    # The key of the address stays the same from start to start.
    kept="${XDG_CONFIG_HOME:-$HOME/.config}/neo98/web-key"
    if [ ! -s "$kept" ]; then
        mkdir -p "$(dirname -- "$kept")"
        (umask 077; od -An -N12 -tx1 /dev/urandom | tr -d ' \\n' > "$kept")
    fi
    NEO98_KMS_WEB_KEY="${NEO98_KMS_WEB_KEY:-$(cat "$kept")}"
    NEO98_KMS_WEB="${NEO98_KMS_WEB:-9898}"
    export NEO98_KMS_WEB NEO98_KMS_WEB_KEY
fi
exec "$here/usr/bin/neo98-kms" "$@"
'''
README = f'''Neo98 for 64-bit ARM Linux

    sudo apt install --no-install-recommends {" ".join(PACKAGES)}
    sudo usermod -aG video,render,input $USER      (then log in again)

Copy your Windows 98 folder to ~/win98-c, or name it in NEO98_WIN98_ROOT.
Start ./neo98 from a text console without a desktop running.
Ctrl+Alt+Backspace ends it. ./neo98 --cli runs console programs.

NEO98_KMS_MODE=800x600 ./neo98 --desktop 800x600 sets the screen itself to the
size of the Windows desktop, so no picture has to be scaled.

./neo98 --web needs no monitor: it prints an address, and a web browser of the
home network shows Windows there and sends keyboard and mouse. Whoever has the
address controls Windows, and the connection is not encrypted.

This package contains no Windows files. It is distributed under the GNU GPL
version 2 (COPYING): Unicorn, which runs 16-bit code, allows no later version.
THIRD_PARTY.md lists all components.
'''


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--no-build', action='store_true')
    args = parser.parse_args()
    import cross_arm64
    if not cross_arm64.target_arm64():
        raise SystemExit('For 64-bit ARM Linux; on a PC set NEO98_CROSS=linux-arm64')
    import native_app
    import neo98
    from build_dosbox_pure import core_dylib
    if not args.no_build:
        native_app.build_fast('neo98_cli.cpp', 'neo98-cli')
        native_app.build_kms_host()
    env = neo98.tool_environment()
    out = ROOT / 'build/neo98-linux-arm64'
    staging = out.with_name(f'.{out.name}.{os.getpid()}')
    programs, libraries, shared = (staging / name for name in ('usr/bin', 'usr/lib/neo98', 'usr/share/neo98'))
    for folder in (programs, libraries, shared):
        folder.mkdir(parents=True)
    for source, folder in ((native_app.OUT / 'neo98-cli', programs), (native_app.OUT / 'neo98-kms', programs),
                           (native_app.unicorn_library(), libraries), (core_dylib(), libraries)):
        subprocess.run(['llvm-strip', '--strip-unneeded', str(source), '-o', str(folder / source.name)], env=env, check=True)
        (folder / source.name).chmod(0o755)
    for name in ('NEO98HW.EXE', 'NEO98CAP.DRV', 'NEO98FF.DLL', 'CAMERA.EXE', 'CAMERA.LNK'):
        shutil.copy2(ROOT / 'build/host-devices' / name, shared / name)
    (staging / 'neo98').write_text(LAUNCHER)
    (staging / 'neo98').chmod(0o755)
    (staging / 'README.txt').write_text(README)
    for name in ('COPYING', 'THIRD_PARTY.md'):
        shutil.copy2(ROOT / name, staging / name)
    shutil.copytree(ROOT / 'LICENSES', staging / 'LICENSES')
    if out.exists():
        shutil.rmtree(out)
    staging.rename(out)
    archive = ROOT / 'build/neo98-linux-arm64.tar.gz'
    with tarfile.open(archive, 'w:gz') as stream:
        stream.add(out, arcname='neo98')
    print(f'Folder: {out}\nPackage: {archive} ({archive.stat().st_size >> 20} MB)')


if __name__ == '__main__':
    main()
