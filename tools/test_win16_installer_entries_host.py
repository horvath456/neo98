#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The entries of KERNEL and USER the 16-bit Wise installers stand on, as
Windows 98 SE answers them.

tools/installer_entries_win16_fixture.asm reads and replaces DWL_DLGPROC of
a dialog with GetWindowLong and SetWindowLong of 16-bit USER and calls what
it read with CallWindowProc (what CTL3D's subclass of a dialog does for
WM_CTLCOLOR); asks GetVDMPointer32W for pointers into DS and CS, past the
limit of DS, in real mode and with selectors that name nothing; looks up
entries of KERNEL by the names of KRNL386.EXE against their ordinals; and
looks up an entry of CTL3DV2.DLL by the instance LoadLibrary gave, by the
module GetModuleHandle gave and by the entry's code selector; and asks
GlobalSize of its own automatic data segment and of the library's. Its
lines were measured in Windows 98 SE under QEMU (Windows 95 OSR2 gives the
same) and are those below; the run here, on a copy of drive C:, must give
the same lines.

    build/analysis-venv/bin/python tools/test_win16_installer_entries_host.py [--no-build]
"""
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['nasm'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)

import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win16_fixture  # noqa: E402
import win98_c  # noqa: E402

EXPECTED98 = [
    'dlgproc read=1 set=1 reread=1 restore=1 calls1=1 calls2=1 called=1 answer=1234',
    'vdm sp=0 ds=10 beyond=fff0 cs=20 real=12350 wrap=100000 gdt=0 null=0 freed=0',
    'name GetVDMPointer32W=1',
    'name _CallProcEx32W=1',
    'name LoadLibraryEx32W=1',
    'name IsBadReadPtr=1',
    'name GetTempFileName=1',
    'name GlobalDosAlloc=1',
    'name FindFirstFile=1',
    'name GetVersionEx=1',
    'name GETTEMPDRIVE=1',
    'name NoSuchEntry=0',
    'library loaded=1 differ=1 module=1 instance=1 segment=1',
    'size program=24e0 library=940',
    'done',
    'MEASURE_DONE',
]


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('win16-installer-entries')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    win16_fixture.assemble(ROOT / 'tools/installer_entries_win16_fixture.asm', out / 'INSTENT.EXE', 'INSTENT',
                           neo98.tool_environment(), stack=0x2000)
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(pristine.resolve()), str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    (drive / win98_c.PRISTINE_MANIFEST).unlink(missing_ok=True)
    shutil.copyfile(out / 'INSTENT.EXE', drive / 'INSTENT.EXE')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for name in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(name, None)
    try:
        with (out / 'log.txt').open('wb') as log:
            subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\INSTENT.EXE', '--quiet',
                            '--system-tree', str(drive), '--drive-c', str(drive), '--registry',
                            str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                           cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL,
                           timeout=180)
        written = win98_c.path('C:\\INSTENT.TXT', drive)
        got = written.read_bytes().decode('latin1').replace('\r', '').splitlines() if written else []
    finally:
        shutil.rmtree(drive, ignore_errors=True)
    failed = 0
    for index, want in enumerate(EXPECTED98):
        have = got[index] if index < len(got) else None
        if have == want:
            print('ok  ', want, flush=True)
        else:
            failed += 1
            print('FAIL', want, '\n     got:', have, flush=True)
    if len(got) > len(EXPECTED98):
        failed += 1
        print('FAIL lines beyond the measured ones:', got[len(EXPECTED98):])
    log = (out / 'log.txt').read_text(errors='replace')
    if 'FAULT BOX' in log or 'CRASHREPORT' in log:
        failed += 1
        print('FAIL the fixture faulted; log:', out / 'log.txt')
    print(f'win16 installer entries: {len(EXPECTED98) - failed} of {len(EXPECTED98)} lines as in Windows 98 SE')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
