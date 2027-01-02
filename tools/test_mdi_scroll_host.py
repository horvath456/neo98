#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The scroll bars of an MDI client in the host: a client created with
WS_HSCROLL or WS_VSCROLL shows them when a child reaches past its area, and
they move the children as Windows 98 SE does (tools/mdi_scroll_fixture.c,
measured there under QEMU: tools/mdi_scroll_windows98.txt)."""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import fixture_lines  # noqa: E402

REFERENCE = Path(__file__).resolve().parent / 'mdi_scroll_windows98.txt'
# What Neo98 has otherwise, and why it may stay: step -> line there, line here.
GAPS = {
    # Right after a change of the bars Windows 98 still has the page of the
    # area before it, until the next scrolling; Neo98 has that of the area now.
    'past the lower edge': ('down 0 57 45 0', 'down 0 57 47 0'),
    'out: arrange the icons': ('down 0 57 45 0', 'down 0 57 47 0'),
    'out: the next': ('down 0 57 45 0', 'down 0 57 47 0'),
    'one (again)': ('down 0 57 47 0', 'down 0 57 45 0'),
    'one bar only: past the lower edge': ('down 0 57 45 0', 'down 0 57 47 0'),
    'one (again) (again)': ('across 0 61 62 0', 'across 0 59 60 0'),
    'the other bar only: past the right edge': ('across 0 75 60 0', 'across 0 75 62 0'),
    # The measured program had not come to the foreground yet, and only the
    # active frame hands the turn on when a child is minimized.
    'minimized': ('top two active one', 'top two active two'),
}


def steps(lines):
    """Step -> its lines."""
    found, name = {}, ''
    for line in lines:
        if line.startswith('step '):
            name = line[5:]
            while name in found:
                name += ' (again)'
            found[name] = []
        elif name and line not in ('done', 'MEASURE_DONE'):
            found[name].append(line)
    return found


def main():
    want = steps(REFERENCE.read_text().splitlines())
    lines, out = fixture_lines.run('mdi-scroll', 'mdi_scroll_fixture.c', 'MDISCROL.EXE', 'C:\\MDISCROL.TXT',
                                   desktop='640x480', deadline=200, no_build='--no-build' in sys.argv)
    have = steps(lines)
    checks = {'the program ran to its end': bool(lines) and 'done' in lines}
    for name, expected in want.items():
        there, here = GAPS.get(name, ('', ''))
        expected = [here if line == there else line for line in expected]
        got = have.get(name, [])
        wrong = [(a, b) for a, b in zip(expected + ['nothing'] * len(got), got + ['nothing'] * len(expected))
                 if a != b]
        for a, b in wrong[:3]:
            print(f'  {name}: {a} (Neo98: {b})', flush=True)
        checks[f'{name}: {len(expected)} lines as in Windows 98 SE'] = not wrong
    return fixture_lines.report('mdi scroll host', checks, out)


if __name__ == '__main__':
    sys.exit(main())
