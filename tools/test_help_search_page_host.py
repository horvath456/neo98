#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Windows Help: the Search page after the Index page.

HH.EXE shows WINDOWS.CHM; the Index tab is clicked, then the Search tab.
The Index page's list has no WS_CLIPSIBLINGS and lies over the tab control,
which has it and is above it in the order of the siblings; the Search page's
edit and button lie below the tab control. Windows repaints the page: the
list's area shows the tab control's body, and the edit and the button show
over it. Neo98 kept two rows of the list there: hiding the list invalidated
nothing in the siblings it had painted over (their visible regions did not
change), and the native edit and button, drawn at once, would have ended
under the tab control's later paint.

    build/analysis-venv/bin/python tools/test_help_search_page_host.py [--no-build]
"""
from __future__ import annotations
if __name__ == '__main__':
    import sys as _sys
    if _sys.platform != 'linux':
        print('SKIP: this test requires the Linux host')
        _sys.exit(77)

import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402
from test_device_manager_host import host  # noqa: E402
from test_wheel_host import Steps  # noqa: E402


def pixels(path):
    """A binary PPM (P6): width, height and the rows of RGB triples."""
    data = Path(path).read_bytes()
    parts = data.split(maxsplit=4)
    width, height = int(parts[1]), int(parts[2])
    body = parts[4][-width * height * 3:]
    return width, height, body


def main():
    pristine = win98_c.use_pristine()
    journal = win98_c.journal(pristine)
    out = neo98.output_directory('help-search-page')
    out.mkdir(parents=True, exist_ok=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    # The tabs of the navigation pane, relative to the window: Index at
    # 79,83, Search at 126,83. The first use of Index prepares its list.
    steps = Steps('HH Parent', 6.0)
    steps.add('click=79,83@HH Parent', 12.0).add('click=126,83@HH Parent', 4.0)
    steps.add('tops=1', 0.5).add('shot={out}/search.ppm', 0.5)
    code, text, run = host(binary, out, 'hh', 'C:\\WINDOWS\\HH.EXE', 'HH.EXE windows.chm', steps.steps,
                           int(steps.time) + 40, pristine, journal)
    checks = {}
    frame = re.search(r'NEO98 HOST top id=\w+ visible=1 frame=(-?\d+),(-?\d+),\d+,\d+ .*class=HH Parent', text)
    shot = run / 'search.ppm'
    if frame and shot.exists():
        x0, y0 = int(frame.group(1)), int(frame.group(2))
        width, height, body = pixels(shot)

        def at(x, y):
            i = ((y0 + y) * width + x0 + x) * 3
            return tuple(body[i:i + 3])
        # Where the Index list's rows were, between the button row and the
        # label: the body of the tab control.
        rows = [at(x, y) for y in range(152, 175) for x in range(16, 130)]
        checks['the Index list left no rows on the Search page'] = all(p == (192, 192, 192) for p in rows)
        checks['the Search page\'s edit shows (white)'] = at(60, 127) == (255, 255, 255)
        button = [at(x, y) for y in range(150, 164) for x in range(140, 205)]
        checks['the List Topics button shows (its text)'] = any(p == (0, 0, 0) for p in button)
    else:
        checks['the window and the screenshot'] = False
    checks['no crash'] = code == 0 and 'CRASHREPORT' not in text
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    print(f'help search page host: {sum(checks.values())} of {len(checks)} checks passed; {run / "log.txt"}')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
