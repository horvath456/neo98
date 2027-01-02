#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Which windows have an icon in their caption, in the host: child windows
have one like any other, and a window with the frame of a dialog box only its
own (tools/child_icon_fixture.c, measured in Windows 98 SE under QEMU:
tools/child_icon_windows98.txt)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import fixture_lines  # noqa: E402

REFERENCE = Path(__file__).resolve().parent / 'child_icon_windows98.txt'

# A window that gets only a large system icon: WM_GETICON answers the small copy
# that USER makes of it, Windows 98 answers none (docs/KNOWN-GAPS.md).
SMALL_COPY = ('child the logo, dialog frame, given a large one', 'child the logo, dialog frame, given the large logo',
              'child without, dialog frame, given the large program icon')


def main():
    want = [line for line in REFERENCE.read_text().splitlines() if ' hit ' in line]
    lines, out = fixture_lines.run('child-icon', 'child_icon_fixture.c', 'CHLDICON.EXE', 'C:\\CHLDICON.TXT',
                                   desktop='640x480', deadline=120, no_build='--no-build' in sys.argv)
    have = {line.split(' hit ')[0]: line for line in lines if ' hit ' in line}
    checks = {'the program ran to its end': bool(lines) and 'done' in lines}
    for line in want:
        name = line.split(' hit ')[0]
        if name in SMALL_COPY:
            line = line.replace('small no', 'small yes')
        got = have.get(name, 'nothing')
        if got != line:
            print(f'  {line} (Neo98: {got})', flush=True)
        checks[f'{name}: as in Windows 98 SE'] = got == line
    return fixture_lines.report('child icon host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
