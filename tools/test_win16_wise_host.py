#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Two 16-bit programs of the Wise installer system start, show their first
window and close again, without installing or removing anything.

ATTSETUP.EXE (Program Files\\Online Services\\AT&T, part of Windows 98 SE)
is a Wise installer: it writes its engine WISE0001.DLL into the Windows
folder and loads it, the engine looks up GetVDMPointer32W of KERNEL by name
and hands its strings to KERNEL32 through it, looks its own functions up by
its instance, unpacks the sign-up program into the temporary folder and
starts it, and that one opens the sign-up page in Internet Explorer. The
test waits for that window and closes it.

Unwise.exe is Wise's uninstaller, here the one of a game installed in the
live drive C: (Wonderland; copied into a private session, as
tools/test_organic_art_host.py does with Plus! 98; that half is skipped
without it). It loads CTL3D, whose subclass of a dialog reads the dialog's
procedure with GetWindowLong(DWL_DLGPROC) and calls it for WM_CTLCOLOR. The
test waits for the first page of the wizard and cancels it (Cancel, then Yes
in the question that follows); the program then ends.

Before Neo98 answered DWL_DLGPROC with the far pointer of the program's
procedure, both programs jumped to the mark Neo98 keeps for it on the
32-bit side (7101:0008 and 7101:000F) and ended with a fault; ATTSETUP then
said "Could not load the DLL library ." until GetProcAddress knew the names
and took instances, and GetVDMPointer32W read its arguments right
(docs/WIN16-WINDOWS.md, tools/test_win16_installer_entries_host.py).

    build/analysis-venv/bin/python tools/test_win16_wise_host.py [--no-build]

