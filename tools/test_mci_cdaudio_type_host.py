#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""MCI: a device opened by the number of its type (MCI_OPEN_TYPE_ID).

Worms 2 opens the CD player with MCI_DEVTYPE_CD_AUDIO, 516. The port knew
only the numbers of waveaudio and sequencer and answered 263, and the game
ended with "Unable to start CD player!". tools/mci_cdaudio_type_fixture.c
opens it the same way on a CUE sheet with two audio tracks and plays one.
Not measured in a real Windows.

    build/analysis-venv/bin/python tools/test_mci_cdaudio_type_host.py [HOST] [--no-build]
"""
from __future__ import annotations

import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
from test_win98_iso import iso_bytes  # noqa: E402
import win98_c  # noqa: E402

IMPORTS = {'kernel32': {'CreateFileA': 28, 'WriteFile': 20, 'CloseHandle': 4, 'Sleep': 4, 'ExitProcess': 4},
           'winmm': {'mciSendCommandA': 16}}
# 526 is MCI_MODE_PLAY, 263 "This is not a registered MCI device".
EXPECTED = ['unknown 263 0', 'open 0 0', 'tracks 0 3', 'format 0 0', 'play 0 0', 'mode 0 526', 'close 0 0']


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('mci-cdaudio-type').resolve()
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    given = [a for a in sys.argv[1:] if not a.startswith('--')]
    binary = (Path(given[0]).resolve() if given else ROOT / 'build/native-app/neo98-host'
              if '--no-build' in sys.argv else build_host())
    env = neo98.tool_environment()
    for dll, functions in IMPORTS.items():
        (out / f'{dll}.def').write_text(f'LIBRARY {dll.upper()}.DLL\nEXPORTS\n' +
                                        ''.join(f'{name}@{size}\n' for name, size in functions.items()))
        subprocess.run(['llvm-dlltool', '-m', 'i386', '-k', '-d', str(out / f'{dll}.def'), '-l',
                        str(out / f'{dll}.lib')], env=env, check=True)
    subprocess.run(['clang', '--target=i686-pc-windows-msvc', '-O1', '-ffreestanding', '-fno-builtin',
                    '-fno-stack-protector', '-c', str(ROOT / 'tools/mci_cdaudio_type_fixture.c'), '-o',
                    str(out / 'fixture.obj')], env=env, check=True)
    subprocess.run(['lld-link', '/entry:mainCRTStartup', '/subsystem:windows,4.0', '/nodefaultlib', '/machine:x86',
                    '/timestamp:0', '/out:' + str(out / 'MCICD.EXE'), str(out / 'fixture.obj'),
                    *(str(out / f'{dll}.lib') for dll in IMPORTS)], env=env, check=True)
    # A data track and two audio tracks of four seconds.
    (out / 'data.iso').write_bytes(iso_bytes([('A.TXT', b'x')]))
    (out / 'audio.bin').write_bytes(bytes(2352 * 75 * 8))
    (out / 'cd.cue').write_text('FILE "data.iso" BINARY\n  TRACK 01 MODE1/2048\n    INDEX 01 00:00:00\n'
                                'FILE "audio.bin" BINARY\n  TRACK 02 AUDIO\n    INDEX 01 00:00:00\n'
                                '  TRACK 03 AUDIO\n    INDEX 01 00:04:00\n')
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(pristine.resolve()), str(drive)], check=True)
    shutil.copyfile(out / 'MCICD.EXE', drive / 'MCICD.EXE')
    runtime = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='30',
                   NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        runtime.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        code = subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\MCICD.EXE', '--quiet',
                               '--system-tree', str(drive), '--drive-c', str(drive), '--cdrom', str(out / 'cd.cue'),
                               '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                              cwd=out, env=runtime, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                              timeout=60).returncode
    written = win98_c.path('C:\\MCICD.TXT', drive)
    got = written.read_text().splitlines() if written else []
    shutil.rmtree(drive, ignore_errors=True)
    passed = got == EXPECTED and code == 0
    print(f'mci cdaudio type host: {"PASS" if passed else "FAIL"} {got}, the host ended with {code}')
    return 0 if passed else 1


if __name__ == '__main__':
    raise SystemExit(main())
