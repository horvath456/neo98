#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The Start menu folder the host puts its shortcuts into, without Windows.

tools/start_menu_shortcut.h reads the programs folder and the name of the accessories group
from the registry. Each case here runs for Camera and for Media Center 98: a folder as drive
C:, the steps of tools/test_start_menu_shortcut.cpp, and the Start menu that has to be there in the end: English as
it always was, a Windows in another language without a second programs folder, names that come
only after the host seeded, a shortcut the user deleted, and one an earlier version put into
the English folders.

    python3 tools/test_start_menu_shortcut.py
"""
import os
import shutil
import subprocess
import sys
import unicodedata
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import neo98  # noqa: E402
from build_host_devices import shortcut  # noqa: E402

ROOT = Path(__file__).resolve().parents[1]
SOURCES = ('tools/test_start_menu_shortcut.cpp', 'src/registry.cpp', 'src/registry_persist.cpp', 'src/config_manager.cpp',
           'src/files.cpp', 'src/volume.cpp', 'src/system_tree.cpp')
W = 'C:\\WINDOWS\\'
ENGLISH = 'Start Menu/Programs/Accessories/Multimedia/Camera.lnk'
DUTCH = "Menu Start/Programma's/Bureau-accessoires/Multimedia/Camera.lnk"
DUTCH_MENU = "Menu Start/Programma's/Bureau-accessoires/"
# (place below the accessories group, program); the cases are written with the first.
PROGRAMS = (('Multimedia/Camera.lnk', 'CAMERA.EXE'), ('Entertainment/Media Center 98.lnk', 'MEDIACTR.EXE'))
OTHER = 'Start Menu/Programs/Tool.lnk'


def guest(path):
    return W + path.replace('/', '\\')


NAMES = [f"programs={W}Menu Start\\Programma's", 'accessories=Bureau-accessoires']
ENGLISH_NAMES = [f'programs={W}Start Menu\\Programs', 'accessories=Accessories']
# name: (what is in C:\WINDOWS before, steps, what is there after); a folder ends with a slash.
CASES = {
    'English': (['Start Menu/Programs/'], [*ENGLISH_NAMES, 'fresh', 'link=' + guest(ENGLISH)], [ENGLISH]),
    'English in other capitals': (['Start Menu/Programs/'], [f'programs={W.lower()}START MENU\\PROGRAMS\\', 'fresh'], [ENGLISH]),
    'English before the names are there': (['Start Menu/Programs/'], ['fresh', *ENGLISH_NAMES, 'known'], [ENGLISH]),
    'English, deleted': (['Start Menu/Programs/'], [*ENGLISH_NAMES, 'fresh', 'remove=' + guest(ENGLISH), 'known'],
                         ['Start Menu/Programs/Accessories/Multimedia/']),
    'English, a user profile': (['Start Menu/Programs/'], [f'programs={W}Profiles\\User\\Start Menu\\Programs',
                                                           'accessories=Accessories', 'fresh'], [ENGLISH]),
    'Dutch': ([DUTCH_MENU], [*NAMES, 'fresh', 'link=' + guest(DUTCH)], [DUTCH]),
    'Dutch, deleted': ([DUTCH_MENU], [*NAMES, 'fresh', 'remove=' + guest(DUTCH), 'known', 'known'], [DUTCH_MENU + 'Multimedia/']),
    'Dutch before the names are there': ([DUTCH_MENU], ['fresh', 'known'], [DUTCH_MENU]),
    'Dutch, the names come later': ([DUTCH_MENU], ['fresh', NAMES[0], 'known', NAMES[1], 'known'], [DUTCH]),
    'Dutch, the names come later, deleted': ([DUTCH_MENU], ['fresh', *NAMES, 'known', 'remove=' + guest(DUTCH), 'known'],
                                             [DUTCH_MENU + 'Multimedia/']),
    'Dutch, a name that is a path': ([DUTCH_MENU], [NAMES[0], 'accessories=..\\..\\X', 'fresh'], [DUTCH_MENU]),
    'Dutch, a user profile': ([DUTCH_MENU], [f"programs={W}Profiles\\User\\Menu Start\\Programma's", NAMES[1], 'fresh'],
                              [DUTCH_MENU]),
    'Dutch, moved': ([DUTCH_MENU, ENGLISH], [*NAMES, 'known', 'link=' + guest(DUTCH)], [DUTCH]),
    'Dutch, moved beside other files': ([DUTCH_MENU, ENGLISH, OTHER], [*NAMES, 'known'], [DUTCH, OTHER]),
    'Dutch, moved beside an empty folder': ([DUTCH_MENU, ENGLISH, 'Start Menu/Programs/Accessories/Mine/'], [*NAMES, 'known'],
                                            [DUTCH, 'Start Menu/Programs/Accessories/Mine/']),
    'Dutch, deleted under an earlier version': ([DUTCH_MENU, 'Start Menu/Programs/Accessories/Multimedia/'], [*NAMES, 'known'],
                                                [DUTCH_MENU, 'Start Menu/Programs/Accessories/Multimedia/']),
    'Dutch, in both places': ([DUTCH, ENGLISH], [*NAMES, 'known'], [DUTCH, ENGLISH]),
    'German': (['Startmen\u00fc/Programme/Zubeh\u00f6r/'], [f'programs={W}Startmen\u00fc\\Programme', 'accessories=Zubeh\u00f6r', 'fresh'],
               ['Startmen\u00fc/Programme/Zubeh\u00f6r/Multimedia/Camera.lnk']),
    'an English programs folder with another group': (['Start Menu/Programs/Extras/'], [ENGLISH_NAMES[0], 'accessories=Extras', 'fresh'],
                                                      ['Start Menu/Programs/Extras/Multimedia/Camera.lnk']),
}


def leaves(windows):
    """The files below C:\\WINDOWS and the folders with nothing in them, which end with a slash,
    without SYSTEM and TEMP, which the file store makes on an empty drive."""
    found = []
    for folder, folders, files in os.walk(windows):
        files = [name for name in files if not name.startswith('.neo98-')]
        place = unicodedata.normalize('NFC', Path(folder).relative_to(windows).as_posix())
        found += [name if place == '.' else f'{place}/{name}' for name in files]
        if not folders and not files and place not in ('SYSTEM', 'TEMP'):
            found.append(place + '/')
    return sorted(found)


def main():
    out = neo98.output_directory('start-menu-shortcut')
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    binary = out / 'test-start-menu-shortcut'
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined', '-DNEO98_NO_REGISTRY_IMAGE',
                    '-I', str(ROOT / 'tools'), *[str(ROOT / name) for name in SOURCES], '-o', str(binary)],
                   env=neo98.tool_environment(), check=True)
    failed = total = 0
    for place, program in PROGRAMS:
        link = out / (Path(program).stem + '.LNK')
        link.write_bytes(shortcut('C:\\WINDOWS\\' + program, 'C:\\WINDOWS', 'A program of the host.'))
        group, file = place.split('/')

        def named(text):
            return text.replace('Multimedia', group).replace('Camera.lnk', file)
        for number, (name, (before, steps, after)) in enumerate(CASES.items()):
            windows = out / f'{link.stem}-{number}' / 'WINDOWS'
            for item in map(named, before):
                path = windows / item
                (path if item.endswith('/') else path.parent).mkdir(parents=True, exist_ok=True)
                if not item.endswith('/'):
                    path.write_bytes(link.read_bytes())
            result = subprocess.run([str(binary), str(windows.parent), str(link), place.replace('/', '\\'), program,
                                     *[named(step).encode('cp1252') for step in steps]], capture_output=True, text=True, timeout=60)
            found, wanted = leaves(windows), sorted(map(named, after))
            good = result.returncode == 0 and found == wanted
            total += 1
            failed += not good
            print('ok  ' if good else 'FAIL', f'{program}: {name}')
            if not good:
                print('    there:', found, '\n    wanted:', wanted, '\n   ', (result.stdout + result.stderr)[-2000:])
    print(f'START MENU SHORTCUT {"FAIL" if failed else "PASS"}: {total - failed}/{total}')
    return 1 if failed else 0


if __name__ == '__main__':
    sys.exit(main())
