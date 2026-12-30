#!/usr/bin/env python3
"""finish.py TREE: what Windows does at its first start outside of RUNONCE, done from the host.

TREE/C/NEODIR.REG is the registry as REGEDIT exported it (export.sh).
1. WINDOWS\\SYSBCKUP: MSGSRV32.EXE copies each file named below SessionManager\\CheckVerDLLs that lies in
   WINDOWS\\SYSTEM or WINDOWS there (the reference: 73 of the 78 names, each equal to its original).
2. The root of the drive, which Setup's code makes before its restart: WINBOOT.NEW becomes IO.SYS, COMMAND.NEW
   becomes COMMAND.COM (and WINDOWS\\COMMAND.COM), WINDOWS\\COMMAND\\DRVSPACE.BIN is also DRVSPACE.BIN and
   DBLSPACE.BIN, SULOGO.SYS goes, and MSDOS.SYS gets its [Paths] and its WinVer."""
import os, re, shutil, sys, struct, time
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent)); from regdiff import load
def child(folder, name):
    return next((p for p in folder.iterdir() if p.name.lower() == name.lower()), None) if folder and folder.is_dir() else None
def spellings(path):
    """Key names of an export as written (regdiff.load folds them)."""
    return {m.group(1).lower(): m.group(1).rsplit('\\', 1)[-1] for m in re.finditer(r'^\[([^\]\r\n]+)\]', path.read_bytes().decode('latin-1'), re.M)}
def keyboard(registry, flat, system):
    """The .KBD file of the CD's language, which Setup copies beside KBDUS.KBD: Keyboard Layouts\\<locale>, "layout file"."""
    text = lambda key, name: registry.get(key, {}).get(name, '""').strip('"')
    locale = text('hkey_users\\.default\\control panel\\international', 'locale').lower()
    name = text('hkey_local_machine\\system\\currentcontrolset\\control\\keyboard layouts\\' + locale, 'layout file')
    source = child(flat, name) if name else None
    if source and not child(system, name): shutil.copy2(source, system / name.upper())
    return name
