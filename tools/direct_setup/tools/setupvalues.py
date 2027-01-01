#!/usr/bin/env python3
"""setupvalues.py TREE OUT.REG: the registry values Setup's own code and the first start leave, for the installation in TREE/C.

Three sources, none of them another installation:
- what follows from the CD and this installation's own choices (the folders, the CD's drive, the owner of Neo98's answer file);
- what Windows computes from files of the drive (the fonts of WIN.INI, the sizes and checksums of the two Winsock files);
- firstboot.reg, what Windows writes at its first start on the PC of tools/machine.py.
`python3 tools/setupvalues.py test TREE REFERENCE.reg` lists what differs from a table read from an installation."""
import os, re, sys, zlib
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); import machine
HERE = Path(__file__).resolve().parent.parent
# This installation's choices: Neo98's setup always installs into C:\WINDOWS from the CD as drive D:, as the user NEO98.
BOOT, WINDOWS, CD, OWNER, ORGANIZATION = 'C:', 'C:\\WINDOWS', 'D:', 'NEO98', ''
# Windows 98 Second Edition, and the language of the CD (tools/direct_setup.py: L0409, L0407, L080A, L040C, L0413, L0419)
VERSION, LANGUAGE = (4, 10, 2222), int(os.environ.get('NEO98_DIRECT_LOCALE', 'L0409')[1:], 16)
TEMPORARY, UNINSTALL = BOOT + '\\WININST0.400', BOOT + '\\UNINSTAL.000'   # Setup's first free names on an empty drive
CV = 'HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion'
text = lambda s: '"%s"' % s.replace('\\', '\\\\')
binary = lambda data: 'hex:' + ','.join(f'{b:02x}' for b in data)
def child(folder, name):
    return next((p for p in folder.iterdir() if p.name.lower() == name.lower()), None) if folder and folder.is_dir() else None
def of_the_cd(flat):
    """The regions of DVDs and of WebTV for the CD's language, from CONTENT.INF, and the name of Windows as SUWIN.EXE writes it."""
    content = child(flat, 'content.inf')
    lines = [line.split(';')[0].strip().lower() for line in content.read_text('latin-1').splitlines()] if content else []
    country = next((line.split('=')[1] for line in lines if line.startswith(f'{LANGUAGE:04x}=')), '')
    regions = next((m.groups() for line in lines if (m := re.fullmatch(re.escape(country) + r'=dvd_(\d)_bpc_(\d)', line))), ('1', '1'))
    program = child(flat, 'suwin.exe'); name = re.search(rb'\x0a(Windows[ \xa0]98)', program.read_bytes()) if program else None
    return *regions, name.group(1).decode('latin-1') if name else 'Windows 98'
