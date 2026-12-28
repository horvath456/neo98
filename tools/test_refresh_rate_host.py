#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""View > Refresh rate: the menu, the rate Windows gets, and the restart.

On a monitor of 144 Hz (NEO98_HOST_REFRESH) the menu lists the rates up to
144 and the monitor's own, with the check mark at 60. A choice works at once,
moves the check mark and holds through a restart from the menu. On a monitor
of 60 Hz a chosen 120 Hz is what Windows gets, while the window shows 60.

Run through a shared serial test lock with an already built host.

    build/analysis-venv/bin/python tools/test_refresh_rate_host.py
"""
import os
import re

from ui_clipboard_test_support import ROOT, machine, host

NOTEPAD = r'C:\WINDOWS\NOTEPAD.EXE'
LISTED = ['60', '75', '85', '100', '120', '144', 'monitor']


def rates(log):
    return re.findall(r'^NEO98 HOST refresh choice=(\S+) guest=(\d+) shown=(\d+) monitor=(\d+)$', log, re.M)


def menus(log):
    """The submenu each time the script listed the menu: [(action, checked)]."""
    lists = []
    for line in log.splitlines():
        found = re.match(r'NEO98 HOST menu-item View > Refresh rate > (.*) \[refresh-(\w+)\](.*)$', line)
        if not found:
            continue
        if found[2] == '60':
            lists.append([])
        lists[-1].append((found[2], '(enabled)' in found[3], found[1]))
    return lists


def main():
    out = ROOT / 'build/refresh-rate-host'
    os.environ.pop('NEO98_SETTINGS_FILE', None)
    try:
        with machine(out) as drive:
            os.environ.update(NEO98_HOST_REFRESH='144', NEO98_HOST_INPUT_ONCE='1')
            log = host(out, drive, NOTEPAD, seconds=11,
                       steps='3:menu=describe;4:menu=refresh-120;5:menu=describe;6:menu=refresh-monitor;'
                             '7:menu=refresh-75;8:menu=reboot;10:menu=describe')
            os.environ['NEO98_HOST_REFRESH'] = '60'
            slow = host(out, drive, NOTEPAD, seconds=4, steps='3:menu=describe', extra=('--refresh-rate', '120'))
    finally:
        for name in ('NEO98_HOST_REFRESH', 'NEO98_HOST_INPUT_ONCE'):
            os.environ.pop(name, None)
        (out / 'c.registry').unlink(missing_ok=True)

    lists = menus(log)
    assert len(lists) == 3, (len(lists), log[-3000:])
    assert [action for action, _, _ in lists[0]] == LISTED, lists[0]
    assert lists[0][0][2].startswith('60 Hz') and lists[0][-1][2] == 'Same as the monitor (144 Hz)', lists[0]
    # 60 before a choice, 120 after it, 75 after the restart: one mark each.
    marks = [[action for action, checked, _ in entries if checked] for entries in lists]
    assert marks == [['60'], ['120'], ['75']], marks
    print('PASS the menu lists the rates of the monitor and marks the chosen one:', marks, flush=True)

    found = rates(log)
    assert found[:3] == [('120', '120', '120', '144'), ('monitor', '144', '144', '144'), ('75', '75', '75', '144')], found
    assert found[-1] == (marks[2][0], marks[2][0], marks[2][0], '144') and log.count('NEO98 HOST restart reason=') == 1, found
    print('PASS the rate follows the choice at once and holds through the restart', flush=True)

    assert rates(slow) == [('120', '120', '60', '60')], rates(slow)
    assert [action for action, _, _ in menus(slow)[0]] == ['60', '120', 'monitor'], menus(slow)
    print('PASS 120 Hz in Windows on a monitor of 60 Hz: the window shows 60', flush=True)


if __name__ == '__main__':
    main()
