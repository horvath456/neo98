#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""A flip with DDFLIP_NOVSYNC keeps the clock of the display, whatever its rate.

Expendable flips with DDFLIP_NOVSYNC without looking at the caps, and its
menu counts a thousand frames until the demo begins: a second when the flag
took the retrace away, about ten on a machine of the game's time. The driver
does not report DDCAPS2_FLIPNOVSYNC, and 120 such flips take the two seconds
they take at 60 pictures a second. With --refresh-rate 120 (View > Refresh
rate, docs/DISPLAY-MODE.md) they take one, DirectDraw names 120 Hz, and the
vertical blank comes as often.

Run through a shared serial test lock with an already built host.
"""
if __name__ == '__main__':
    import shutil as _shutil, sys as _sys
    _missing = [_t for _t in ['i686-w64-mingw32-gcc'] if not _shutil.which(_t)]
    if _missing:  # this test builds its fixture with them; docs/BUILDING.md
        print('SKIP: needs ' + ', '.join(_missing))
        _sys.exit(77)
import os
import re
import shutil
import subprocess
import native_app
from ui_clipboard_test_support import ROOT, machine, host

FLIPNOVSYNC = 0x00400000


def main():
    out = ROOT / 'build/ddraw-flip-pace'
    out.mkdir(parents=True, exist_ok=True)
    exe = out / 'FLIPPACE.EXE'
    subprocess.run(['i686-w64-mingw32-gcc', str(ROOT / 'tools/ddraw_flip_pace_fixture.c'),
                    '-O1', '-ffreestanding', '-fno-builtin', '-nostdlib', '-Wl,-e,_mainCRTStartup', '-mwindows',
                    '-lddraw', '-luser32', '-lkernel32', '-o', str(exe)], check=True)
    for cpu in native_app.test_engines():
        if shutil.disk_usage(ROOT).free < 8 * 1024**3:
            raise RuntimeError('STOP: fewer than 8 GiB free')
        os.environ['NEO98_CPU'] = cpu
        folder = out / cpu
        reports = {}
        try:
            with machine(folder) as drive:
                for rate, options in ((60, ()), (120, ('--refresh-rate', '120'))):
                    log = host(folder, drive, r'E:\FLIPPACE.EXE', seconds=20,
                               extra=('--drive-readonly', 'E=' + str(out), *options))
                    assert 'NEO98 HOST exited code=0 ' in log, log[-3000:]
                    written = next(drive.glob('[Ff][Ll][Ii][Pp][Pp][Aa][Cc][Ee].[Tt][Xx][Tt]'))
                    reports[rate] = written.read_text()
                    written.unlink()
        finally:
            (folder / 'c.registry').unlink(missing_ok=True)
        usual, faster = (check(cpu, rate, report) for rate, report in reports.items())
        # A wait for the end of a blank that wakes too late takes one picture
        # more, at every rate; so the rates are compared with each other.
        for what, before, after in zip(('flips', 'vertical blanks'), usual, faster):
            assert after < before * 3 // 4, f'{what}: {before} ms at 60 Hz, {after} ms at 120 Hz'


def check(cpu, rate, report):
    found = re.fullmatch(r'caps2=([0-9a-f]{8}) frames=(\d+) ms=(\d+) novsync=([01]) hz=(\d+) blanks=(\d+)\s*', report)
    assert found, report
    caps2, frames, elapsed, novsync = int(found[1], 16), int(found[2]), int(found[3]), found[4] == '1'
    hertz, blanks = int(found[5]), int(found[6])
    # DirectX 3 (Windows 95 OSR2) has no DDFLIP_NOVSYNC; there the fixture
    # flips with DDFLIP_WAIT alone, and the same pace says that a flip
    # waits for the retrace.
    how = 'DDFLIP_NOVSYNC' if novsync else 'DDFLIP_WAIT (no DDFLIP_NOVSYNC in this DirectDraw)'
    assert not caps2 & FLIPNOVSYNC, f'the driver reports DDCAPS2_FLIPNOVSYNC: {caps2:08x}'
    assert hertz == rate, f'DirectDraw names {hertz} Hz at {rate}'
    # A loaded machine only makes both slower.
    for what, took in ((f'flips with {how}', elapsed), ('vertical blanks', blanks)):
        assert took >= frames * 1000 // rate * 9 // 10, f'{frames} {what} took {took} ms at {rate} Hz'
    print(cpu, f'PASS {rate} Hz: {frames} flips with {how} in {elapsed} ms, {frames} vertical blanks in {blanks} ms, '
               f'caps2 {caps2:08x}', flush=True)
    return elapsed, blanks


if __name__ == '__main__':
    main()
