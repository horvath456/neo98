#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The CDs and read-only drives of the machine in a DOS session of the host.

A DOS session sees every drive Windows sees: an ISO image and a folder
mounted as CD-ROMs, and a folder mounted read-only, which it may read and
not write. The Linux host left the CDs out, so a DOS setup program on a CD
was not found, and both hosts let a DOS program write to the read-only
folder.

A batch file, started as the machine's program, copies a file from each
drive to C: and tries to write to each.

    build/analysis-venv/bin/python tools/test_dos_cdrom_host.py [--no-build]
"""
import os
import shutil
import subprocess
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

import neo98  # noqa: E402
from native_app import ROOT, build_host  # noqa: E402
from test_win98_iso import iso_bytes  # noqa: E402
import win98_c  # noqa: E402

# iso_bytes puts its files into the folder WIN98 of the image.
BATCH = r'''@echo off
type d:\win98\image.txt > c:\image.out
type e:\folder.txt > c:\folder.out
type f:\readonly.txt > c:\readonly.out
echo x > e:\new.txt
echo x > f:\new.txt
echo x > g:\new.txt
echo done > c:\done.out
exit
'''


def main():
    out = neo98.output_directory('dos-cdrom')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = ROOT / 'build/native-app/neo98-host' if '--no-build' in sys.argv else build_host()
    drive = out / 'c'
    subprocess.run(['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R',
                    str(win98_c.use_pristine().resolve()), str(drive)], check=True)
    (drive / win98_c.PRISTINE_MANIFEST).unlink(missing_ok=True)
    (drive / 'CDTEST.BAT').write_bytes(BATCH.replace('\n', '\r\n').encode())
    (out / 'disc.iso').write_bytes(iso_bytes([('IMAGE.TXT', b'from the image')]))
    for name, text in (('folder', 'from the folder'), ('readonly', 'from the read-only drive'), ('writable', '')):
        (out / name).mkdir()
        if text:
            (out / name / f'{name.upper()}.TXT').write_text(text)
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_DEADLINE='60',
               NEO98_SETTINGS_DIR=str(out / 'settings'), NEO98_LOG_DIR=str(out / 'logs'),
               NEO98_HOST_INPUT=f'0:waitfile={drive}/done.out;1:menu=quit')
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    with (out / 'log.txt').open('wb') as log:
        subprocess.run([str(binary), '-', 'C:\\WINDOWS\\FONTS\\VGAFIX.FON', '--exe', 'C:\\CDTEST.BAT',
                        '--desktop', '800x600', '--system-tree', str(drive), '--drive-c', str(drive),
                        '--registry', str(out / 'c.registry'), '--crash-report-dir', str(out / 'reports'),
                        '--cdrom', f'D={out}/disc.iso', '--cdrom', f'E={out}/folder',
                        '--drive-readonly', f'F={out}/readonly', '--drive', f'G={out}/writable'],
                       cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT, stdin=subprocess.DEVNULL, timeout=120)

    def read(name):
        path = win98_c.path(f'C:\\{name}', drive)
        return path.read_text(errors='replace').strip() if path else None

    checks = {
        'the batch file ran to its end': read('DONE.OUT') == 'done',
        f'an ISO image is a CD of the session: {read("IMAGE.OUT")}': read('IMAGE.OUT') == 'from the image',
        f'a folder is a CD of the session: {read("FOLDER.OUT")}': read('FOLDER.OUT') == 'from the folder',
        f'the read-only drive can be read: {read("READONLY.OUT")}': read('READONLY.OUT') == 'from the read-only drive',
        'nothing was written to the CD': [p.name for p in (out / 'folder').iterdir()] == ['FOLDER.TXT'],
        'nothing was written to the read-only drive': [p.name for p in (out / 'readonly').iterdir()] == ['READONLY.TXT'],
        'a writable drive was written to': 'new.txt' in [p.name.lower() for p in (out / 'writable').iterdir()],
    }
    shutil.rmtree(drive, ignore_errors=True)
    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    print(f'DOS CD-ROM host: {sum(map(bool, checks.values()))} of {len(checks)} checks passed; log {out / "log.txt"}')
    return 0 if all(checks.values()) else 1


if __name__ == '__main__':
    raise SystemExit(main())
