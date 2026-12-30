#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What a WH_CBT hook sees when a window is made, and the default button of
a dialog and of an MB_OK box while it is inactive.

tools/cbt_create_fixture.c makes windows of a class of its own (by name and
by atom; overlapped, overlapped without caption, popup, tool window, child),
of the classes of the system by name, a dialog from a template (each control
class by ordinal, by name, the program's class) and an MB_OK box, and writes
what its CBT hook, its window procedure and GetWindowLong see. EXPECTED is
the same program in Windows 95 OSR2; Windows 98 SE answers every line the
same (both measured again with the ComboLBox atom named).

- The hook finds the class as the program named it; the dialog manager names
  the dialog's own class and the classes of a template given by ordinal by
  their atoms (also in the message box). Neo98 gave every class by name.
- USER adds WS_CLIPSIBLINGS to a window of the top level, and WS_CAPTION to
  an overlapped one, after the hook: neither lpcs->style nor GetWindowLong
  show them there. Neo98 added them before.
- The dialog manager gives every dialog of a module that expects 4.0
  DS_3DLOOK, and a combo box named by its ordinal WS_EX_CLIENTEDGE without
  WS_BORDER.
- A dialog that loses the activation takes BS_DEFPUSHBUTTON from every push
  button; the activation gives it to the push button with the focus, or else
  to the button of DM_GETDEFID. An MB_OK box keeps IDOK as its default id
  after its button became IDCANCEL, so the button shows the default frame
  only while the box is active. Neo98 renumbered the default id too and
  left the frames as they were on a deactivation.

- The combo box makes its list (class ComboLBox) through CreateWindowEx
  with the class's atom: the hook sees it between the box's own line and
  the end of the box (style 54808041h asked for, 44808041h in GetWindowLong,
  WS_EX_TOOLWINDOW, id 1000), in Windows 95 and 98 alike. Neo98 made the
  list past the hook.
- A CBS_DROPDOWN or CBS_SIMPLE box makes its field (class Edit) the same
  way after its list: style 50000300h asked for (WS_CHILD, WS_VISIBLE,
  ES_NOHIDESEL and ES_COMBOBOX), 40000300h in GetWindowLong, no extended
  style, id 1001; the list of CBS_SIMPLE asks for 54008041h with
  WS_EX_CLIENTEDGE. Neo98 made the field past the hook.

The atoms of the classes are numbers of each system; the lines name them by
the class whose atom they are (the "atoms" line of the same run, which names
ComboLBox's atom by the list of a CBS_SIMPLE box).

    build/analysis-venv/bin/python tools/test_cbt_create_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    if not _shutil.which('i686-w64-mingw32-gcc'):  # the fixture is built with it; docs/BUILDING.md
        print('SKIP: needs i686-w64-mingw32-gcc')
        _sys.exit(77)

import os
import re
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402

EXPECTED = r'''
atom=49502,find=0
overlapped.cbt="CbtOwn",style=00cf0000,ex=00000100,get=00cf0000,id=0,classname=CbtOwn
overlapped.nccreate="CbtOwn",style=00cf0000,ex=00000100,get=04cf0000
overlapped.create="CbtOwn",style=00cf0000,ex=00000100,get=04cf0000
overlapped.after=made,style=04cf0000,ex=00000100
overlapped0.cbt="CbtOwn",style=00000000,ex=00000000,get=00000000,id=0,classname=CbtOwn
overlapped0.nccreate="CbtOwn",style=00000000,ex=00000000,get=04c00000
overlapped0.create="CbtOwn",style=00000000,ex=00000000,get=04c00000
overlapped0.after=made,style=04c00000,ex=00000100
popup.cbt="CbtOwn",style=80800000,ex=00000000,get=80800000,id=0,classname=CbtOwn
popup.nccreate="CbtOwn",style=80800000,ex=00000000,get=84800000
popup.create="CbtOwn",style=80800000,ex=00000000,get=84800000
popup.after=made,style=84800000,ex=00000000
popupclip.cbt="CbtOwn",style=84000000,ex=00000000,get=84000000,id=0,classname=CbtOwn
popupclip.nccreate="CbtOwn",style=84000000,ex=00000000,get=84000000
popupclip.create="CbtOwn",style=84000000,ex=00000000,get=84000000
popupclip.after=made,style=84000000,ex=00000000
tool.cbt="CbtOwn",style=80c00000,ex=00000180,get=80c00000,id=0,classname=CbtOwn
tool.nccreate="CbtOwn",style=80c00000,ex=00000180,get=84c00000
tool.create="CbtOwn",style=80c00000,ex=00000180,get=84c00000
tool.after=made,style=84c00000,ex=00000180
child.cbt="CbtOwn",style=50000000,ex=00000000,get=40000000,id=5,classname=CbtOwn
child.nccreate="CbtOwn",style=50000000,ex=00000000,get=40000000
child.create="CbtOwn",style=50000000,ex=00000000,get=40000000
child.after=made,style=50000000,ex=00000000
childclip.cbt="CbtOwn",style=44000000,ex=00000000,get=44000000,id=6,classname=CbtOwn
childclip.nccreate="CbtOwn",style=44000000,ex=00000000,get=44000000
childclip.create="CbtOwn",style=44000000,ex=00000000,get=44000000
childclip.after=made,style=44000000,ex=00000000
atom.cbt=#49502=reg,style=80000000,ex=00000000,get=80000000,id=0,classname=CbtOwn
atom.nccreate=#49502=reg,style=80000000,ex=00000000,get=84000000
atom.create=#49502=reg,style=80000000,ex=00000000,get=84000000
atom.after=made,style=84000000,ex=00000000
button.cbt="BUTTON",style=40000000,ex=00000000,get=40000000,id=7,classname=Button
button.after=made,style=40000000,ex=00000000
edit.cbt="Edit",style=40800000,ex=00000200,get=40800000,id=8,classname=Edit
edit.after=made,style=40800000,ex=00000200
combo.cbt="combobox",style=40000003,ex=00000000,get=40000003,id=9,classname=ComboBox
combo.cbt=#49219,style=54808041,ex=00000080,get=44808041,id=1000,classname=ComboLBox
combo.after=made,style=40000203,ex=00000000
dropdown.cbt="combobox",style=40000002,ex=00000000,get=40000002,id=10,classname=ComboBox
dropdown.cbt=#49219,style=54808041,ex=00000080,get=44808041,id=1000,classname=ComboLBox
dropdown.cbt=#49202(SysCH),style=50000300,ex=00000000,get=40000300,id=1001,classname=Edit
dropdown.after=made,style=40000202,ex=00000000
simple.cbt="combobox",style=40000001,ex=00000000,get=40000001,id=11,classname=ComboBox
simple.cbt=#49219,style=54008041,ex=00000200,get=44008041,id=1000,classname=ComboLBox
simple.cbt=#49202(SysCH),style=50000300,ex=00000000,get=40000300,id=1001,classname=Edit
simple.after=made,style=40000201,ex=00000000
dialogclass.cbt="#32770",style=80c00000,ex=00000100,get=80c00000,id=0,classname=#32770
dialogclass.after=made,style=84c00000,ex=00000100
dialogatom.cbt=#32770(#32770),style=80c00000,ex=00000100,get=80c00000,id=0,classname=#32770
dialogatom.after=made,style=84c00000,ex=00000100
atoms=Button:49194,Edit:49202,Static:49198,ListBox:49206,ScrollBar:49214,ComboBox:49224,#32770:32770,ComboLBox:49219
template.cbt=#32770(#32770),style=80c800c4,ex=00010101,get=80c800c4,id=0,classname=#32770
template.cbt=#49194(SysCP),style=50000000,ex=00000004,get=40000000,id=101,classname=Button
template.cbt=#49202(SysCH),style=50000000,ex=00000204,get=40000000,id=102,classname=Edit
template.cbt=#49198(SysBW),style=50000000,ex=00000004,get=40000000,id=103,classname=Static
template.cbt=#49206(SysMB),style=50000001,ex=00000204,get=40000001,id=104,classname=ListBox
template.cbt=#49214(SysIC),style=50000000,ex=00000004,get=40000000,id=105,classname=ScrollBar
template.cbt=#49224,style=50000003,ex=00000204,get=40000003,id=106,classname=ComboBox
template.cbt=#49219,style=54808041,ex=00000080,get=44808041,id=1000,classname=ComboLBox
template.cbt="EDIT",style=50000000,ex=00000204,get=40000000,id=107,classname=Edit
template.cbt="CbtOwn",style=50000000,ex=00000004,get=40000000,id=108,classname=CbtOwn
template.nccreate="CbtOwn",style=50000000,ex=00000004,get=40000000
template.create="CbtOwn",style=50000000,ex=00000004,get=40000000
template.cbt=#49202(SysCH),style=50000000,ex=00000004,get=40000000,id=109,classname=Edit
template.cbt=#49206(SysMB),style=50000000,ex=00000004,get=40000000,id=110,classname=ListBox
template.cbt="COMBOBOX",style=50000003,ex=00000004,get=40000003,id=111,classname=ComboBox
template.cbt=#49219,style=54808041,ex=00000080,get=44808041,id=1000,classname=ComboLBox
template.cbt=#49224,style=50000003,ex=00000204,get=40000003,id=112,classname=ComboBox
template.cbt=#49219,style=54808041,ex=00000080,get=44808041,id=1000,classname=ComboLBox
template.cbt=#49198(SysBW),style=50000000,ex=00000204,get=40000000,id=113,classname=Static
template.cbt=#49194(SysCP),style=50000000,ex=00000204,get=40000000,id=114,classname=Button
template.after=made
dlg.cancel=ok=50010001,cancel=50010000,defid=534b0001,active=1
dlg.cancel-away=ok=50010000,cancel=50010000,defid=534b0001,active=0
dlg.cancel-back=ok=50010000,cancel=50010001,defid=534b0001,active=1
dlg.field=ok=50010000,cancel=50010001,defid=534b0001,active=1
dlg.field-away=ok=50010000,cancel=50010000,defid=534b0001,active=0
dlg.field-back=ok=50010001,cancel=50010000,defid=534b0001,active=1
mb.shown=style=50030001,id=2,defid=534b0001,active=1,focus=1
mb.other=style=50030000,id=2,defid=534b0001,active=0,focus=0
mb.later=style=50030000,id=2,defid=534b0001,active=0,focus=0
mb.again=style=50030001,id=2,defid=534b0001,active=1,focus=1
mb.settled=style=50030001,id=2,defid=534b0001,active=1,focus=1
mb.front=style=50030000,id=2,defid=534b0001,active=0,focus=0
mb.back=style=50030001,id=2,defid=534b0001,active=1,focus=1
mb.end=style=50030001,id=2,defid=534b0001,active=1,focus=1
mb.result=1
done
'''


def normal(lines):
    """The lines with each atom named by its class and the program's own
    class atom as OWN."""
    atoms, own = {}, None
    for line in lines:
        if line.startswith('atoms='):
            atoms = {int(n): name for name, n in (part.rsplit(':', 1) for part in line[6:].split(','))}
        if line.startswith('atom='):
            own = int(line[5:].split(',')[0])
    def name(match):
        number = int(match.group(1))
        if number == own:
            return '#OWN'
        named = atoms.get(number, str(number))
        return named if named.startswith('#') else '#' + named
    out = []
    for line in lines:
        if line.startswith('atoms='):
            line = 'atoms=' + ','.join(sorted(atoms.values()))
        elif line.startswith('atom='):
            line = re.sub(r'^atom=\d+', 'atom=OWN', line)
        else:
            line = re.sub(r'#(\d+)(\([^)]*\))?', name, line)
        out.append(line)
    return out


def main():
    pristine = win98_c.use_pristine()
    out = neo98.output_directory('cbt-create')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run([*__import__('test_support').CLONE, f'{pristine}/.', str(drive)], check=True)
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    # Built as for the real Windows under QEMU: no SSE, subsystem 4.0.
    subprocess.run(['i686-w64-mingw32-gcc', '-Os', str(ROOT / 'tools/cbt_create_fixture.c'), '-ffreestanding',
                    '-fno-builtin', '-nostartfiles', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-march=pentium', '-mno-sse', '-mno-mmx', '-Wl,--major-subsystem-version,4',
                    '-lkernel32', '-luser32', '-lgdi32', '-o', str(drive / 'CBTC.EXE')], check=True)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='120',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU', 'NEO98_HOST_INPUT'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\CBTC.EXE', '--quiet',
                        '--system-tree', str(drive), '--drive-c', str(drive), '--registry', str(out / 'c.registry'),
                        '--crash-report-dir', str(out / 'reports')], cwd=out, env=env, stdout=log,
                       stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=240)
    written = win98_c.path('C:\\CBTC\\RESULT.TXT', drive)
    got = written.read_text(errors='replace').splitlines() if written else []
    (out / 'result.txt').write_text('\n'.join(got) + '\n')
    shutil.rmtree(drive, ignore_errors=True)
    want, mine = normal(EXPECTED.strip().splitlines()), normal(got)
    checks = {'the fixture ran to its end': 'done' in mine}
    for i, line in enumerate(want):
        if line == 'done':
            continue
        have = mine[i] if i < len(mine) else None
        label = f'{line}'
        checks[label if have == line else f'{label}\n      got {have}'] = have == line
    checks[f'no more lines than in Windows ({len(mine)} of {len(want)})'] = len(mine) == len(want)
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    if not all(checks.values()):
        print('    result:', out / 'result.txt', ' log:', out / 'log.txt')
    print(f'cbt create host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
