#!/usr/bin/env python3
"""upper83.py TREE: names that fit 8.3 in capitals, as a FAT volume keeps what 16-bit code creates.
Until the first boot everything on the drive was written by SETUPX.DLL (16-bit) or laid out for it; Neo98's
file layer keeps the spelling a program gave, a FAT volume would not. Run before the first boot: what 32-bit
code creates there with small letters (desktop.ini, index.dat) keeps them on a real volume too."""
import os, re, sys
from pathlib import Path
drive = Path(sys.argv[1]) / 'C'; count = 0
PAGE = 'cp' + os.environ.get('NEO98_DIRECT_PAGES', '1252 850').split()[0]
def capitals(name):
    # Python's tools spell a file with the characters whose numbers are the bytes of its name, also where those are of another page.
    if PAGE == 'cp1252': return name.upper()
    try: return name.encode('latin-1').decode(PAGE).upper().encode(PAGE).decode('latin-1')
    except UnicodeError: return name
for folder, folders, files in os.walk(drive, topdown=False):
    if 'NEOINF' in Path(folder).relative_to(drive).parts[:1]: continue
    for name in files + folders:
        if name == 'NEOINF' or name.startswith('.neo98'): continue
        # A file's name in any spelling (TSHOOT.ocx, RingIn.wav): SETUPX makes files with the old calls. A folder it makes
        # with the long-name call, which keeps a spelling that is not all small letters (Chat).
        if re.fullmatch(r'[^. ]{1,8}(\.[^. ]{1,3})?', name) and name != name.upper() and (name == name.lower() or name in files):
            os.rename(Path(folder) / name, Path(folder) / capitals(name)); count += 1
# Neo98's record of each folder (.neo98-index: flags, attributes, times, alias, name) holds the spelling as well.
RULE = re.compile(r'[^. ]{1,8}(\.[^. ]{1,3})?')
for index in drive.rglob('.neo98-index'):
    if 'NEOINF' in index.relative_to(drive).parts[:1]: continue
    lines = index.read_bytes().split(b'\n'); changed = False
    for i, line in enumerate(lines):
        fields = line.split(b'\t'); name = fields[-1].decode(PAGE, 'replace')
        if len(fields) >= 5 and not line.startswith(b'#') and RULE.fullmatch(name) and '\ufffd' not in name and name != name.upper() and (name == name.lower() or not int(fields[1]) & 16):
            try: fields[-1] = name.upper().encode(PAGE)
            except UnicodeError: continue
            lines[i] = b'\t'.join(fields); changed = True
    if changed: index.write_bytes(b'\n'.join(lines))
print(f'{count} names in capitals')