Logs and screenshots in build/win16-wise/.
"""
import argparse
import hashlib
import os
from pathlib import Path
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path[:0] = [str(ROOT), str(ROOT / 'tools')]
import first_logon  # noqa: E402
from game_repertoire import BUTTON_NAMES  # noqa: E402
import win98_c  # noqa: E402

ATTSETUP = Path('Program Files/Online Services/AT&T')
WONDERLAND = Path('Program Files/Wonderland')


def either(name):
    """A button by its English or its German name ("A|B" to the host)."""
    return f'{name}|{BUTTON_NAMES["DE"][name]}'


def digest(folder):
    """The names and contents of the files of a folder."""
    result = {}
    for path in sorted(Path(folder).rglob('*')):
        if path.is_file() and not path.name.startswith('.'):
            result[str(path.relative_to(folder)).upper()] = hashlib.sha256(path.read_bytes()).hexdigest()
    return result


def run(host, out, name, program, steps, drive, registry, source):
    log_path = out / f'{name}.log'
    env = dict(os.environ, SDL_VIDEODRIVER='dummy', SDL_AUDIODRIVER='dummy', NEO98_HOST_INPUT=';'.join(steps),
               NEO98_HOST_DEADLINE='120', NEO98_SETTINGS_DIR=str(out / 'settings'),
               NEO98_LOG_DIR=str(out / 'logs'))
    for key in ('NEO98_HOST_ATTACHED', 'NEO98_HOST_MENU'):
        env.pop(key, None)
    with log_path.open('wb') as log:
        process = subprocess.Popen([str(host), '-', str(ROOT / 'build/generated/notepad-fixedsys.fnt'),
                                    '--system-tree', str(source), '--drive-c', str(drive), '--registry',
                                    str(registry), '--exe', program, '--quiet',
                                    '--crash-report-dir', str(out / 'reports' / name)],
                                   cwd=out, env=env, stdout=log, stderr=subprocess.STDOUT,
                                   stdin=subprocess.DEVNULL)
        try:
            process.wait(timeout=240)
        except subprocess.TimeoutExpired:
            process.terminate()
            process.wait(timeout=20)
    return log_path.read_bytes().decode('latin-1')


def common(text):
    return {
        'no fault box': 'FAULT BOX' not in text,
        'no crash report': 'CRASHREPORT' not in text and 'Unhandled CPU exception' not in text,
        'it ended by itself with exit code 0': 'NEO98 HOST exited code=0' in text and 'deadline' not in text,
    }


def main():
    p = argparse.ArgumentParser()
    # The uninstaller belongs to a program installed in the live drive C:.
    p.add_argument('--source-drive', type=Path, default=win98_c.live_folder())
    p.add_argument('--no-build', action='store_true')
    args = p.parse_args()
    source = args.source_drive.resolve()
    if args.no_build:
        host = ROOT / 'build/native-app/neo98-host'
    else:
        from native_app import build_host
        host = build_host()
    out = ROOT / 'build/win16-wise'
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    checks = {}

    drive, registry = first_logon.clone(out / 'attsetup')
    if drive.is_symlink():
        raise SystemExit(f'{drive} is a link')
    pristine = win98_c.pristine_folder()
    if not (drive / ATTSETUP / 'ATTSETUP.EXE').is_file():
        __import__('test_support').skip(f'{ATTSETUP}/ATTSETUP.EXE is not on the drive')
    before = digest(drive / ATTSETUP)
    shot = out / 'attsetup.ppm'
    text = run(host, out, 'attsetup', 'C:\\' + str(ATTSETUP / 'ATTSETUP.EXE').replace('/', '\\'),
               ['0:wait=IEFrame|', f'3:shot={shot}', '1:close=*'], drive, registry, pristine)
    for name, passed in common(text).items():
        checks[f'ATTSETUP: {name}'] = passed
    checks['ATTSETUP: the Wise engine WISE0001 was loaded'] = 'WIN16 library WISE0001 initialized' in text
    checks['ATTSETUP: it started the sign-up program'] = 'attsetup\\attsetup.exe' in text
    checks['ATTSETUP: the sign-up page came up in Internet Explorer'] = \
        'NEO98 HOST input wait=IEFrame| reached' in text and shot.is_file()
    # The engine's error box ("Could not load the DLL library .") is its
    # dialog 8072; the page came only without it.
    checks['ATTSETUP: no error box of the engine'] = 'module=WISE0001 id=8072' not in text
    checks['ATTSETUP: its folder is unchanged'] = digest(drive / ATTSETUP) == before
    shutil.rmtree(drive, ignore_errors=True)

    if (source / WONDERLAND / 'Unwise.exe').is_file() or win98_c.path('C:\\' + str(WONDERLAND / 'UNWISE.EXE'), source):
        drive, registry = first_logon.clone(out / 'unwise')
        if drive.is_symlink():
            raise SystemExit(f'{drive} is a link')
        copy = ['cp', *(['-c'] if sys.platform == 'darwin' else ['--reflink=auto']), '-R']
        (drive / WONDERLAND).parent.mkdir(parents=True, exist_ok=True)
        subprocess.run([*copy, str(source / WONDERLAND), str(drive / WONDERLAND)], check=True)
        before = digest(drive / WONDERLAND)
        shot = out / 'unwise.ppm'
        # The buttons follow the language of the installed program, not that
        # of Windows. The question comes a moment after Cancel; a press that
        # finds no button does nothing, so Yes is pressed every two seconds
        # until it is there (the times of the steps count from the wait).
        text = run(host, out, 'unwise', 'C:\\' + str(WONDERLAND / 'Unwise.exe').replace('/', '\\'),
                   ['0:wait=#32770|', f'2:shot={shot}', f'3:button={either("Cancel")}',
                    *[f'{t}:button={either("Yes")}' for t in range(5, 21, 2)]], drive, registry, pristine)
        for name, passed in common(text).items():
            checks[f'Unwise: {name}'] = passed
        checks['Unwise: CTL3D was loaded'] = 'WIN16 library CTL3D' in text or 'library C:\\WINDOWS\\SYSTEM\\CTL3D' in text
        checks['Unwise: the first page of the wizard came up'] = \
            'NEO98 HOST input wait=#32770| reached' in text and shot.is_file()
        checks['Unwise: Cancel asked its question'] = text.count('CreateWindow class=#32770') >= 2
        checks['Unwise: its folder is unchanged'] = digest(drive / WONDERLAND) == before
        shutil.rmtree(drive, ignore_errors=True)
    else:
        print(f'skip Unwise: {WONDERLAND} is not installed in {source}', flush=True)

    for name, passed in checks.items():
        print('ok  ' if passed else 'FAIL', name, flush=True)
    print(f'win16 wise host: {sum(checks.values())} of {len(checks)} checks passed')
    if not all(checks.values()):
        print('    logs:', out)
        return 1
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
