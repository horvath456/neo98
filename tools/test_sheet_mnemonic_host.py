#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The mnemonics of a property sheet's page, from every control of the page.

tools/sheet_mnemonic_fixture.c shows a property sheet whose page holds an
edit, a drop-down list, a drop-down combo box (an edit inside), two push
buttons and a check box, with statics naming the edit and the boxes. With
the focus in each control, and with each box dropped down, it presses ALT
with the mnemonics of the buttons, the check box and the statics, ALT with
a letter no control has, and two letters alone; it writes what was pressed,
where the focus went, whether the lists stayed dropped down and whether the
sheet got WM_SYSCOMMAND SC_KEYMENU (the beep of an ALT key nobody takes).
Then it opens Display Properties on its page Settings, puts the focus on
Colors and presses ALT+V and ALT+D: the button there is "A&dvanced...".

Expected: the lines of Windows 98 SE under QEMU (docs/PROPERTY-SHEET-KEYS.md).

    build/analysis-venv/bin/python tools/test_sheet_mnemonic_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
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
import shell_fixture  # noqa: E402
import win98_c  # noqa: E402

# Windows 98 SE under QEMU, line for line.
EXPECTED = '''
edit.altv=v:1,b:0,k:0,chk:0,focus:202,drop:0/0,menu:0,text:/
edit.altn=v:0,b:0,k:0,chk:0,focus:202,drop:0/0,menu:0,text:/
edit.altk=v:0,b:0,k:1,chk:1,focus:102,drop:0/0,menu:0,text:/
edit.altf=v:0,b:0,k:0,chk:0,focus:e200,drop:0/0,menu:0,text:/
edit.altc=v:0,b:0,k:0,chk:0,focus:201,drop:0/0,menu:0,text:/
edit.alta=v:0,b:0,k:0,chk:0,focus:202,drop:0/0,menu:1,text:/
edit.altx=v:0,b:0,k:0,chk:0,focus:202,drop:0/0,menu:1,text:/
edit.v=v:0,b:0,k:0,chk:0,focus:202,drop:0/0,menu:0,text:v/
edit.k=v:0,b:0,k:0,chk:0,focus:202,drop:0/0,menu:0,text:k/
list.altv=v:1,b:0,k:0,chk:0,focus:201,drop:0/0,menu:0,text:/
list.altn=v:0,b:0,k:0,chk:0,focus:202,drop:0/0,menu:0,text:/
list.altk=v:0,b:0,k:1,chk:1,focus:102,drop:0/0,menu:0,text:/
list.altf=v:0,b:0,k:0,chk:0,focus:e200,drop:0/0,menu:0,text:/
list.altc=v:0,b:0,k:0,chk:0,focus:201,drop:0/0,menu:0,text:/
list.alta=v:0,b:0,k:0,chk:0,focus:201,drop:0/0,menu:1,text:/
list.altx=v:0,b:0,k:0,chk:0,focus:201,drop:0/0,menu:1,text:/
list.v=v:0,b:0,k:0,chk:0,focus:201,drop:0/0,menu:0,text:/
list.k=v:0,b:0,k:0,chk:0,focus:201,drop:0/0,menu:0,text:/
listdrop.altv=v:1,b:0,k:0,chk:0,focus:201,drop:1/0,menu:0,text:/
listdrop.altn=v:0,b:0,k:0,chk:0,focus:202,drop:0/0,menu:0,text:/
listdrop.altk=v:0,b:0,k:1,chk:1,focus:102,drop:0/0,menu:0,text:/
listdrop.altf=v:0,b:0,k:0,chk:0,focus:e200,drop:0/0,menu:0,text:/
listdrop.altc=v:0,b:0,k:0,chk:0,focus:201,drop:1/0,menu:0,text:/
listdrop.alta=v:0,b:0,k:0,chk:0,focus:201,drop:1/0,menu:1,text:/
listdrop.altx=v:0,b:0,k:0,chk:0,focus:201,drop:1/0,menu:1,text:/
listdrop.v=v:0,b:0,k:0,chk:0,focus:201,drop:1/0,menu:0,text:/
listdrop.k=v:0,b:0,k:0,chk:0,focus:201,drop:1/0,menu:0,text:/
combo.altv=v:1,b:0,k:0,chk:0,focus:e200,drop:0/0,menu:0,text:/
combo.altn=v:0,b:0,k:0,chk:0,focus:202,drop:0/0,menu:0,text:/
combo.altk=v:0,b:0,k:1,chk:1,focus:102,drop:0/0,menu:0,text:/
combo.altf=v:0,b:0,k:0,chk:0,focus:e200,drop:0/0,menu:0,text:/
combo.altc=v:0,b:0,k:0,chk:0,focus:201,drop:0/0,menu:0,text:/
combo.alta=v:0,b:0,k:0,chk:0,focus:e200,drop:0/0,menu:1,text:/
combo.altx=v:0,b:0,k:0,chk:0,focus:e200,drop:0/0,menu:1,text:/
combo.v=v:0,b:0,k:0,chk:0,focus:e200,drop:0/0,menu:0,text:/v
combo.k=v:0,b:0,k:0,chk:0,focus:e200,drop:0/0,menu:0,text:/k
combodrop.altv=v:1,b:0,k:0,chk:0,focus:e200,drop:0/1,menu:0,text:/
combodrop.altn=v:0,b:0,k:0,chk:0,focus:202,drop:0/0,menu:0,text:/
combodrop.altk=v:0,b:0,k:1,chk:1,focus:102,drop:0/0,menu:0,text:/
combodrop.altf=v:0,b:0,k:0,chk:0,focus:e200,drop:0/0,menu:0,text:/
combodrop.altc=v:0,b:0,k:0,chk:0,focus:201,drop:0/0,menu:0,text:/
combodrop.alta=v:0,b:0,k:0,chk:0,focus:e200,drop:0/1,menu:1,text:/
combodrop.altx=v:0,b:0,k:0,chk:0,focus:e200,drop:0/1,menu:1,text:/
combodrop.v=v:0,b:0,k:0,chk:0,focus:e200,drop:0/1,menu:0,text:/v
combodrop.k=v:0,b:0,k:0,chk:0,focus:e200,drop:0/1,menu:0,text:/k
button.altv=v:1,b:0,k:0,chk:0,focus:101,drop:0/0,menu:0,text:/
button.altn=v:0,b:0,k:0,chk:0,focus:202,drop:0/0,menu:0,text:/
button.altk=v:0,b:0,k:1,chk:1,focus:102,drop:0/0,menu:0,text:/
button.altf=v:0,b:0,k:0,chk:0,focus:e200,drop:0/0,menu:0,text:/
button.altc=v:0,b:0,k:0,chk:0,focus:201,drop:0/0,menu:0,text:/
button.alta=v:0,b:0,k:0,chk:0,focus:101,drop:0/0,menu:1,text:/
button.altx=v:0,b:0,k:0,chk:0,focus:101,drop:0/0,menu:1,text:/
button.v=v:1,b:0,k:0,chk:0,focus:101,drop:0/0,menu:0,text:/
button.k=v:0,b:0,k:1,chk:1,focus:102,drop:0/0,menu:0,text:/
check.altv=v:1,b:0,k:0,chk:0,focus:102,drop:0/0,menu:0,text:/
check.altn=v:0,b:0,k:0,chk:0,focus:202,drop:0/0,menu:0,text:/
check.altk=v:0,b:0,k:1,chk:1,focus:102,drop:0/0,menu:0,text:/
check.altf=v:0,b:0,k:0,chk:0,focus:e200,drop:0/0,menu:0,text:/
check.altc=v:0,b:0,k:0,chk:0,focus:201,drop:0/0,menu:0,text:/
check.alta=v:0,b:0,k:0,chk:0,focus:102,drop:0/0,menu:1,text:/
check.altx=v:0,b:0,k:0,chk:0,focus:102,drop:0/0,menu:1,text:/
check.v=v:1,b:0,k:0,chk:0,focus:102,drop:0/0,menu:0,text:/
check.k=v:0,b:0,k:1,chk:1,focus:102,drop:0/0,menu:0,text:/
desk.start=1,colors:1,advanced:1,thread:1,process:1,attach:1
desk.before=focus:ComboBox(colors),windows:[Display Properties]
desk.altv=focus:ComboBox(colors),windows:[Display Properties]
desk.altd=focus:Button,windows:[Cirrus Logic Properties][Display Properties]
done=1
'''.strip().splitlines()


