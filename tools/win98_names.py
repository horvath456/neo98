#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""The code pages of a machine and the names of its files on this computer.

Windows 98 keeps a file name in bytes of its ANSI code page: 1252 in Western
Europe, 1251 for Russian. The Python tools hold such a name as text whose
characters are those bytes ("guest name"), as the sidecars do
(tools/host_volume.h). On this computer the file has another spelling: on a
machine of page 1252 the characters with the same numbers, on every other one
the letters themselves. `.neo98-codepage` at the root of drive C: names the
pages of a machine that is not of page 1252; src/win98_code_pages.h has the
tables of the runtime.
"""
import codecs
import os
from pathlib import Path
import struct
import unicodedata

MARKER = '.neo98-codepage'
WESTERN = (1252, 850)
ANSI = (1250, 1251, 1252, 1253, 1254, 1257)
OEM = (437, 737, 775, 850, 852, 857, 866)


def _unused(error):
    """The bytes a code page does not use keep their number, as in Windows."""
    text = error.object[error.start:error.end]
    if isinstance(error, UnicodeDecodeError):
        return ''.join(map(chr, text)), error.end
    if all(0x80 <= ord(c) < 0x100 for c in text):
        return bytes(map(ord, text)), error.end
    raise error


codecs.register_error('windows', _unused)

page = 1252      # the ANSI page of the machine in work
oem = 437        # the page of its 8.3 names on a FAT disk
FOLD = {}        # guest letter -> its capital, both as character numbers


def use(pages=WESTERN):
    """Work with a machine of these (ANSI, OEM) pages."""
    global page, oem
    page, oem = pages[0], 437 if pages[0] == 1252 else pages[1]
    FOLD.clear()
    for byte in range(256):
        letter = bytes([byte]).decode(f'cp{page}', 'windows')
        # The micro sign is no Greek letter to Windows, the i without a dot no other form of I.
        if letter in '\xb5\u0131': continue
        try: capital = letter.upper().encode(f'cp{page}')
        except UnicodeEncodeError: continue
        if len(capital) == 1 and capital[0] != byte: FOLD[byte] = capital[0]


use()


def pages(folder):
    """The (ANSI, OEM) pages the drive names."""
    try: ansi, oem = map(int, (Path(folder) / MARKER).read_text().split())
    except (OSError, ValueError): return WESTERN
    return (ansi, oem) if (ansi in ANSI and oem in OEM) or (ansi, oem) == (936, 936) else WESTERN


def mark(folder, chosen):
    """Name the pages on the drive; page 1252 needs no word."""
    if chosen[0] == 1252: (Path(folder) / MARKER).unlink(missing_ok=True)
    else: (Path(folder) / MARKER).write_text(f'{chosen[0]} {chosen[1]}\n')


def installed(folder):
    """The pages in the SYSTEM.DAT of a Windows folder, or those of Western Europe."""
    import import_registry
    import win98_c
    hive = win98_c.path('::/WINDOWS/SYSTEM.DAT', Path(folder))
    # A registry that cannot be read is no reason to refuse the folder here.
    try: tree = import_registry.parse(hive)['tree'] if hive else {}
    except (AssertionError, IndexError, OSError, struct.error): return WESTERN
    key = tree.get('system\\currentcontrolset\\control\\nls\\codepage')
    values = {name.upper(): data.rstrip(b'\0') for name, kind, data in key[3]} if key else {}
    try: found = int(values['ACP']), int(values['OEMCP'])
    except (KeyError, ValueError): return WESTERN
    return found if (found[0] in ANSI and found[1] in OEM) or found == (936, 936) else WESTERN


def guest_name(name):
    """The guest name of a file of this computer (ToGuest)."""
    out = []
    for c in unicodedata.normalize('NFC', name):
        try: out.append(c.encode(f'cp{page}').decode('latin-1'))
        except UnicodeEncodeError: out.append(c if 0x80 <= ord(c) < (0xa0 if page == 1252 else 0x100) else '_')
    return ''.join(out)


def host_name(guest):
    """The name on this computer for a guest name (ToHost)."""
    return guest if page == 1252 else guest.encode('latin-1').decode(f'cp{page}', 'windows')


def respell(folder):
    """Give the files of a drive the names of its code page. A name that is
    there already, or that would become one with a filler character, stays."""
    if page == 1252: return 0
    count = 0
    for directory, folders, files in os.walk(folder, topdown=False):
        for name in folders + files:
            if name.isascii(): continue
            guest = guest_name(name); wanted = host_name(guest)
            if wanted == name or guest.count('_') > name.count('_') or os.path.lexists(os.path.join(directory, wanted)): continue
            os.rename(os.path.join(directory, name), os.path.join(directory, wanted)); count += 1
    return count
