#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A shared section is one for the session, also where the DLL had to move.

nView of an NVIDIA driver starts in every process through a hook. In a process
where another DLL held its address its shared section was private, so that copy
created the shared heap of nView anew while the others used it, and
"rundll32 nView.dll,nViewInitialize" ended with a page fault at every start.

The fixture also checks the neighbours of that rule: a shared section nobody
may write belongs to each moved copy, another DLL of the same name shares
nothing, two DLLs at one address share with their own processes only, and the
bytes live as long as any process has the DLL. The program has a shared
section of its own, which counts its instances.

Run through a shared serial test lock with an already built host.
"""
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)
import os
import shutil
import subprocess
import native_app
from ui_clipboard_test_support import ROOT, machine, host

SOURCE = ROOT / 'tools/moved_shared_section_fixture.c'
SHARED, WRITE = 0x10000000, 0x80000000


def share(path, stamp):
    """Mark the sections shared, `.fixed` read-only; return where they lie."""
    import pefile
    image = pefile.PE(str(path))
    image.FILE_HEADER.TimeDateStamp = stamp
    for section in image.sections:
        name = section.Name.rstrip(b'\0')
        if name == b'.shared':
            section.Characteristics |= SHARED
        elif name == b'.fixed':
            section.Characteristics = (section.Characteristics | SHARED) & ~WRITE
    layout = {section.Name.rstrip(b'\0'): (section.VirtualAddress, section.Characteristics) for section in image.sections}
    assert layout[b'.shared'][1] & (SHARED | WRITE) == SHARED | WRITE, layout
    movable = image.OPTIONAL_HEADER.DATA_DIRECTORY[5].Size
    image.write(str(path))
    image.close()
    return layout, movable


def dll(path, value):
    """The DLL with `value` in its data."""
    path.parent.mkdir(parents=True, exist_ok=True)
    subprocess.run(['i686-w64-mingw32-gcc', str(SOURCE), '-O1', '-nostartfiles', '-shared', f'-DBUILD_DLL={value}',
                    '-Wl,--entry,_DllMain@12', '-Wl,--image-base,0x10000000', '-Wl,--dynamicbase', '-lkernel32',
                    '-o', str(path)], check=True)
    layout, movable = share(path, 0x35000000 + value)
    assert movable, 'the DLL has no relocations'
    return layout


def main():
    out = ROOT / 'build/moved-shared-section'
    out.mkdir(parents=True, exist_ok=True)
    layouts = [dll(out / name, value) for name, value in
               (('MOVSHARE.DLL', 1), ('OTHER/MOVSHARE.DLL', 2), ('MOVBLOCK.DLL', 3))]
    assert layouts[0] == layouts[1] == layouts[2], layouts
    exe = out / 'MOVSHARE.EXE'
    subprocess.run(['i686-w64-mingw32-gcc', str(SOURCE), '-O1', '-ffreestanding', '-fno-builtin', '-nostdlib',
                    '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32', '-o', str(exe)], check=True)
    share(exe, 0x35000010)
    for cpu in native_app.test_engines():
        if shutil.disk_usage(ROOT).free < 8 * 1024**3:
            raise RuntimeError('STOP: fewer than 8 GiB free')
        os.environ['NEO98_CPU'] = cpu
        folder = out / cpu
        try:
            with machine(folder) as drive:
                log = host(folder, drive, r'E:\MOVSHARE.EXE', seconds=40, extra=('--drive-readonly', 'E=' + str(out)))
        finally:
            (folder / 'c.registry').unlink(missing_ok=True)
        ended = [line for line in log.splitlines() if 'NEO98 HOST exited' in line]
        assert ended and 'exited code=0' in ended[-1], '\n'.join(ended) + '\n' + log[-3000:]
        print(cpu, 'PASS', flush=True)


if __name__ == '__main__':
    main()
