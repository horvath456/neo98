#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A process loads more than 128 DLLs, and frees and loads them again.

Ulead Photo Explorer 7 of an old installation keeps its file formats, video
codecs and the compression drivers of Windows loaded. With the shell running
that was more than the 128 places of the module table, so the format of the
picture did not load any more and the viewer stayed empty.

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

COUNT = 300


def main():
    out = ROOT / 'build/module-table'
    out.mkdir(parents=True, exist_ok=True)
    source = str(ROOT / 'tools/module_table_fixture.c')
    common = ['i686-w64-mingw32-gcc', source, '-O1', '-ffreestanding', '-fno-builtin', '-nostdlib', f'-DCOUNT={COUNT}']
    subprocess.run([*common, '-DBUILD_DLL', '-shared', '-Wl,--entry,_DllMain@12', '-Wl,--kill-at',
                    '-o', str(out / 'M000.DLL')], check=True)
    for number in range(1, COUNT):
        shutil.copyfile(out / 'M000.DLL', out / f'M{number:03d}.DLL')
    subprocess.run([*common, '-Wl,-e,_mainCRTStartup', '-mwindows', '-luser32', '-lkernel32',
                    '-o', str(out / 'MODTABLE.EXE')], check=True)
    for cpu in native_app.test_engines():
        if shutil.disk_usage(ROOT).free < 8 * 1024**3:
            raise RuntimeError('STOP: fewer than 8 GiB free')
        os.environ['NEO98_CPU'] = cpu
        folder = out / cpu
        try:
            with machine(folder) as drive:
                log = host(folder, drive, r'E:\MODTABLE.EXE', seconds=240, extra=('--drive-readonly', 'E=' + str(out)))
        finally:
            (folder / 'c.registry').unlink(missing_ok=True)
        ended = [line for line in log.splitlines() if 'NEO98 HOST exited' in line]
        assert ended and 'exited code=0' in ended[-1], '\n'.join(ended) + '\n' + log[-3000:]
        print(cpu, 'PASS', COUNT, 'DLLs twice', flush=True)


if __name__ == '__main__':
    main()