def computed(drive):
    windows = child(drive, 'WINDOWS'); system = child(windows, 'SYSTEM')
    dvd, webtv, name = of_the_cd(drive.parent.parent / 'flat')
    # What Setup notes for a CD that came with a PC (ProductType 9 of SETUPPP.INF) and for one from a shop (1).
    product = [('ProductType', '"115"'), ('PiFirstTimeOnly', '"1"'), ('AuditMode', 'hex:00,00,00,00')] \
        if os.environ.get('NEO98_DIRECT_PRODUCT', '9') == '9' else [('ProductType', '"101"')]
    yield CV + '\\Setup', [
        ('OldWinBootDir', text(BOOT + '\\WINBOOT')), ('AppsDir', text(BOOT + '\\')), ('MachineDir', text(BOOT + '\\')), ('OldWinDir', '""'),
        ('UninstallDir', text(UNINSTALL)), ('BackupDir', text(UNINSTALL)), ('SetupTempDir', text(TEMPORARY)), ('SetupScratchDir', text(WINDOWS + '\\INF')),
        ('MemphisDetectedLastDrive', '"Z"'), ('OLSSrcPath', text(CD + '\\WIN98\\OLS')), ('InstallPathType', 'hex:01,00,00,00'), ('lastdrive', '"Z"'),
        # The call of SETUP.EXE as Neo98's answer file makes it (tools/setup_win98.py); Setup blanks the name after /U: itself.
        ('CommandLine', text(f'/T:{TEMPORARY} /SrcDir={CD}\\WIN98 A:\\MSBATCH.INF /IS /IE /IM /IZ /II /NR  /U:' + 'x' * 17))]
    yield CV, [
        ('InstallType', 'hex:03,00'),            # the answer file's InstallType=3 (custom)
        ('SetupFlags', 'hex:0c,05,00,00'), ('RegisteredOwner', text(OWNER)), ('RegisteredOrganization', text(ORGANIZATION)),
        ('LicensingInfo', '""'), ('DVD_Region', text(dvd)), ('BPC_Region', text(webtv)), ('OldWinDir', '""'), ('Version', text(name)),
        ('VersionNumber', '"%d.%d.%d"' % VERSION), *product,
        ('BootCount', '"2"')]                    # Setup's boot and the first one are done
    # Hardware detection's version is the build and the version of Windows; the channels are those of the CD's language.
    yield CV + '\\Detect', [('Version', binary(VERSION[2].to_bytes(2, 'little') + bytes([VERSION[1], VERSION[0]])))]
    yield 'HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Internet Explorer', [('ChannelLocale', '"%04x"' % LANGUAGE)]
    yield 'HKEY_LOCAL_MACHINE\\Network\\Logon', [('username', text(OWNER))]
    # VPOWERD keeps the BIOS date as three bytes: year, month, day.
    month, day, year = (int(x) for x in machine.BIOS_DATE.split('/'))
    yield 'HKEY_LOCAL_MACHINE\\System\\CurrentControlSet\\Services\\VxD\\VPOWERD', [('BiosDate', binary(bytes([year, month, day])))]
    # The network installer notes Winsock 2's two files it put in place of Winsock 1's: the length and the CRC-32 of each.
    yield CV + '\\Setup\\NetSetup', [('WSockBackedUp', 'hex:00,00,00,00'), ('WSock2Installed', 'hex:01,00,00,00')]
    yield CV + '\\Setup\\NetSetup\\WSockCRCs', []
    for name, folder in (('winsock.dll', windows), ('wsock32.dll', system)):
        data = bytearray(child(folder, name).read_bytes()); ne = int.from_bytes(data[0x3c:0x40], 'little')
        # WINSOCK.DLL as Setup leaves it, with the Windows version 3.10 in its header (tools/finish.py does that afterwards).
        if name == 'winsock.dll' and data[ne:ne + 2] == b'NE': data[ne + 0x3e:ne + 0x40] = (0x30a).to_bytes(2, 'little')
        yield CV + '\\Setup\\NetSetup\\WSockCRCs\\' + name, [('Len', binary(len(data).to_bytes(4, 'little'))), ('CRC', binary(zlib.crc32(data).to_bytes(4, 'little')))]
    # GDI takes the fonts of WIN.INI into the registry at the first start (tools/finish.py empties the section as GDI does).
    fonts = re.search(r'(?im)^\[fonts\]\r?\n((?:[^\[\r\n].*\r?\n|\r?\n)*)', child(windows, 'WIN.INI').read_bytes().decode('latin-1'))
    yield CV + '\\Fonts', [(l.split('=', 1)[0].strip(), text(l.split('=', 1)[1].strip())) for l in (fonts.group(1) if fonts else '').splitlines() if '=' in l]
def blocks(drive):
    return list(computed(drive))
def write(drive, out):
    body = 'REGEDIT4\r\n' + ''.join('\r\n[%s]\r\n' % key + ''.join(f'"{n}"={v}\r\n' for n, v in values) for key, values in blocks(drive))
    first = (HERE / 'firstboot.reg').read_bytes().decode('latin-1').split('\r\n', 1)[1]
    Path(out).write_bytes((body + first).encode('latin-1'))
def read(path):
    """key -> {name: value} of a .reg file, lower case, comments and line continuations gone."""
    found = {}
    for block in re.split(r'\n(?=\[)', re.sub(r'(?m)^;.*\n', '', Path(path).read_bytes().decode('latin-1').replace('\r', '').replace('\\\n  ', ''))):
        lines = [l for l in block.split('\n') if l]
        if lines and lines[0].startswith('['):
            found.setdefault(lines[0][1:-1].lower(), {}).update((l.rsplit('=', 1)[0] if l.startswith('@') else l.split('"=', 1)[0][1:].lower(), l.split('=', 1)[1] if l.startswith('@') else l.split('"=', 1)[1]) for l in lines[1:])
    return found
if __name__ == '__main__':
    if sys.argv[1] == 'test':
        out = Path(sys.argv[2]) / 'setupvalues.test.reg'; write(Path(sys.argv[2]) / 'C', out); mine, theirs = read(out), read(sys.argv[3]); out.unlink()
        for key in sorted(set(mine) | set(theirs)):
            if key not in mine: print('K-', key)
            elif key not in theirs: print('K+', key)
            else:
                for name in sorted(set(mine[key]) | set(theirs[key])):
                    if mine[key].get(name) != theirs[key].get(name): print('V ', key[-50:], '|', name, '|', str(mine[key].get(name))[:50], '<>', str(theirs[key].get(name))[:50])
    else: write(Path(sys.argv[1]) / 'C', sys.argv[2])
