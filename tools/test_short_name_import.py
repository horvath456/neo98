#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The import of an old PC gives its files the 8.3 names they had there.

A copy of a FAT disk has long names only, and the host numbered them in the
order of the alphabet: `Program Files` became PROGRA~1 before `Programme`, and
every path of a German registry led into the wrong folder. This makes such a
copy, with a shortcut, a registry file and settings that still know the names
(tools/win98_short_names.py), and opens it as the host does
(tools/test_short_name_import.cpp).

    build/analysis-venv/bin/python tools/test_short_name_import.py
"""
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
sys.path.insert(0, str(ROOT / 'tools'))
import neo98  # noqa: E402
import win98_c  # noqa: E402
import win98_short_names as names  # noqa: E402


def shortcut(*steps):
    """A .LNK of Windows 98: My Computer, drive C:, then (long, short, is a folder)."""
    items = [b'\x1f\x50' + bytes(16), b'\x23C:\\\0' + bytes(17)]
    for long, short, folder in steps:
        items.append(bytes((0x31 if folder else 0x32, 0)) + bytes(10) + long.encode('cp1252') + b'\0' +
                     short.encode('cp1252') + b'\0')
    data = b''.join(struct.pack('<H', len(item) + 2) + item for item in items) + b'\0\0'
    header = b'L\0\0\0' + bytes(16) + struct.pack('<I', 1)
    return header.ljust(0x4c, b'\0') + struct.pack('<H', len(data)) + data


def put(root, name, data=b''):
    path = root / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)
    return path


def old_pc(root):
    for name in ('Program Files/Leer.txt', 'Programme/Microsoft Games/MOVE.EXE',
                 'Programme/Microsoft Office/OFFICE/WINWORD.EXE', 'Programme/Gemeinsame Dateien/VFX/MPEGIN.DLL',
                 # Umlauts as a Mac spells them: a letter and a combining mark.
                 'Programme/Zubeho\u0308r alt/Ha\u0308user bauen.exe', 'Programme/Zubeho\u0308r neu/Schach.exe',
                 'Programme/Playground one/START.EXE', 'Programme/Playground two/START.EXE',
                 'Programme/Only one here/LIES.TXT', 'Programme/No witness b.txt', 'Programme/No witness a.txt'):
        put(root, name)
    # A registry holds its text as bytes among others.
    put(root, 'WINDOWS/SYSTEM.DAT', b'CREG\0\0\1\0' + b'\0'.join((
        b'C:\\PROGRA~1\\MICROS~1\\OFFICE\\WINWORD.EXE /n "%1"', b'\x07\0c:\\progra~1\\gemein~1\\VFX\\MPEGIN.DLL,-5',
        # Says nothing: both folders hold a START.EXE.
        b'C:\\PROGRA~1\\PLAYGR~2\\START.EXE',
        # A program that is gone, whose number another folder must not get
        # from a path that leads nowhere when a better one names it.
        b'C:\\PROGRA~1\\MICROS~2\\GONE\\OLD.EXE', b'C:\\Programme\\MICROS~3\\MOVE.EXE')))
    put(root, 'WINDOWS/USER.DAT', b'CREG')
    put(root, 'WINDOWS/WIN.INI', b'[Paths]\r\nOne=C:\\PROGRA~1\\ONLYON~4\\LIES.TXT;C:\\DOS\r\n')
    put(root, 'WINDOWS/Desktop/Haus.lnk', shortcut(('Programme', 'PROGRA~1', True), ('Zubeh\xf6r alt', 'ZUBEH\xd6~2', True),
                                                   ('H\xe4user bauen.exe', 'H\xc4USER~1.EXE', False)))
    # Damaged ones are read to the end and no further.
    whole = shortcut(('Programme', 'PROGRA~7', True))
    for cut in (0, 3, 0x4d, 0x50, len(whole) - 8): put(root, f'WINDOWS/Recent/{cut}.lnk', whole[:cut])
    # A folder whose sidecar is there already keeps it.
    put(root, 'Alt/Langer Name eins.txt')
    put(root, 'Alt/' + win98_c.SIDECAR, b'# kept\n')
    put(root, 'WINDOWS/ALT.INI', b'x=C:\\ALT\\LANGER~3.TXT\r\n')


def main():
    out = ROOT / 'build/short-name-import'
    shutil.rmtree(out, ignore_errors=True)
    drive = out / 'C'
    old_pc(drive)
    os.chmod(drive / 'Programme/No witness a.txt', 0o444)
    assert names.disk_names(drive) is None, 'not a FAT disk'
    count = names.apply(drive, drive)
    assert count == 7, count
    assert (drive / 'Alt' / win98_c.SIDECAR).read_bytes() == b'# kept\n'
    assert names.apply(drive) == 0, 'a second run changes nothing'

    # A disk that answers to its short names, as a mounted FAT disk does.
    disk = out / 'disk'
    for name in ('Programme/Spiele Archiv.txt', 'Program Files/x', 'KURZ.TXT'): put(disk, name)
    for short, name in (('PROGRA~1', 'Programme'), ('PROGRA~3', 'Program Files')): os.symlink(name, disk / short)
    os.link(disk / 'Programme/Spiele Archiv.txt', disk / 'Programme/SPIELE~5.TXT')
    follow, names.os.lstat = os.lstat, os.stat
    try: found = names.ask(str(disk), [names.Entry(n, str(disk / n), True) for n in ('Programme', 'Program Files')])
    finally: names.os.lstat = follow
    assert found == {'PROGRAMME': 'PROGRA~1', 'PROGRAM FILES': 'PROGRA~3'}, found
    file = disk / 'Programme/Spiele Archiv.txt'
    found = names.ask(str(file.parent), [names.Entry(file.name, str(file), False)])
    assert found == {'SPIELE ARCHIV.TXT': 'SPIELE~5.TXT'}, found
    # The copy of such a disk, in which the import wrote WINDOWS in capitals.
    copy = out / 'copy'
    for root, name in ((disk, 'Windows/Startmenue/x'), (copy, 'WINDOWS/Startmenue/x'), (copy, 'Programme/Spiele Archiv.txt')):
        put(root, name)
    names.disk_names, real = lambda root: {str(disk): {'PROGRAMME': 'PROGRA~3'}, str(disk / 'Gone'): {'X': 'Y'},
                                           str(disk / 'Windows'): {'STARTMENUE': 'STARTM~4'}}, names.disk_names
    try: assert names.apply(copy, disk) == 2
    finally: names.disk_names = real
    assert '\tSTARTM~4\tStartmenue\n' in (copy / 'WINDOWS' / win98_c.SIDECAR).read_text(encoding='latin-1')

    binary = out / 'test-short-name-import'
    subprocess.run(['clang++', '-std=c++17', '-O1', '-g', '-fsanitize=address,undefined',
                    str(ROOT / 'tools/test_short_name_import.cpp'), '-o', str(binary)],
                   check=True, env=neo98.tool_environment(), cwd=ROOT)
    result = subprocess.run([str(binary), str(drive)], cwd=ROOT, capture_output=True, text=True, timeout=60)
    print(result.stdout, end='')
    if result.returncode: print(result.stderr[-4000:])
    return result.returncode


if __name__ == '__main__':
    sys.exit(main())
