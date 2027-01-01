#!/usr/bin/env python3
"""Lay the files of a Windows 98 SE installation out from the CD's cabinets by its INF files.

    direct.py FLAT TARGET     FLAT: every cabinet of WIN98 unpacked into one folder
"""
import collections, os, shutil, sys
from pathlib import Path
sys.path.insert(0, str(Path(__file__).parent))
from inf import Inf, split

LDID = {10: 'WINDOWS', 11: 'WINDOWS/SYSTEM', 12: 'WINDOWS/SYSTEM/IOSUBSYS', 13: 'WINDOWS/COMMAND', 17: 'WINDOWS/INF',
        18: 'WINDOWS/HELP', 20: 'WINDOWS/FONTS', 21: 'WINDOWS/SYSTEM/VIEWERS', 22: 'WINDOWS/SYSTEM/VMM32',
        23: 'WINDOWS/SYSTEM/COLOR', 24: '', 25: 'WINDOWS', 26: 'WINDOWS', 28: '', 30: '', 31: '', 34: 'WINDOWS'}

def inside(path):
    """The path, when it stays on the drive: an INF of a changed CD could name a place above it."""
    if '..' in path.replace('\\', '/').split('/'): sys.exit(f'An INF names a place outside drive C:: {path}')
    return path


class Plan:
    def __init__(self, flat):
        self.flat = Path(flat)
        self.source = {p.name.lower(): p for p in self.flat.iterdir()}
        self.infs = {n: Inf(p) for n, p in self.source.items() if n.endswith('.inf')}
        self.setup = self.infs['setuppp.inf']
        self.ldid = dict(LDID)
        for key, f in self.setup.items('varldid.lfn'):        # long names: the installed system has them
            f = [self.setup.expand(x) for x in f]
            self.ldid[int(key)] = (self.ldid[int(f[3])] + '/' + f[4]).strip('/')
        self.files = {}                  # lower target path -> (target path, source name, inf, section)
        self.missing, self.unknown, self.sections = [], collections.Counter(), []
        self.long = set()
        self.canon = {}                  # (folder, name) lower -> the spelling used
        self.renamed, self.rename_dir = {}, {}   # (folder, name) lower -> new name; group -> folder
        for name in self.setup.sections:         # the long names of Program Files and its folders
            if name.endswith('.sfn.reg'): self.renames(self.setup, name)
    def varldid_inf(self):
        """An INF whose section V writes ...\\Setup\\VarLDID as Setup does before it copies: SETUPX takes the
        directories from 28700 on (Program Files and below) from there, all with their short names, which is
        what an INF's line then writes (App Paths: C:\\PROGRA~1\\OUTLOO~1\\wab.exe). Section L is what Setup
        leaves at its end: the long name where the flag is 3 and the folder has a rename to one."""
        short = {24: 'C:', 25: 'C:\\WINDOWS'}; long = {}
        sfn = {int(k): [self.setup.expand(x) for x in f] for k, f in self.setup.items('varldid.sfn')}
        for key, f in self.setup.items('varldid.lfn'):
            n = int(key); f = [self.setup.expand(x) for x in f]; base = int(f[3])
            short[n] = short[base] + '\\' + (sfn[n][1] if n in sfn else f[4])
            if len(f) > 5 and f[5] == '3' and n in sfn and len(sfn[n]) > 2 and sfn[n][2]: long[n] = long.get(base, short[base]) + '\\' + f[4]
        line = lambda n, v: f'HKLM,Software\\Microsoft\\Windows\\CurrentVersion\\Setup\\VarLDID,{n},,"{v}"'
        lines = ['[Version]', 'Signature="$CHICAGO$"', '[V]', 'AddReg=V.Reg', '[L]', 'AddReg=L.Reg', '[V.Reg]']
        lines += [line(n, v) for n, v in sorted(short.items()) if n > 25] + ['[L.Reg]'] + [line(n, v) for n, v in sorted(long.items())]
        return '\r\n'.join(lines) + '\r\n'
    def resolve(self, path):
        inside(path)
        """A path with every component given its name after the renames of Windows (RenameFiles)."""
        out = []
        for part in [x for x in path.replace('\\', '/').split('/') if x]:
            seen = set()
            while ('/'.join(out).lower(), part.lower()) in self.renamed and part.lower() not in seen:
                seen.add(part.lower()); part = self.renamed[('/'.join(out).lower(), part.lower())]
            # One folder, one spelling: the INFs write MSINFO and MSInfo, and this host's file system would keep both.
            out.append(self.canon.setdefault(('/'.join(out).lower(), part.lower()), part))
        return '/'.join(out)
    def renames(self, inf, section):
        """AddReg lines for ...\\CurrentVersion\\RenameFiles\\<group>: the default value names the folder,
        each other value an old name and its data the new one (WININIT renames them at the next start)."""
        for key, f in inf.items(section):
            if key is not None or len(f) < 5 or '\\renamefiles\\' not in inf.expand(f[1]).lower(): continue
            group = inf.expand(f[1]).lower(); name = inf.expand(f[2])
            data = inf.expand(f[4], ldid=lambda n: 'C:/' + self.ldid.get(n, '?'))
            if not name: self.rename_dir[group] = self.resolve(data.replace('C:', '')); continue
            if group in self.rename_dir and data.split(',')[0]:
                new = inside(data.split(',')[0]); folder = self.rename_dir[group].lower()
                self.renamed[(folder, name.lower())] = new; self.canon[(folder, new.lower())] = new; self.long.add((folder, new.lower()))   # the long name wins
    def directory(self, inf, section):
        dirs = {k.lower(): f for k, f in inf.items('DestinationDirs') if k}
        f = dirs.get(section.lower()) or dirs.get('defaultdestdir')
        if not f or not f[0].isdigit() or int(f[0]) not in self.ldid:
            self.unknown[(inf.name, section, f[0] if f else None)] += 1; return None
        sub = inf.expand(f[1]).replace('\\', '/') if len(f) > 1 and f[1] else ''
        return '/'.join(x for x in (self.ldid[int(f[0])], sub) if x)
    def copy(self, inf, section):
        for name in ([section[1:]] if section.startswith('@') else None) or []:
            self.add(inf, 'DefaultDestDir', name, name)
        if section.startswith('@'): return
        for key, f in inf.items(section):
            if key is not None: continue
            target = inf.expand(f[0]); source = inf.expand(f[1]) if len(f) > 1 and f[1] else target
            # Flag 16 is "only where the file is missing": SETUPX has to find it missing, as on a new disk, to copy
            # it itself and to note it in Control\\InstalledFiles (NETTRANS.INF's SERVICES).
            if len(f) > 3 and f[3].strip().isdigit() and int(f[3]) & 16: continue
            if target: self.add(inf, section, target, source)
    def add(self, inf, section, target, source):
        directory = self.directory(inf, section)
        if directory is None: return
        if source.lower() not in self.source: self.missing.append((inf.name, section, source)); return
        path = inside((directory + '/' + target).strip('/'))
        self.files[path.lower()] = (path, source.lower(), inf.name, section)
    FILE_KEYS = ('copyfiles', 'delfiles', 'renfiles')
    def winver_inf(self):
        """WINVER1.INF with its cleanup section once more in two halves: [NeoFiles] and [NeoRest]."""
        inf = self.infs['winver1.inf']; halves = {True: [], False: []}
        for key, f in inf.items('NonWinVerSpecific'):
            if key: halves[key.lower() in self.FILE_KEYS].append(f'{key}={",".join(f)}')
        text = inf.path.read_bytes().decode('latin-1').rstrip('\x1a\r\n')
        return text + '\r\n\r\n[NeoFiles]\r\n' + '\r\n'.join(halves[True]) + '\r\n\r\n[NeoRest]\r\n' + '\r\n'.join(halves[False]) + '\r\n'
    def install(self, inf, section):
        self.sections.append(('NEO98W.INF', 'NeoRest') if (inf.name.lower(), section) == ('winver1.inf', 'NonWinVerSpecific') else (inf.name, section))
        for key, f in inf.items(section):
            if key and key.lower() == 'copyfiles':
                for name in f:
                    if name: self.copy(inf, name)
            if key and key.lower() == 'addreg':
                for name in f:
                    if name: self.renames(inf, name)
    def select(self, typical=True):
        names = ['setuppp.inf'] + [f[0].lower() for k, f in self.setup.items('load_inf')]
        # SETUPC.INF holds what Setup's code installs around the components of a clean installation
        # (the comments of the INF say when): the order of the INI files first, the root files' entries last.
        # A CD that came with a PC (ProductType 9 of SETUPPP.INF) and one from a shop (1) have a section each.
        product = next((f[0].strip() for key, f in self.setup.items('data') if key and key.lower() == 'producttype'), '9')
        for section in ('SetupNewWIN', 'Setup.OEMSKU' if product == '9' else 'Setup.RetailSKU', 'SetupMSDblSpace'):
            self.install(self.infs['setupc.inf'], section)
        # Setup works in two passes over all its sections: the files first (copy, delete, rename), the INI files and
        # the registry after. SETUPX here does one section at a time, and that shows in one place: WINVER1.INF
        # [NonWinVerSpecific], the cleanup of an older Windows, deletes CONTROL.INI, into which MOTOWN.INF, SHELL.INF and
        # STI.INF write. So its file lines go first of all (NEO98W.INF [NeoFiles]) and the rest stays in its place.
        # shortcut: only this section is split, upgrade to two passes if another delete meets a later write.
        names = list(dict.fromkeys(names)); self.sections.append(('NEO98W.INF', 'NeoFiles'))
        # The base of every INF first, the optional components after all of them (ENABLE.INF's device=*enable is the
        # last line of its section in an installation's SYSTEM.INI).
        loaded = [self.infs[name] for name in names if name in self.infs]
        self.missing += [(name, '', name) for name in names if name not in self.infs]
        for inf in loaded:
            for k, f in inf.items('BaseWinOptions'): self.install(inf, f[0])
        for inf in loaded:
            for k, f in inf.items('Optional Components'):
                kind = dict((k.lower(), v) for k, v in inf.items(f[0]) if k).get('installtype', ['0'])[0]
                # InstallType is a set of bits, one per kind of installation (compact, typical, portable, custom):
                # Neo98's answer file asks for kind 3, custom, so bit 8. Checked against [OptionalComponents] of SETUPLOG.TXT.
                if typical and kind.strip().isdigit() and int(kind) & 8: self.install(inf, f[0])
        # The keyboard is the one of the locale, as in the answer file of the setup in QEMU: MULTILNG.INF writes
        # Keyboard Layout\Preload, KEYB in AUTOEXEC.BAT and the layout of SYSTEM.CB.
        locale = os.environ.get('NEO98_DIRECT_LOCALE', 'L0409')
        # What Setup's code picks by itself, not through BaseWinOptions.
        # shortcut: fixed to a clean installation on a machine without network; SETUPLOG.TXT of an installation names them (GenInstall, Winver).
        keyboard = os.environ.get('NEO98_DIRECT_KEYBOARD', 'KEYBOARD_0000' + locale[1:])
        for name, section in (('predrv.inf', 'AlwaysInstall'), ('predrv.inf', 'CleanInstall'), ('predrv.inf', 'BaseCabInstall'),
                              ('predrv.inf', 'BaseClassWithoutNet'), ('winver.inf', 'winClean'),
                              ('locale.inf', locale), ('multilng.inf', keyboard), ('fonts.inf', 'INSTALL_SMALL_FONTS')):
            self.install(self.infs[name], section)
        # The network installer NETDI.DLL, as NETLOG.TXT of an installation records it: Dial-Up Adapter, TCP/IP and
        # Microsoft Family Logon, and Winsock from Setup's temporary folder (QueueNdiFileCopy).
        # shortcut: their .ndi sections write below the device's own key (HKR) and are left out, until NETDI itself runs.
        for name, section in (('netppp.inf', 'PPPMAC.Install'), ('nettrans.inf', 'WSock2.Install'), ('nettrans.inf', 'MSTCP.Install'), ('nettrans.inf', 'MSTCP.Install.WSock2'),
                              ('netfam.inf', 'FAMILY.Install')):
            self.install(self.infs[name], section)
        self.install(self.infs['setupc.inf'], 'SetupBeforeReboot')
        for ldid, name in ((11, 'wsock32.dll'), (25, 'winsock.dll')):
            path = self.ldid[ldid] + '/' + name; self.files[path.lower()] = (path, name, 'netdi.dll', 'QueueNdiFileCopy')
    def place(self, path):
        """Where a file of the plan lies on the drive: resolved, and a name that fits 8.3 in capitals as FAT keeps
        it, unless a RenameFiles line gave that very spelling (Stationery, Desktop)."""
        out = []
        for part in self.resolve(path).split('/'):
            given = self.canon.get(('/'.join(out).lower(), part.lower())) == part and ('/'.join(out).lower(), part.lower()) in self.long
            out.append(part if given or len(part) > 12 or ' ' in part else part.upper())
        return '/'.join(out)
    def write(self, target):
        target = Path(target)
        for path, source, _, _ in self.files.values():
            out = target / self.place(path); out.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(self.source[source], out)

if __name__ == '__main__':
    plan = Plan(sys.argv[1]); plan.select()
    print(len(plan.sections), 'sections,', len(plan.files), 'files,', len(plan.missing), 'missing sources,', len(plan.unknown), 'sections without a directory')
    print('missing', plan.missing[:12]); print('unknown', plan.unknown.most_common(8))
    print(collections.Counter(p.rsplit('/', 1)[0] if '/' in p else '' for p, *_ in plan.files.values()).most_common(25))
    if len(sys.argv) > 2: plan.write(sys.argv[2])