def main():
    drive = Path(sys.argv[1]) / 'C'; windows = child(drive, 'windows')
    names = load(drive / 'NEODIR.REG').get('hkey_local_machine\\system\\currentcontrolset\\control\\sessionmanager\\checkverdlls', {})
    backup = child(windows, 'sysbckup') or windows / 'SYSBCKUP'; backup.mkdir(exist_ok=True); copied = 0
    for name in names:
        source = child(child(windows, 'system'), name) or child(windows, name)
        if source and source.is_file(): shutil.copyfile(source, backup / name.upper()); copied += 1
    print(f'SYSBCKUP: {copied} of {len(names)} files of CheckVerDLLs')
    print('keyboard layout of the CD:', keyboard(load(drive / 'NEODIR.REG'), Path(sys.argv[1]).parent / 'flat', child(windows, 'system')) or 'none')
    for old, new in (('winboot.new', 'IO.SYS'), ('command.new', 'COMMAND.COM')):
        if child(drive, old): child(drive, old).rename(drive / new)
    if child(drive, 'command.com'): shutil.copyfile(child(drive, 'command.com'), windows / 'COMMAND.COM')
    binary = child(child(windows, 'command'), 'drvspace.bin')
    for name in ('DRVSPACE.BIN', 'DBLSPACE.BIN'):
        if binary: shutil.copyfile(binary, drive / name)
    if child(drive, 'sulogo.sys'): child(drive, 'sulogo.sys').unlink()
    if child(windows, 'setver.win'): child(windows, 'setver.win').rename(windows / 'SETVER.EXE')   # as WINBOOT.NEW: the DOS files change names at the restart
    system = child(windows, 'system'); now = time.time()
    # SETVER.EXE's table of programs that are told another DOS version (length, name, major, minor) gets the names of
    # SETUPC.INF [SetverEntries] with version 7.10 after its last entry.
    setver = child(windows, 'setver.exe'); inf = child(child(drive, 'neoinf'), 'setupc.inf')
    if setver and inf:
        names = re.search(r'^\[SetverEntries\]\s*\n(.*?)^\[', inf.read_text('latin-1').replace('\r', ''), re.M | re.S).group(1).split()
        data = setver.read_bytes(); last = b'\x0cDBLSPACE.EXE\x06\x14'; at = data.find(last + b'\0') + len(last)
        added = b''.join(bytes([len(n)]) + n.encode('ascii') + b'\x07\x0a' for n in names)
        if at >= len(last) and not any(data[at:at + len(added)]): setver.write_bytes(data[:at] + added + data[at + len(added):])
    # Setup's own code writes into files as well. The DLLs it loads itself before Windows runs (precopy.inf) get the
    # Windows version they expect changed in their header (NE+3Eh): 4.00, and 3.10 for WINSOCK.DLL.
    for folder, name, version in ((windows, 'PIDGEN.DLL', 0x400), (system, 'NETAPI.DLL', 0x400), (system, 'NWNDS.DLL', 0x400), (system, 'DLCNDI.DLL', 0x400), (windows, 'WINSOCK.DLL', 0x30A)):
        path = child(folder, name)
        if path:
            data = bytearray(path.read_bytes()); ne = struct.unpack_from('<I', data, 0x3C)[0]
            if data[ne:ne + 2] == b'NE': struct.pack_into('<H', data, ne + 0x3E, version); path.write_bytes(data)
    # USER.EXE holds the owner, the organization and a place for the product ID as three padded texts of its strings.
    reg = load(drive / 'NEODIR.REG').get('hkey_local_machine\\software\\microsoft\\windows\\currentversion', {})
    text = lambda name: re.sub(r'\\(.)', r'\1', reg.get(name, '""')[1:-1]).encode('latin-1')   # REGEDIT writes \\ and \"
    user = child(system, 'user.exe')
    if user:
        data = user.read_bytes(); old = b'\x1e' + b'Unknown User'.ljust(30) + b'\x1e' + b'Unknown Organization'.ljust(30)
        new = b'\x1e' + text('registeredowner')[:30].ljust(30) + b'\x1e' + text('registeredorganization')[:30].ljust(30)
        if old in data: user.write_bytes(data.replace(old, new, 1).replace(b'\x17YYYYY-SSS-#######-ZZZZZ', b'\x17' + b' ' * 23, 1))
    for folder, name in ((drive, 'AUTOEXEC.BAT'), (drive, 'CONFIG.SYS'), (drive, 'NETLOG.TXT'), (windows, 'SYSTEM.CB'), (windows, 'HWINFO.DAT')):
        if child(folder, name): child(folder, name).rename(folder / name)   # Setup's own 16-bit code writes these
    msdos = child(drive, 'msdos.sys')
    if msdos:
        text = msdos.read_bytes().decode('latin-1').replace('WinVer=\r\n', 'WinVer=4.10.2222\r\n')
        paths = '[Paths]\r\nWinDir=C:\\WINDOWS\r\nWinBootDir=C:\\WINDOWS\r\nHostWinBootDrv=C\r\n\r\n'
        text = text.replace('[Paths]\r\n\r\n', paths) if '[Paths]\r\n\r\n' in text else text if '[Paths]\r\nWinDir' in text else paths + text
        if not text.startswith(';SYS'): text = ';SYS\r\n' + text
        msdos.unlink(); (drive / 'MSDOS.SYS').write_bytes(text.encode('latin-1'))
    # SYSTEM.CB (the SYSTEM.INI of safe mode) starts with the keyboard layout of SYSTEM.INI.
    cb = child(windows, 'system.cb'); ini = child(windows, 'system.ini')
    if cb and ini and not cb.read_bytes().startswith(b'[Keyboard]'):
        found = re.search(r'(?is)\[keyboard\].*?^layout\s*=\s*([^\r\n]*)', ini.read_text('latin-1'), re.M)
        cb.write_bytes(b'[Keyboard]\r\nlayout=' + (found.group(1).strip() if found else 'kbdus.kbd').encode('latin-1') + b'\r\n\r\n' + cb.read_bytes().rstrip(b'\r\n') + b'\r\n\r\n')
    # GDI takes the fonts of WIN.INI into the registry at Windows' first start and leaves the section empty.
    win = child(windows, 'win.ini')
    if win:
        text = win.read_bytes().decode('latin-1')
        text = re.sub(r'(?is)^\[fonts\]\r\n.*?(?=^\[)', '[Fonts]\r\n\r\n', text, count=1, flags=re.M)
        # What Windows' own parts write there at the first start, in the places an installation has them:
        # USER the wallpaper Setup shows (the file as the folder spells it), OLE one line for each class that has an
        # OLE 1 server (protocol\StdFileEditing\server), the spooler and MMSYSTEM their empty sections.
        paper = child(windows, '1stboot.bmp')
        if paper: text = re.sub(r'(?im)^Wallpaper=.*\r\n', lambda m: f'Wallpaper=C:\\WINDOWS\\{paper.name}\r\nTileWallpaper=1\r\nWallpaperStyle=0\r\n', text, count=1)
        text = text.replace('[ports]\r\n', '[Ports]\r\n')
        registry = load(drive / 'NEODIR.REG'); spelled = spellings(drive / 'NEODIR.REG'); classes = 'hkey_local_machine\\software\\classes\\'; lines = []
        value = lambda key: registry.get(key, {}).get('', '""').strip('"').replace('\\\\', '\\')
        for key in registry:
            if key.startswith(classes) and key.endswith('\\protocol\\stdfileediting\\server'):
                name = key[len(classes):].split('\\')[0]; real = spelled.get(classes + name, name)
                lines.append(f'{real}={value(classes + name)},{value(classes + name)},{value(key)},picture')
        # shortcut: the order OLE writes them in is taken from an installation (both references agree), not derived;
        # a class not in this list goes to the end. Upgrade when OLE's own pass runs.
        known = ['package', 'midfile', 'soundrec', 'mplayer', 'pbrush', 'paint.picture', 'wordpad.document.1', 'imaging.document', 'wangimage.document', 'avifile']
        lines.sort(key=lambda l: known.index(l.split('=')[0].lower()) if l.split('=')[0].lower() in known else len(known))
        text = re.sub(r'(?is)^\[Extensions\]\r\n.*?(?=^\[)', '', text, count=1, flags=re.M)
        text = re.sub(r'(?is)^\[embedding\]\r\n.*?(?=^\[)', lambda m: '[embedding]\r\n' + ''.join(l + '\r\n' for l in lines) + '\r\n[Extensions]\r\n\r\n', text, count=1, flags=re.M)
        if '[Devices]' not in text: text = text.replace('[MCI Extensions.BAK]', '[Devices]\r\n\r\n[PrinterPorts]\r\n\r\n[Sounds]\r\nSystemDefault=,\r\n\r\n[MCI Extensions.BAK]', 1)
        win.write_bytes(text.encode('latin-1'))
    # MMSYSTEM.DLL at Windows' first start: the INI lines the multimedia INFs left for it in the registry
    # (MediaResources\FilterList\fl.UpdateInis, each an UpdateInis line: file, section, old entry, new entry).
    # Neo98's own MMSYSTEM does not read the list. An installation gets WAVEMIX.INI from it; the lines for SYSTEM.INI
    # name entries that are not there.
    import csv
    for name, value in load(drive / 'NEODIR.REG').get('hkey_local_machine\\system\\currentcontrolset\\control\\mediaresources\\filterlist\\fl.updateinis', {}).items():
        if not name: continue
        fields = next(csv.reader([value[1:-1].replace('\\"', '"').replace('\\\\', '\\')])) + ['', '', '']
        file, section, old, new = (f.strip() for f in fields[:4])
        path = child(windows, file) or windows / file.upper(); text = path.read_bytes().decode('latin-1') if path.is_file() else ''
        blocks = re.split(r'(?m)^(?=\[)', text); at = next((i for i, b in enumerate(blocks) if b.lower().startswith(f'[{section.lower()}]')), None)
        if old and at is not None:
            pattern = re.escape(old).replace('\\*', '.*'); blocks[at] = re.sub(rf'(?im)^{pattern}\r?\n', '', blocks[at])
        if new:
            if at is None: blocks.append(f'[{section}]\r\n\r\n'); at = len(blocks) - 1
            key = new.split('=')[0]; lines = blocks[at].rstrip('\r\n').split('\r\n')
            same = [i for i, l in enumerate(lines) if l.split('=')[0].strip().lower() == key.lower() and not l.startswith('[')]
            if same: lines[same[0]] = new   # an entry that is there keeps its place
            else: lines.append(new)
            blocks[at] = '\r\n'.join(lines) + '\r\n\r\n'
        if ''.join(blocks) != text: path.write_bytes(''.join(blocks).encode('latin-1'))
    # HIDCI.DLL, the class installer of the HID devices, lies in WINDOWS as well as in SYSTEM after an installation.
    hid = child(system, 'hidci.dll')
    if hid and not child(windows, 'hidci.dll'): shutil.copyfile(hid, windows / 'HIDCI.DLL')
    # File times: a file Setup copies keeps the time of the CD. The pipeline lays some out again with the time of the
    # run, so every file that is still the CD's gets the CD's time back. Setup's own copies of its DLLs (the network
    # and detection ones it loads itself) carry the time of the installation, as do the files it writes into.
    cd = {}
    for p in (Path(sys.argv[1]).parent / 'flat').iterdir(): cd[p.name.lower()] = p
    fresh = {'wsock32.dll', 'dindi.dll', 'cfgwiz.dll', 'ndswan16.dll', 'mstcp.dll', 'issetup.dll', 'infrared.dll', 'rnasetup.dll', 'pppndi.dll',
             'netos.dll', 'netdi.dll', 'dskmaint.dll', 'lzexpand.dll', 'msprint.dll', 'sysdetmg.dll', 'hidci.dll'}
    # The DLLs of Windows 3.1's Setup that the wizard has loaded (shortcut: the names are those a reference shows, with
    # the time of the installation; the rule would be "what W98SETUP.BIN and SUWIN.EXE load from WININST0.400").
    fresh |= {'commctrl.dll', 'commdlg.dll', 'shell.dll', 'ver.dll'}
    # Files Setup changes or makes from a file of the CD and leaves with the CD's time: the name of the file it took.
    made = {'user.exe': 'user.exe', 'dblspace.bin': 'drvspace.bin', 'msn50.cab': 'drvspace.bin'}
    restored = 0
    for path in list(windows.rglob('*')) + list(drive.glob('*')) + list(drive.glob('[Pp]rogram [Ff]iles/[Oo]nline [Ss]ervices/*/*')):
        name = path.name.lower(); source = cd.get(name)
        if not path.is_file() or 'OPTIONS' in path.parts: continue
        if name in fresh:
            if path.parent == system and time.gmtime(path.stat().st_mtime).tm_year < 2000: os.utime(path, (now, now))
        elif name in made and int(path.stat().st_mtime) != int(cd[made[name]].stat().st_mtime):
            os.utime(path, (now, cd[made[name]].stat().st_mtime)); restored += 1
        elif source and path.stat().st_size == source.stat().st_size and int(path.stat().st_mtime) != int(source.stat().st_mtime) and path.read_bytes() == source.read_bytes():
            os.utime(path, (now, source.stat().st_mtime)); restored += 1
    print('times of the CD restored:', restored)
    print('root:', sorted(p.name for p in drive.iterdir() if p.is_file()))
if __name__ == '__main__': main()
