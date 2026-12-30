#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The first desktop after setup shows no wallpaper, as in Windows 98 SE.

Setup sets its own picture as the wallpaper (SUBASE.INF: 1STBOOT.BMP, a blue
tile) and RUNONCE.EXE puts the one from before back at the end of the first
boot's RunOnce pass, which the installation in QEMU ends before
(tools/win98_first_boot.py). Every desktop started from setup's drive was
blue; Windows 98 SE under QEMU shows the teal desktop after the same first
boot. The test writes the restore into a copy of the first logon's journal,
starts Explorer and waits for the desktop colour beside the icons; then it
checks that a wallpaper the user chose stays (the restore runs once and not
over a choice).

    build/analysis-venv/bin/python tools/test_first_boot_wallpaper_host.py [--no-build]
"""
from __future__ import annotations

import os
import shutil
import struct
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
import first_logon  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
import win98_c  # noqa: E402
import win98_first_boot  # noqa: E402
import win98_folder  # noqa: E402


def main():
    out = neo98.output_directory('first-boot-wallpaper')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive, registry = first_logon.clone(out / 'session')
    pristine = win98_c.FOLDER
    checks = {}
    if win98_c.kernel_version(pristine) < (4, 10):
        print('SKIP: Windows 95 restores its wallpaper otherwise')
        return 77
    records = win98_first_boot.wallpaper_records(pristine)
    values = win98_first_boot.setup_values(pristine)
    checks[f'setup asks RUNONCE for the restore: WallPaperRestore={values.get("wallpaperrestore")!r}, '
           f'WallPaper={values.get("wallpaper")!r}'] = bool(records)
    # A drive that setup made since it does this itself has the restore already.
    empty = out / 'empty.registry'
    checks['the restore is written into a journal without it'] = win98_first_boot.apply_wallpaper(pristine, empty)
    checks['the restore is in the journal of the first logon'] = \
        win98_first_boot.wallpaper_applied(registry) or win98_first_boot.apply_wallpaper(pristine, registry)
    checks['and only once'] = not win98_first_boot.apply_wallpaper(pristine, registry)
    # A journal in which the user chose a wallpaper keeps it.
    chosen = out / 'chosen.registry'
    raw = b'C:\\WINDOWS\\Black Thatch.bmp\0'
    chosen.write_bytes(win98_folder.JOURNAL_SIGNATURE + win98_folder.journal_record(
        3, win98_first_boot.DESKTOP, 'Wallpaper') + struct.pack('<II', 1, len(raw)) + raw)
    checks['a wallpaper chosen since setup stays'] = not win98_first_boot.apply_wallpaper(pristine, chosen)
    steps = ['0:wait=Shell_TrayWnd', '2:wait=700,300,008080', '3:idle=500']
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_INPUT=';'.join(steps),
               NEO98_HOST_DEADLINE='60', NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'))
    env.pop('NEO98_HOST_ATTACHED', None)
    with (out / 'host.log').open('w') as log:
        code = subprocess.run([str(binary), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'), '--system-tree',
                               '--exe', 'C:\\WINDOWS\\EXPLORER.EXE', '--drive-c', str(drive), '--registry',
                               str(registry), '--desktop', '800x600', '--crash-report-dir', str(out / 'reports')],
                              cwd=ROOT, env=env, stdout=log, stderr=subprocess.STDOUT, timeout=240).returncode
    text = (out / 'host.log').read_text(errors='replace')
    checks['the desktop is teal, not setup\'s blue picture'] = 'pixel=008080 reached' in text
    checks['no crash or failure'] = 'NEO98 HOST failed' not in text and 'CRASHREPORT' not in text
    for name, ok in checks.items():
        print(('ok  ' if ok else 'FAIL'), name)
    print(f'{sum(checks.values())}/{len(checks)} checks pass, log {out / "host.log"} (exit {code})')
    subprocess.run(['rm', '-rf', str(out / 'session')])
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    sys.exit(main())