def normal(line: str) -> str:
    """The part of a line both systems share. RUNDLL32's focus, read with
    AttachThreadInput, is left out: Neo98 does not join the input state of
    two threads (docs/KNOWN-GAPS.md). The display adapter has another name."""
    if not line.startswith('desk.') or line.startswith('desk.start='):
        return line
    name, _, rest = line.partition('=')
    windows = rest.split('windows:', 1)[1]
    titles = ['adapter' if t.endswith(' Properties') and t != 'Display Properties' else t
              for t in windows.strip('[]').split('][') if t]
    return f'{name}=windows:' + ','.join(sorted(titles))


def main():
    if win98_c.kernel_version(win98_c.use_pristine()) < (4, 10):
        print('SKIP: measured in Windows 98 SE only')
        return 77
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('sheet-mnemonic')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    if win98_c.journal(pristine).is_file():
        shutil.copy2(win98_c.journal(pristine), out / 'c.registry')
    shell_fixture.build('sheet_mnemonic_fixture.c', drive / 'SHEETMN.EXE', ('kernel32', 'user32', 'gdi32', 'comctl32'))
    (drive / 'SHEETMN').mkdir()
    (drive / 'SHEETMN' / 'DESK').write_bytes(b'')
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='180',
               NEO98_KEYMAP='US', NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\SHEETMN.EXE', '--quiet',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports')],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=300)
    written = win98_c.path('C:\\SHEETMN\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    reports = sorted(p.name for p in (out / 'reports').glob('*')) if (out / 'reports').is_dir() else []
    checks = {}
    for i, want in enumerate(map(normal, EXPECTED)):
        have = normal(got[i]) if i < len(got) else None
        checks[want + ('' if have == want else f'\n      got {have}')] = have == want
    checks[f'no more lines than in Windows ({len(got)} of {len(EXPECTED)})'] = len(got) == len(EXPECTED)
    checks['no crash report' if not reports else f'no crash report\n      got {", ".join(reports)}'] = not reports
    for check, passed in checks.items():
        if not passed or '-v' in sys.argv:
            print('ok  ' if passed else 'FAIL', check, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt')
    print(f'sheet mnemonic host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
