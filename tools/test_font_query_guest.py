#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
# Copyright (C) 2026 Andreas Horvath
"""The font queries of a memory DC as Windows 98 SE answers them.

tools/font_query_fixture.c (FONTQUERY.EXE) asks a new memory DC for its
face, the widths of its characters and the faces of the stock fonts,
realizes Arial, enumerates every installed font with EnumFontsA,
EnumFontFamiliesA and EnumFontFamiliesExA (nested, stopped early, by
character set) and calls the wide forms; it exits with the code of the
first answer that is not the one Windows 98 SE and 95 OSR2 gave under QEMU.
It runs in neo98-host on a copy of drive C:, which has the drive's
TrueType fonts (a test runner realizes raster fonts only).

    build/analysis-venv/bin/python tools/test_font_query_guest.py [--no-build]
"""
from pathlib import Path
import os
import re
import shutil
import subprocess
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from font_query_components import IMPORTS  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('font-query')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    env = neo98.tool_environment()
    dlltool = shutil.which('llvm-dlltool', path=env['PATH'])
    assert dlltool
    libs = []
    for dll, functions in IMPORTS.items():
        definition, lib = out / (dll + '.def'), out / (dll + '.lib')
        definition.write_text('LIBRARY ' + dll + '.DLL\nEXPORTS\n' +
                              ''.join(f'{name}@{size}\n' for name, size in functions.items()))
        subprocess.run([dlltool, '-m', 'i386', '-k', '-d', str(definition), '-l', str(lib)], env=env, check=True)
        libs.append(str(lib))
    obj, exe = out / 'fixture.obj', out / 'FONTQUERY.EXE'
    subprocess.run(['clang', '--target=i686-pc-windows-msvc', '-O1', '-ffreestanding', '-fno-builtin',
                    '-fno-stack-protector', '-DFONT_QUERY_STANDALONE', '-c',
                    str(ROOT / 'tools/font_query_fixture.c'), '-o', str(obj)], env=env, check=True)
    subprocess.run(['lld-link', '/entry:mainCRTStartup', '/subsystem:console', '/timestamp:0', '/nodefaultlib',
                    '/machine:x86', '/out:' + str(exe), str(obj), *libs], env=env, check=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    shutil.copyfile(exe, drive / 'FONTQUERY.EXE')
    run_env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
                   NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        run_env.pop(name, None)
    try:
        result = subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\FONTQUERY.EXE',
                                 '--quiet', '--system-tree', str(drive), '--drive-c', str(drive), '--registry',
                                 str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                                cwd=out, env=run_env, capture_output=True, text=True, errors='replace',
                                stdin=subprocess.DEVNULL, timeout=120)
    finally:
        shutil.rmtree(drive, ignore_errors=True)
    text = result.stdout + result.stderr
    (out / 'log.txt').write_text(text)
    exited = re.search(r'^NEO98 HOST exited code=(\d+)', text, re.M)
    code = int(exited.group(1)) if exited else None
    if code != 0:
        print(f'FAIL the font queries: the fixture exited with {code} (the number of the first check that '
              f'failed, tools/font_query_fixture.c); log in {out / "log.txt"}')
        return 1
    print('font queries: every answer of tools/font_query_fixture.c as Windows 98 SE gives it')
    return 0


if __name__ == '__main__':
    sys.exit(main())
