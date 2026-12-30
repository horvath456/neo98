#!/usr/bin/env python3
"""reg2hive.py EXPORT.REG WINDOWS_FOLDER: SYSTEM.DAT and USER.DAT from a REGEDIT4 export of the whole registry
(HKEY_LOCAL_MACHINE and HKEY_USERS), written by Neo98's own hive writer (neo98-cli --write-hive). A text value is stored
without its terminator, as RegSaveKey of Neo98 stores it. Keys named in SKIP are left out with all below them."""
import calendar, os, re, struct, subprocess, sys, time
from pathlib import Path
# Only there for the passes of this installation: without it Neo98 finishes the imported setup at its first start.
# MigrateSchemes is MOTOWN.INF's note for MMSYSTEM.DLL to move the sound schemes of an older Windows at its first
# start; MMSYSTEM removes it then (Neo98 has its own MMSYSTEM, which does not read it).
SKIP = ('hkey_local_machine\\software\\neo98', 
        # Neo98's own page of Display Properties: Neo98 enters it again at its next start, behind Windows' pages as after a real installation
        'hkey_local_machine\\software\\microsoft\\windows\\currentversion\\controls folder\\display\\shellex\\propertysheethandlers\\glide',
        'hkey_users\\.default\\appevents\\schemes\\migrateschemes')
def text(s):
    return re.sub(r'\\(.)', lambda m: {'r': '\r', 'n': '\n'}.get(m.group(1), m.group(1)), s).encode('latin-1')   # REGEDIT writes a line end in a text as \\r\\n
NAME = bytearray(260)   # MSGSRV32 uses one buffer for all of them: what a longer name before left stays behind the name
def find_data(system, name):
    """What MSGSRV32.EXE keeps of each file of CheckVerDLLs and WarnVerDLLs at Windows' first start: its
    WIN32_FIND_DATA (318 bytes; no creation time, the day of the last access, the time of the last change)."""
    path = next((p for folder in (system, system.parent) if folder.is_dir() for p in folder.iterdir() if p.name.upper() == name.upper()), None)
    if not path or not path.is_file(): return None
    st = path.stat()   # a FAT time is the local one
    filetime = lambda seconds: (int(seconds) + 11644473600) * 10000000
    day = int(time.time()) // 86400 * 86400   # shortcut: UTC stands for the time zone of the installation, upgrade with tools/win98_time_zone.py's zone
    return struct.pack('<IQQQIIII260s14s', 0x20, 0, filetime(day), filetime(calendar.timegm(time.localtime(st.st_mtime))), 0, st.st_size, 0, 0, name_buffer(path.name.encode('latin-1')), b'')   # the name as the folder spells it
def name_buffer(name):
    NAME[:len(name) + 1] = name + b'\0'; return bytes(NAME)
def binary_defaults():
    """firstboot.reg's default values that are binary (MRANENIA's): REGEDIT's import, run in Neo98, makes the key and
    leaves the value out, so they go into the hive here."""
    t = (Path(__file__).resolve().parent.parent / 'firstboot.reg').read_bytes().decode('latin-1').replace('\\\r\n', '')
    return {m.group(1).lower(): bytes(int(x, 16) for x in m.group(2).replace(' ', '').split(',') if x).hex()
            for m in re.finditer(r'^\[([^\]\r\n]+)\]\r\n@=hex:([^\r\n]*)', t, re.M)}
def records(path, system=None):
    out = {'hkey_local_machine': [], 'hkey_users': []}; current = None
    defaults = binary_defaults()
    lines = Path(path).read_bytes().decode('latin-1').replace('\\\r\n', '').split('\r\n')
    # Neo98 makes Hardware\\Description\\System\\CentralProcessor itself at its first start, on the empty registry; on a
    # real disk Setup's detection has written MultifunctionAdapter and FloatingPointProcessor before it.
    blocks = []; P = '[hkey_local_machine\\hardware\\description\\system\\'
    for line in lines[1:]:
        if line.startswith('[') or not blocks: blocks.append([])
        blocks[-1].append(line)
    cpu = [b for b in blocks if b[0].lower().startswith(P + 'centralprocessor')]
    blocks = [b for b in blocks if not b[0].lower().startswith(P + 'centralprocessor')]
    at = max((i for i, b in enumerate(blocks) if b[0].lower().startswith(P + 'floatingpointprocessor')), default=len(blocks) - 1)
    blocks[at + 1:at + 1] = cpu
    for line in (line for b in blocks for line in b):
        if line.startswith('['):
            key = line[1:line.rindex(']')]; root, _, rest = key.partition('\\'); current = out.get(root.lower())
            if current is not None and any((key.lower() + '\\').startswith(s + '\\') for s in SKIP): current = None
            if current is not None and rest: current.append(f'K {rest.count(chr(92)) + 1} {rest.rsplit(chr(92), 1)[-1].encode("latin-1").hex()}')
            if current is not None and key.lower() in defaults: current.append(f'V 3 - {defaults[key.lower()]}')
        elif current is not None and (line.startswith('"') or line.startswith('@')):
            m = re.match(r'(?:"((?:[^"\\]|\\.)*)"|@)=(.*)$', line, re.S); name = text(m.group(1) or ''); value = m.group(2)
            if value.startswith('"'): kind, data = 1, text(value[1:value.rindex('"')])
            elif value.startswith('dword:'): kind, data = 4, int(value[6:], 16).to_bytes(4, 'little')
            else:
                h = re.match(r'hex(?:\((\w+)\))?:(.*)$', value, re.S); kind = int(h.group(1), 16) if h.group(1) else 3
                data = bytes(int(x, 16) for x in h.group(2).replace(' ', '').split(',') if x)
                if kind in (1, 2) and data.endswith(b'\0'): data = data[:-1]
            if system and key.lower().endswith(('\\sessionmanager\\checkverdlls', '\\sessionmanager\\warnverdlls')):
                found = find_data(system, name.decode('latin-1'))
                if found: kind, data = 3, found
            # Neo98 keeps the vendor of the processor as Windows 98 does, twelve bytes without an end; REGEDIT's export
            # prints whatever follows them in memory.
            if key.lower().endswith('\\centralprocessor\\0') and name.lower() == b'vendoridentifier': data = data[:12]
            # SourcePathType (5, a CD) is the pipeline's own seed for SETUPX (NEO98SRC.INF); Setup leaves none.
            if name.lower() == b'sourcepathtype' and key.lower().endswith('\\currentversion\\setup'): continue
            current.append(f'V {kind} {name.hex() or "-"} {data.hex() or "-"}')
    return out
if __name__ == '__main__':
    windows = Path(sys.argv[2]); data = records(sys.argv[1], next((p for p in windows.iterdir() if p.name.upper() == 'SYSTEM'), windows / 'SYSTEM')); here = Path(__file__).resolve().parent.parent
    for root, name in (('hkey_local_machine', 'SYSTEM.DAT'), ('hkey_users', 'USER.DAT')):
        target = next((p for p in Path(sys.argv[2]).iterdir() if p.name.upper() == name), Path(sys.argv[2]) / name)
        print(subprocess.run([os.environ['NEO98_DIRECT_CLI'], '--write-hive', str(target)], input='\n'.join(data[root]) + '\n', capture_output=True, text=True, check=True).stdout.strip(),
              f'({sum(r[0] == "K" for r in data[root])} keys, {sum(r[0] == "V" for r in data[root])} values)')
