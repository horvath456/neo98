#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Find the 8.3 names the files of an old PC had before its drive was copied.

    python3 tools/win98_short_names.py FOLDER     # what an import would find

A FAT disk keeps a short name beside every long one (`PROGRA~1` beside
`Programme`), and Windows, its registry and many programs name their files by
it. A copy on another disk has the long names only. Which of two folders was
`~1` depended on which was made first, so the names cannot be computed again;
they are read from where they are still written down:

- the disk itself, when the folder is a mounted FAT disk and the host still
  finds a file under its short name;
- shortcuts (.LNK), whose target holds the long and the short name of every
  folder on the way;
- paths with short names in the registry, the .INI files, PIFs and the logs of
  installers. Such a path names a folder for certain when what the path says
  is inside it is there: `C:\\PROGRA~1\\MICROS~2\\OFFICE\\WINWORD.EXE`.

tools/win98_import.py writes what this finds into the sidecars of the new
drive; the host gives every other file the first free name. docs/FIRST-START.md,
"Short names of an old PC".
"""
import argparse
import os
from pathlib import Path
import re
import stat
import struct
import sys
import time
import unicodedata

import win98_c
from win98_folder import write_sidecar

# --- Names -----------------------------------------------------------------
# Guest names are text whose characters are the bytes of code page 1252, as in
# the sidecars (tools/host_volume.h, ToGuest).


def guest_name(name):
    out = []
    for c in unicodedata.normalize('NFC', name):
        try: out.append(c.encode('cp1252').decode('latin-1'))
        except UnicodeEncodeError: out.append(c if 0x80 <= ord(c) < 0xa0 else '_')
    return ''.join(out)


# The rules of src/win98_short_alias.h.
FOLD = {c: c - 32 for c in [*range(0x61, 0x7b), *range(0xe0, 0xff)] if c != 0xf7} | {
    0x9a: 0x8a, 0x9c: 0x8c, 0x9e: 0x8e, 0xff: 0x9f}
INVALID = re.compile(r'[\x00-\x1f\x7f+,;=\[\]"*/:<>?\\|]')


def fold(name):
    return name.translate(FOLD)


def is_short(name):
    base, dot, extension = name.partition('.')
    return (1 <= len(base) <= 8 and '.' not in extension and (1 <= len(extension) <= 3 if dot else True)
            and ' ' not in name and not INVALID.search(name))


def basis(name):
    name = name.lstrip('.')
    base, dot, extension = name.rpartition('.')
    if not dot: base, extension = name, ''
    clean = lambda text: INVALID.sub('_', re.sub('[ .]', '', fold(text)))
    return clean(base)[:8] or '_', clean(extension)[:3]


def numbered(name, tail):
    """The short name of `name` that ends in the digits `tail`."""
    base, extension = basis(name)
    return base[:max(7 - len(tail), 1)] + '~' + tail + ('.' + extension if extension else '')


TAIL = re.compile(r'~([1-9][0-9]{0,5})(?:\.[^.]{1,3})?$')


# --- The drive -------------------------------------------------------------

class Entry:
    __slots__ = ('name', 'path', 'folder')

    def __init__(self, name, path, folder):
        self.name, self.path, self.folder = name, path, folder


class Drive:
    """The folders of a copied drive C:, each read once."""

    def __init__(self, root):
        self.root = Path(root)
        self.known = {}

    def entries(self, path):
        path = str(path)
        if path not in self.known:
            found = {}
            try:
                with os.scandir(path) as listing:
                    for item in sorted(listing, key=lambda item: item.name):
                        if win98_c.metadata_name(item.name): continue
                        entry = Entry(guest_name(item.name), item.path, item.is_dir(follow_symlinks=False))
                        found.setdefault(fold(entry.name), entry)
            except OSError: pass
            self.known[path] = found
        return self.known[path]

    def folder(self, relative):
        """The host path of a folder, whatever the case of its name, or None."""
        path = str(self.root)
        for part in Path(relative).parts:
            entry = self.entries(path).get(fold(guest_name(part)))
            if not entry or not entry.folder: return None
            path = entry.path
        return path

    def called(self, path, short):
        """The entries of a folder that can have had this short name."""
        tail = TAIL.search(short)
        if not tail: return []
        return [entry for entry in self.entries(path).values()
                if not is_short(entry.name) and numbered(entry.name, tail[1]) == short]


# --- What names them -------------------------------------------------------

def link_items(data):
    """(long name, short name) of every step from C:\\ to the target of a shortcut."""
    if len(data) < 0x4e or data[:4] != b'L\0\0\0' or not data[0x14] & 1: return []
    at, end = 0x4e, 0x4e + struct.unpack_from('<H', data, 0x4c)[0]
    steps, on_drive = [], False
    while at + 2 <= min(end, len(data)):
        size = struct.unpack_from('<H', data, at)[0]
        item = data[at:at + size]
        if size < 3 or len(item) < size: break
        at += size
        if item[2] & 0x70 == 0x20:   # A drive: its root follows as text.
            on_drive = item[3:6].upper() == b'C:\\'
        elif on_drive and item[2] in (0x30, 0x31, 0x32):   # A folder or a file, names in ANSI.
            names = item[14:].split(b'\0')
            if len(names) < 2 or not names[0]: break
            steps.append((names[0].decode('latin-1'), names[1].decode('latin-1')))
        elif on_drive: break
    return steps


PATH = re.compile(rb'[Cc]:\\[^\x00-\x1f"*/:<>?|]{0,240}~[1-9][^\x00-\x1f"*/:<>?|]{0,240}')
# Text files hold paths of their programs; larger ones are data.
TEXT = ('.INI', '.PIF', '.BAT', '.LOG', '.ISU', '.REG', '.CFG', '.LNK')
LARGEST_TEXT = 4 << 20


def paths_in(data):
    for match in PATH.finditer(data):
        yield tuple(fold(part) for part in match[0].decode('latin-1')[3:].split('\\') if part)


CERTAIN, LIKELY, POSSIBLE = 0, 1, 2


class Claims:
    """Who says that a file of a folder had which short name, and how surely."""

    def __init__(self, drive):
        self.drive = drive
        self.votes = {}   # folder -> {(long name, short name): [certain, likely, possible]}

    def add(self, folder, name, short, kind):
        self.votes.setdefault(str(folder), {}).setdefault((fold(name), short), [0, 0, 0])[kind] += 1

    def link(self, steps):
        folder = self.drive.root
        for name, short in steps:
            entry = self.drive.entries(folder).get(fold(name))
            if not entry: return
            short = fold(short)
            if short and short != fold(name) and is_short(short) and not is_short(entry.name):
                self.add(folder, name, short, CERTAIN)
            if not entry.folder: return
            folder = entry.path

    def walk(self, folder, parts):
        """Every way to follow a path: the steps it takes, as (folder, name, short name or None)."""
        if not parts: return [[]]
        names = [parts[0]]
        # The end of a command line or of a list may follow the last name.
        if len(parts) == 1: names.append(re.split('[ ,;]', parts[0])[0])
        for name in names:
            entry = self.drive.entries(folder).get(name)
            choices = [(entry, None)] if entry else [(e, name) for e in self.drive.called(folder, name)]
            if choices: break
        ways = []
        for entry, short in choices:
            step = (folder, entry.name, short)
            rest = self.walk(entry.path, parts[1:]) if entry.folder else [[]]
            ways += [[step] + way for way in rest]
        return ways or [[]]

    def path(self, parts):
        ways = self.walk(self.drive.root, parts)
        furthest = max(map(len, ways))
        ways = [way for way in ways if len(way) == furthest]
        for depth in range(furthest):
            # Two folders that both fit say nothing, nor what stands below them.
            if len({way[depth] for way in ways}) > 1: return
            folder, name, short = ways[0][depth]
            if short:
                self.add(folder, name, short, CERTAIN if depth + 1 < furthest
                         else LIKELY if furthest == len(parts) else POSSIBLE)

    def settle(self):
        """folder -> {long name: short name}, the best supported claim first."""
        out = {}
        for folder, votes in self.votes.items():
            names, taken = {}, set()
            for (name, short), _ in sorted(votes.items(), key=lambda item: ([-n for n in item[1]], item[0])):
                if name in names or short in taken or short in self.drive.entries(folder): continue
                names[name] = short
                taken.add(short)
            if names: out[folder] = names
        return out


def written_names(root):
    """The short names of a copied drive that its own files still know."""
    drive = Drive(root)
    claims, paths = Claims(drive), set()
    for directory, folders, files in os.walk(root):
        for name in files:
            upper = name.upper()
            if not upper.endswith(TEXT) and upper not in ('SYSTEM.DAT', 'USER.DAT', 'CONFIG.SYS'): continue
            file = Path(directory) / name
            try:
                info = file.lstat()
                if not stat.S_ISREG(info.st_mode) or info.st_size > LARGEST_TEXT and not upper.endswith('.DAT'): continue
                data = file.read_bytes()
            except OSError: continue
            if upper.endswith('.LNK'): claims.link(link_items(data))
            paths.update(paths_in(data))
    # Each path once: a program that names one file a hundred times is no
    # better a witness than one that names it once.
    for parts in sorted(paths): claims.path(parts)
    return claims.settle()


# --- A FAT disk ------------------------------------------------------------

def long_names(drive):
    """Every folder of a drive with those of its entries that need a short name."""
    folders = [str(drive.root)]
    while folders:
        folder = folders.pop()
        entries = drive.entries(folder).values()
        folders += [entry.path for entry in entries if entry.folder]
        yield folder, [entry for entry in entries if not is_short(entry.name)]


def disk_names(root):
    """The short names of a mounted FAT disk that finds its files by them too,
    as Linux does; None for every other disk. macOS 27 does not."""
    drive, asked = Drive(root), 0
    for folder, entries in long_names(drive):
        if ask(folder, entries[:20]): break
        asked += len(entries)
        # On such a disk nearly every long name has a short one.
        if asked >= 20: return None
    else: return None
    return {folder: names for folder, entries in long_names(drive) if (names := ask(folder, entries))}


def ask(folder, entries):
    """Look for the files of a folder under every short name they can have."""
    names, wanted = {}, {}
    for entry in entries:
        try: info = os.lstat(entry.path)
        except OSError: continue
        wanted[info.st_dev, info.st_ino] = entry.name
    # Files deleted since leave gaps in the numbers.
    for tail in range(1, len(wanted) + 32):
        if not wanted: break
        for short in {numbered(name, str(tail)) for name in wanted.values()}:
            try: info = os.lstat(os.path.join(folder, short.encode('latin-1').decode('cp1252', 'replace')))
            except (OSError, ValueError): continue
            name = wanted.pop((info.st_dev, info.st_ino), None)
            if name is not None: names[fold(name)] = short
    return names


# --- The sidecars ----------------------------------------------------------

def attributes(info):
    """As Attributes in tools/host_volume.h."""
    if stat.S_ISDIR(info.st_mode): value = 16
    else: value = 32 if info.st_mode & 0o222 else 33
    return value | (2 if getattr(info, 'st_flags', 0) & getattr(stat, 'UF_HIDDEN', 0) else 0)


def created(info):
    """The FAT date and time words of a file, as Encode in tools/host_volume.h."""
    at = time.localtime(info.st_mtime)
    return (max(at.tm_year - 1980, 0) << 9 | at.tm_mon << 5 | at.tm_mday,
            at.tm_hour << 11 | at.tm_min << 5 | min(at.tm_sec, 59) // 2, 0)


def apply(root, source=None):
    """Write the short names of an old PC into the sidecars of its copy.

    `source` is what `root` was copied from, asked when it is a FAT disk. A
    folder that has a sidecar keeps it. Returns the number of names."""
    root = Path(root)
    drive = Drive(root)
    found = disk_names(source) if source else None
    if found is None:
        found = written_names(root)
    else:
        # The import has written some of the names in capitals.
        found = {drive.folder(Path(folder).relative_to(source)): names for folder, names in found.items()}
        found.pop(None, None)
    count = 0
    for folder, names in found.items():
        if win98_c.legacy_read(Path(folder) / win98_c.SIDECAR).exists(): continue
        records = []
        for upper, entry in sorted(drive.entries(folder).items(), key=lambda item: item[1].name):
            info = os.lstat(entry.path)
            records.append((attributes(info), created(info), names.get(upper, ''), entry.name))
            count += upper in names
        write_sidecar(folder, records)
    return count


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('folder', type=Path)
    folder = parser.parse_args(argv).folder.resolve()
    found = disk_names(folder)
    print('from the FAT disk' if found is not None else 'from shortcuts, registry and settings')
    drive = Drive(folder)
    for directory, names in sorted((found if found is not None else written_names(folder)).items()):
        for upper, short in sorted(names.items()):
            name = drive.entries(directory)[upper].name
            print(f'{short:<13} {(Path(directory).relative_to(folder) / name).as_posix()}')


if __name__ == '__main__':
    sys.exit(main())
