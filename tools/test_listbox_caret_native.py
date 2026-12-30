#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check listbox focus callbacks, redraw suppression and pixels after reentrant moves."""
import subprocess

from native_app import ROOT, build_fast, neo98
from ui_clipboard_test_support import fixture
import win98_c

IMPORTS = {
    'KERNEL32': {'GetModuleHandleA': 4, 'ExitProcess': 4},
    'USER32': {'RegisterClassA': 4, 'CreateWindowExA': 48, 'DefWindowProcA': 16,
               'SendMessageA': 16, 'SetFocus': 4, 'GetFocus': 0, 'UpdateWindow': 4,
               'GetDC': 4, 'ReleaseDC': 8, 'DrawFocusRect': 8, 'FillRect': 12},
    'GDI32': {'GetStockObject': 4, 'GetPixel': 12},
}


def main():
    win98_c.use_pristine()
    out = ROOT / 'build/listbox-caret'
    exe = fixture(out, ROOT / 'tools/listbox_caret_fixture.c', IMPORTS)
    runner = build_fast('probe_application.cpp', 'neo98-listbox-check')
    result = subprocess.run([runner, exe, win98_c.system_font(), '--system-tree', win98_c.FOLDER,
                             '--exe', rf'E:\{exe.name}', '--drive-readonly', 'E=' + str(out),
                             '--no-registry-file', '--registry-hives'],
                            capture_output=True, text=True, timeout=60, env=neo98.tool_environment())
    log = result.stdout + result.stderr
    (out / 'runner.log').write_text(log)
    summary = next((line for line in log.splitlines() if line.startswith('PROBE started=')), '')
    assert result.returncode == 0 and 'state=2 code=0 ' in summary, summary or log[-2000:]
    print('LISTBOX CARET PASS')


if __name__ == '__main__':
    main()
