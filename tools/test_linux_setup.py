#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Check imports, ZIP containment and packaged first-launch persistence."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import stat
import subprocess
import sys
import tempfile
import zipfile
from native_app import ROOT
from win98_import import import_machine, validate
import win98_c


def main():
    out = ROOT / 'build/native-linux/setup-test'; out.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=out) as temporary:
        work = Path(temporary)
        original = work / 'original'; original.mkdir()
        for name in ('WINDOWS/EXPLORER.EXE', 'WINDOWS/SYSTEM.DAT', 'WINDOWS/USER.DAT', 'WINDOWS/FONTS/VGAFIX.FON'):
            path = original / name; path.parent.mkdir(parents=True, exist_ok=True); path.write_bytes(b'test')
        (original / win98_c.MARKER).write_text('{}')
        win98_c.journal(original).write_bytes(b'journal')
        import_machine(original, work / 'copy')
        assert win98_c.journal(work / 'copy').read_bytes() == b'journal'
        # A folder off a PC: no files of Neo98 in it. The host opens the drive
        # by the sidecar of its root ("Could not open drive C:" without it).
        # Nor are its names in capitals, which a file system of Linux tells apart.
        # Its registry files have to be real ones, so this needs the Win98 folder.
        if win98_c.ready():
            foreign = work / 'foreign'
            for name in ('Windows/Explorer.exe', 'Windows/SYSTEM.DAT', 'Windows/USER.DAT', 'Windows/system.ini',
                         'Windows/Fonts/vgafix.fon'):
                path = foreign / name; path.parent.mkdir(parents=True, exist_ok=True)
                win98_c.copy('C:\\' + name.replace('/', '\\'), path)
            # What the PC called Programme stays its name (tools/win98_short_names.py).
            for name in ('Program Files/Leer.txt', 'Programme/SPIEL/START.EXE'):
                path = foreign / name; path.parent.mkdir(parents=True, exist_ok=True); path.write_bytes(b'')
            (foreign / 'Windows/spiel.ini').write_bytes(b'Pfad=C:\\PROGRA~1\\SPIEL\\START.EXE\r\n')
            import_machine(foreign, work / 'foreign-copy')
            assert win98_c.ready(work / 'foreign-copy')
            index = (work / 'foreign-copy' / win98_c.SIDECAR).read_text(encoding='latin-1')
            assert '\tPROGRA~1\tProgramme\n' in index and '\t\tProgram Files\n' in index, index
            assert not (foreign / win98_c.SIDECAR).exists()
        # Off a FAT disk a Mac locks the read-only files: the copy is not locked,
        # its files are read-only for Windows, and the source stays as it is.
        if sys.platform == 'darwin':
            locked = work / 'locked'; shutil.copytree(original, locked)
            names = [locked / 'WINDOWS/SYSTEM.DAT', locked / 'WINDOWS/FONTS/VGAFIX.FON']
            (names[1].parent / win98_c.SIDECAR).write_text('')
            for path in names: os.chflags(path, stat.UF_IMMUTABLE | stat.UF_HIDDEN)
            try:
                import_machine(locked, work / 'unlocked')
                found = [(work / 'unlocked' / path.relative_to(locked)).stat() for path in names]
                assert [info.st_flags for info in found] == [stat.UF_HIDDEN] * 2
                assert [bool(info.st_mode & 0o222) for info in found] == [False, True]
                assert all(path.stat().st_flags & stat.UF_IMMUTABLE for path in names)
            finally:
                for path in names: os.chflags(path, 0)
        archive = work / 'win98.zip'
        with zipfile.ZipFile(archive, 'w') as stream:
            for file in original.rglob('*'):
                if file.is_file(): stream.write(file, 'machine/C/' + str(file.relative_to(original)))
            stream.write(win98_c.journal(original), 'machine/C.registry')
        import_machine(archive, work / 'zip-copy')
        assert win98_c.journal(work / 'zip-copy').read_bytes() == b'journal'
        validate(work / 'zip-copy')
        for bad in ('../escape', '/escape', 'C:\\escape'):
            archive = work / 'bad.zip'
            with zipfile.ZipFile(archive, 'w') as stream: stream.writestr(bad, 'outside')
            try: import_machine(archive, work / 'bad-target')
            except RuntimeError: pass
            else: raise AssertionError('Unsafe archive accepted')
            assert not (work / 'bad-target').exists()
        # A destination inside the source is refused before anything is made there.
        try: import_machine(original, original / 'machine/C')
        except RuntimeError: pass
        else: raise AssertionError('Destination inside the source accepted')
        assert not (original / 'machine').exists()
        for protected in (original, work / 'zip-copy'):
            try: import_machine(original, protected)
            except RuntimeError: pass
            else: raise AssertionError('Existing destination overwritten')
    binary = ROOT / 'build/Neo98.AppDir/AppRun'
    if not binary.is_file():
        # The first launch is the one of the package (python3 tools/linux_app.py).
        print('import, ZIP containment and overwrite checks PASS')
        __import__('test_support').skip(f'the first launch needs the package {binary} (python3 tools/linux_app.py)')
    root = win98_c.use_pristine()
    config = out / ('settings-' + str(os.getpid())); config.mkdir()
    env = dict(os.environ, NEO98_SETTINGS_DIR=str(config), NEO98_LINUX_SETUP_SOURCE=str(root),
        SDL_AUDIODRIVER='dummy', NEO98_CLIPBOARD='private', NEO98_HOST_INPUT='2:menu=quit')
    for key in ('NEO98_WIN98_ROOT', 'NEO98_SETTINGS_FILE', 'NEO98_LOG_TO_FILE'): env.pop(key, None)
    with (out / 'existing.log').open('w') as stream:
        result = subprocess.run([str(binary), '--exe', 'C:\\WINDOWS\\NOTEPAD.EXE', '--ram-drive', '--no-registry-file', '--time-limit', '15'],
            cwd='/tmp', env=env, stdout=stream, stderr=stream, timeout=30)
    assert result.returncode == 0, (out / 'existing.log').read_text()[-3000:]
    assert (config / 'machine-path').read_text().strip() == str(root)
    env.pop('NEO98_LINUX_SETUP_SOURCE')
    with (out / 'restored.log').open('w') as stream:
        result = subprocess.run([str(binary), '--exe', 'C:\\WINDOWS\\NOTEPAD.EXE', '--ram-drive', '--no-registry-file', '--time-limit', '15'],
            cwd='/tmp', env=env, stdout=stream, stderr=stream, timeout=30)
    assert result.returncode == 0, (out / 'restored.log').read_text()[-3000:]
    assert not win98_c.pristine_problems(root)
    (out / 'results.json').write_text(json.dumps({'folder_import': True, 'zip_import': True, 'journal_preserved': True,
        'unsafe_zip_refused': True, 'existing_destination_preserved': True, 'packaged_first_launch': True,
        'machine_choice_persisted': True, 'source_unchanged': True}, indent=2) + '\n')
    print('LINUX SETUP PASS: imports, journal, ZIP containment, first-launch dialog, persisted machine')

if __name__ == '__main__': main()
