#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The password of a screen saver.

tools/saver_password_fixture.c sets the password of Flying Windows with
"/a" (the Change button of Display Properties: MPR's dialog, then "The
password has been successfully changed"), switches on ScreenSaveUsePassword,
starts the saver with "/s", moves the pointer and answers PASSWORD.CPL's box
first with a wrong password, then with the right one. Measured with the same
program in Windows 98 SE under QEMU (WINDOWS98, the lines without the state
of SPI_GETSCREENSAVERRUNNING, which tools/test_saver_running_host.py
compares). The password is
stored as ScreenSave_Data, the hex of its capitals in the saver's cipher;
the box of the saver takes what is typed in capitals too, its field has
ES_UPPERCASE, and USER turns every text such a field takes in, typed or set,
to capitals. Neo98's edit had no ES_UPPERCASE: the right password was
refused, "The password that you typed is not correct", and the saver never
let the user back.

    build/analysis-venv/bin/python tools/test_saver_password_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == "__main__":
    import shutil as _shutil, sys as _sys
    if _sys.platform != "linux":
        print("SKIP: this test requires the Linux host")
        _sys.exit(77)
    if not _shutil.which("i686-w64-mingw32-gcc"):  # the fixture is built with it; docs/BUILDING.md
        print("SKIP: needs i686-w64-mingw32-gcc")
        _sys.exit(77)

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import fixture_lines  # noqa: E402

WINDOWS98 = [
    'change dialog "Change Password" owner=SaverOwner',
    'change control Static 201 50000000 "&New password:"',
    'change control Edit 52 500100a0 ""',
    'change control Static 202 50000000 "Con&firm new password:"',
    'change control Edit 53 500100a0 ""',
    'change control Edit 51 580100a0 ""',
    'change control Button 1 50010001 "OK"',
    'change control Button 2 50010000 "Cancel"',
    'change control Static 103 50020000 "Change password for Windows Screen Saver"',
    'change box "Microsoft Windows": "The password has been successfully changed."',
    'change ended=0',
    'change value ScreenSave_Data 3 30394143333500',
    'change value ScreenSaveUsePassword none',
    'verify dialog "Windows Screen Saver" owner=WindowsScreenSaverClass',
    'verify control Static 65535 50020000 "&Type your screen saver password:"',
    'verify control Edit 403 500100a8 ""',
    'verify control Button 1 50010001 "OK"',
    'verify control Button 2 50010000 "Cancel"',
    'verify box "Passwords": "The password that you typed is not correct. Try typing it again."',
    'verify the dialog stays',
    'done',
]


def main():
    lines, out = fixture_lines.run('saver-password', 'saver_password_fixture.c', 'SSPWD.EXE', 'C:\\SSPWD\\OUT.TXT',
                                   libraries=('gdi32', 'advapi32'), deadline=150, no_build='--no-build' in sys.argv)
    have = [line for line in lines if 'running=' not in line and line != 'MEASURE_DONE']
    checks = {}
    for i, want in enumerate(WINDOWS98):
        got = have[i] if i < len(have) else 'nothing'
        checks[f'{want}' + ('' if got == want else f' (Neo98: {got})')] = got == want
    return fixture_lines.report('saver password host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
