#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Each MDI child of a 16-bit program reads its own MDICREATESTRUCT.

A 16-bit program makes an MDI child with WM_MDICREATE and a far pointer to
its MDICREATESTRUCT; the child's WM_CREATE names that structure again in
CREATESTRUCT.lpCreateParams, and Program Manager reads the data of its
group there (lParam). The port widens the structure into a slot of a small
ring for the native MDI client and finds the caller's far pointer again by
the address of that slot. A slot used again for a later structure still
named the far pointer of the first one, so a later child read an earlier
child's structure: a new group of Program Manager showed the items of
another group, or its file could not be opened.

tools/mdi_create_win16_fixture.asm makes twelve children, more than the
ring has slots, each from its own structure with its own lParam, and writes
down what each child read at WM_CREATE.

    build/analysis-venv/bin/python tools/test_win16_mdi_create_host.py [--no-build]

Results in build/win16-mdi-create/results.json.
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import json
import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402

CHILDREN = 12


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('win16-mdi-create')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(pristine.resolve()), str(drive)], check=True)
    (drive / win98_c.PRISTINE_MANIFEST).unlink(missing_ok=True)
    win16_fixture.assemble(ROOT / 'tools/mdi_create_win16_fixture.asm', out / 'MDICRE16.EXE', 'MDICRE16',
                           neo98.tool_environment())
    shutil.copyfile(out / 'MDICRE16.EXE', drive / 'MDICRE16.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\MDICRE16.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=180)
    written = win98_c.path('C:\\MDICRE16.TXT', drive)
    data = written.read_bytes() if written else b''
    shutil.rmtree(drive, ignore_errors=True)
    complete = len(data) >= 2 + 2 * CHILDREN
    created, *read = struct.unpack_from(f'<{1 + CHILDREN}H', data) if complete else (0,) * (1 + CHILDREN)
    wanted = [0x5a01 + i for i in range(CHILDREN)]
    checks = {
        f'the program wrote what its children read: {len(data)} bytes': complete,
        f'every child saw WM_CREATE: {created}': created == CHILDREN,
        'each child read the lParam of its own MDICREATESTRUCT: ' + ' '.join(f'{value:04x}' for value in read):
            read == wanted,
    }
    (out / 'results.json').write_text(json.dumps({'created': created, 'read': read, 'checks': checks}, indent=1))
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    log:', out / 'log.txt')
        return 1
    print('win16 mdi create: passed')
    return 0


if __name__ == '__main__':
    sys.exit(main())
