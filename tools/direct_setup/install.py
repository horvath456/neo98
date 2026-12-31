# SPDX-License-Identifier: GPL-2.0-or-later
"""The steps of the setup without QEMU: Windows 98 installed from the CD's files by Windows' own Setup engine.

tools/direct_setup.py calls install(work, key, progress) with the environment set: NEO98_DIRECT_WORK (a copy of this folder
with flat/ = the unpacked WIN98 folder of the CD), NEO98_DIRECT_CLI (neo98-cli), NEO98_DIRECT_ISO, NEO98_DIRECT_TOOLS
(Neo98's tools/) and NEO98_DIRECT_TARGET (the folder that becomes drive C:). Every Windows program runs in neo98-cli
on the tree work/m; what they print is in work/install.log.
"""
import os, re, shutil, signal, subprocess, sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
KEY = 'HKEY_LOCAL_MACHINE\\Software\\Microsoft\\Windows\\CurrentVersion'
# The disk of a machine of Neo98's setup with QEMU, 2 GB (tools/setup_win98.py DISK_BYTES): Internet Explorer sets the
# limits of its cache from the size of the disk at the first start.
DISK_KB = '2092000'


class Failed(RuntimeError):
    pass


class Steps:
    def __init__(self, work, progress):
        self.work = Path(work); self.tree = self.work / 'm'; self.drive = self.tree / 'C'; self.progress = progress
        self.log = (self.work / 'install.log').open('a', encoding='latin-1', errors='replace')

    def note(self, text):
        self.log.write(text.rstrip('\n') + '\n'); self.log.flush()

    def run(self, seconds, exe, command, **extra):
        """One Windows program on the tree, without a window. Nobody watches: the time in which no program can run
        is skipped (tools/neo98_cli.cpp NEO98_CLI_IDLE_SKIP_MS). `seconds` is ample on a PC of 2020; twice that, and a
        minute at least, is the limit."""
        seconds = max(60, 2 * seconds)
        env = dict(os.environ, NEO98_SETTINGS_DIR=str(self.tree / 'cfg'), NEO98_LOG_TO_FILE='0', SDL_AUDIODRIVER='dummy',
                   SDL_VIDEODRIVER='dummy', NEO98_CLI_IDLE_SKIP_MS=os.environ.get('NEO98_CLI_IDLE_SKIP_MS', '10'), **extra)
        try:
            done = subprocess.run([os.environ['NEO98_DIRECT_CLI'], '--drive-c', str(self.drive), '--cdrom', os.environ['NEO98_DIRECT_ISO'],
                                   '--exe', exe, '--command', command, '--time-limit', str(seconds), '--screenshot', str(self.tree / 'shot.png')],
                                  env=env, stdin=subprocess.DEVNULL, capture_output=True, text=True, encoding='latin-1', timeout=seconds + 20)
            text = done.stdout + done.stderr
        except subprocess.TimeoutExpired as late:
            # The runner ends a program at its time limit by itself: past that it hangs, and nothing after it can be trusted.
            self.note(f'--- {command}\n' + (late.stdout or b'').decode('latin-1') + '\nneo98-cli did not end in time')
            raise Failed(f'{command.split()[0]} did not end')
        self.note(f'--- {command}\n{text}')
        # 124: ended at its time limit, in most cases before a window that waits for a person. What it had still to do is
        # missing then, so the installation is not one.
        if done.returncode == 124: raise Failed(f'{command.split()[0]} did not end within {seconds} s')
        return text

    def regedit(self, text):
        """A .REG text through Windows' own REGEDIT.EXE."""
        (self.drive / 'NEOCUT.REG').write_bytes(('REGEDIT4\r\n\r\n' + text.replace('\n', '\r\n')).encode('latin-1'))
        self.run(30, 'C:\\WINDOWS\\REGEDIT.EXE', 'REGEDIT.EXE /S C:\\NEOCUT.REG'); (self.drive / 'NEOCUT.REG').unlink()

    def tool(self, name, *arguments, input=None):
        """One of tools/*.py of this folder, in the work folder; a failure ends the installation."""
        child = subprocess.Popen([sys.executable, str(self.work / 'tools' / name), *map(str, arguments)], cwd=self.work,
                                 stdin=subprocess.PIPE if input else subprocess.DEVNULL, stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                 text=True, errors='replace', env=dict(os.environ, PYTHONDONTWRITEBYTECODE='1'), start_new_session=True)
        try:
            out, errors = child.communicate(input)
        except BaseException:   # cancelled: the Windows program the tool runs ends with it, not at its time limit
            os.killpg(child.pid, signal.SIGTERM); child.wait()
            raise
        self.note(f'--- {name}\n{out}{errors}')
        return subprocess.CompletedProcess(name, child.returncode, out, errors)

    def need(self, done, what):
        if done.returncode: raise Failed(what)

    def section(self, inf, section):
        self.run(15, 'C:\\WINDOWS\\RUNDLL.EXE', f'RUNDLL.EXE SETUPX.DLL,InstallHinfSection {section} 128 C:\\NEOINF\\{inf}')

    def hive(self, path, records=''):
        subprocess.run([os.environ['NEO98_DIRECT_CLI'], '--write-hive', str(path)], input=records, text=True, capture_output=True, check=True)

    def imported(self, source, target):
        """Neo98's own import of a folder (tools/win98_import.py): its file index and its preparation of the drive."""
        done = subprocess.run([sys.executable, str(Path(os.environ['NEO98_DIRECT_TOOLS']) / 'win98_import.py'), str(source), '--target', str(target)],
                              capture_output=True, text=True, errors='replace', env=dict(os.environ, PYTHONDONTWRITEBYTECODE='1'))
        self.note(f'--- win98_import {source}\n{done.stdout}{done.stderr}'); self.need(done, 'the files could not be made a drive of Neo98')

    def pages(self, folder):
        """The code pages of the CD's language on a drive (tools/win98_names.py), for the names of its files."""
        ansi, oem = os.environ['NEO98_DIRECT_PAGES'].split()
        if ansi != '1252': (folder / '.neo98-codepage').write_text(f'{ansi} {oem}\n')

    def spelled(self, folder, name):
        return next((p for p in folder.iterdir() if p.name.lower() == name.lower()), folder / name)

    # A fresh bare tree in m/C: files laid out by the INFs, empty hives, Neo98's import, and C:\NEOINF.
    # C:\NEOINF holds every file of the CD's WIN98 folder unpacked (flat/) plus the seed INFs. SETUPX looks for
    # a section's files beside its INF before it asks the registry's SourcePath, and keeps to the first folder
    # where it finds one: run from WINDOWS\INF it finds the INF itself there and then misses all the rest.
    def lay_out(self):
        sys.path.insert(0, str(self.work / 'tools')); from direct import Plan
        work = self.work; c = work / 'c'
        shutil.rmtree(c, ignore_errors=True); shutil.rmtree(self.tree, ignore_errors=True)
        self.need(self.tool('direct.py', 'flat', 'c'), 'the files of the CD could not be laid out')
        self.hive(c / 'WINDOWS/SYSTEM.DAT'); self.hive(c / 'WINDOWS/USER.DAT')
        (c / 'NEOINF').mkdir()
        for path in (work / 'flat').iterdir():
            if path.is_file(): os.link(path, c / 'NEOINF' / path.name)
        plan = Plan(work / 'flat'); plan.select()
        for source in {v[1].lower() for v in plan.files.values() if v[1].lower().endswith('.cab')}:   # cabinets Setup copies as files
            if not (c / 'NEOINF' / source).exists(): shutil.copyfile(plan.source[source], c / 'NEOINF' / source)
        (c / 'NEOINF/NEO98V.INF').open('w', newline='').write(plan.varldid_inf())
        (c / 'NEOINF/NEO98W.INF').open('w', newline='', encoding='latin-1').write(plan.winver_inf())
        for name in ('NEO98SRC.INF', 'NEO98F.INF'): shutil.copyfile(work / name, c / 'NEOINF' / name)
        self.pages(c)
        self.imported(c, self.drive); shutil.rmtree(c)
        # The values Setup's code writes before any INF runs.
        self.section('NEO98SRC.INF', 'Src'); self.section('NEO98F.INF', 'F'); self.section('NEO98V.INF', 'V')
        if not (self.drive / 'WINDOWS').is_dir(): raise Failed('the files of the CD could not be laid out')

    # Every section of the plan through SETUPX.DLL, in one Windows process.
    def sections(self):
        sys.path.insert(0, str(self.work / 'tools')); import mkpid; from direct import Plan
        plan = Plan(self.work / 'flat'); plan.select(); drive = self.drive
        ini = drive / 'NEOSEC.INI'; ini.unlink(missing_ok=True)
        last = lambda text: int(re.search(r'last=(\d+)', text).group(1))
        self.progress.step(15, 46, 'installing Windows 98', (ini, last, lambda: len(plan.sections)))
        (drive / 'NEOSEC.EXE').write_bytes(mkpid.sections([f'{section} 128 C:\\NEOINF\\{inf.upper()}' for inf, section in plan.sections]))
        self.run(300, 'C:\\NEOSEC.EXE', 'NEOSEC.EXE')
        last = last(ini.read_text('latin-1')) if ini.exists() else -1
        listing = {}
        for path, source, *_ in plan.files.values():
            target = drive / plan.place(path); folder = target.parent
            if folder not in listing: listing[folder] = {x.name.lower() for x in folder.iterdir()} if folder.is_dir() else set()
            if target.name.lower() not in listing[folder]:   # Windows wrote the name in its own case
                folder.mkdir(parents=True, exist_ok=True); shutil.copyfile(plan.source[source.lower()], target)
        for name in ('NEOSEC.EXE', 'NEOSEC.INI'): (drive / name).unlink(missing_ok=True)
        if last != len(plan.sections) - 1:
            raise Failed("Windows' Setup engine stopped at " + (' '.join(plan.sections[last + 1]) if last + 1 < len(plan.sections) else 'its end'))
        self.section('NEO98V.INF', 'L')   # the long names Setup leaves in VarLDID at its end

    def time_zone_jobs(self):
        """The names of the first-boot jobs that open Date/Time Properties: "Time zone", or what the CD's language calls it."""
        sys.path.insert(0, str(self.work / 'tools')); from inf import Inf
        names = set()
        for name in ('setupc.inf', 'winver.inf'):
            inf = Inf(self.work / 'flat' / name)
            for lines in list(inf.sections):
                for key, f in inf.items(lines):
                    if key is None and len(f) > 4 and inf.expand(f[1]).lower().endswith('\\runonce\\setup') and 'timedate.cpl' in f[4].lower():
                        names.add(inf.expand(f[2]))
        if not names: raise Failed('the job of the time zone was not found')
        return sorted(names)

    def first_boot(self):
        """Windows' first boot jobs, without waiting for a person."""
        drive = self.drive; run = self.run
        # One job would wait for a person and goes first: "Time zone" opens Date/Time Properties (it runs below, with the zone).
        # IOSCLASS.DLL, installing the CD-ROM drive, sets 40h in the MS-DOS mode option "CD-ROM" when a drive letter is a CD-ROM
        # already (SHELL.262 answers 5), that is when a real-mode driver serves one. At the first start of a real installation
        # none does; here the CD of the installation is drive D: all the time.
        # RUNONCE.EXE ends with the wallpaper restore Setup asks for (Setup "WallPaperRestore") and takes "HWSetup" away. Neo98's
        # setup hands over a drive on which that end is still to come and does it itself (tools/win98_first_boot.py,
        # FIRST-START.md), so the request is kept from RUNONCE here and put back, with HWSetup, after it.
        self.regedit(f'[{KEY}\\RunOnce\\Setup]\n' + ''.join(f'"{name}"=-\n' for name in self.time_zone_jobs()) + f'\n[{KEY}\\MS-DOSOptions\\CD-ROM]\n"Flags"=hex:00,00,00,00\n\n[{KEY}\\Setup]\n"WallPaperRestore"=-\n')
        # RUNONCE.EXE -m, as MSGSRV32 starts it while HWSetup is set, runs RunOnce\Setup, RunOnce and RunOnceEx.
        self.progress.step(75, 88, "preparing Windows' first start")
        jobs = run(300, 'C:\\WINDOWS\\SYSTEM\\RUNONCE.EXE', 'RUNONCE.EXE -m', NEO98_VOLUME_KB=DISK_KB)
        if 'CreateProcess application' not in jobs: raise Failed('the jobs of the first start did not run')
        # The catalog of each INF a device was installed from: SETUPX notes it below Setup\\SetupX\\Cert as INF\\CATALOG\\x.cat, and
        # RG2CATDB.EXE (Windows' own, one of the jobs above) enters those files into SYSTEM\\CatRoot and notes them below
        # SetupX\\Catalogs. On a real disk the files come into INF\\CATALOG after the job SUCATREG, which would take them
        # without a note; the copy from the CD is not seen to happen in the device installer here, so it is made by hand.
        # shortcut: a real installation has no catalog for the two protocol INFs (NETFAM, NETTRANS); the rule behind that is not found.
        self.progress.step(88, 97)
        journal = (self.tree / 'C.registry').read_bytes().decode('latin-1')
        catalog = self.spelled(self.spelled(drive / 'WINDOWS', 'INF'), 'CATALOG'); catalog.mkdir(exist_ok=True)
        for name in sorted({m.lower() for m in re.findall(r'(?i)SetupX\\Cert\\([a-z0-9_]*\.cat)', journal)} - {'netfam.cat', 'nettrans.cat'}):
            shutil.copy2(self.work / 'flat' / name, catalog / name)
        run(30, 'C:\\WINDOWS\\RG2CATDB.EXE', 'rg2catdb.exe -C')
        # SUCATREG.EXE (the RunOnce job, above) takes from CATALOG3.CAB the catalog of the INF of every device and of NET.INF and
        # NETCLI.INF, which it names itself, and notes each below SetupX\\Catalogs and INF\\OEM Name. It asks the 32-bit
        # CFGMGR32.DLL for the devices first, and that needs the driver \\.\CONFIGMG, which Neo98 does not offer: it ends there.
        # shortcut: its switch /i: does one INF without that question (the catalog beside it, as above); when Neo98 serves
        # \\.\CONFIGMG the job does all of this alone and these lines and the copies above can go.
        for name in ('net', 'netcli'):
            shutil.copy2(self.work / 'flat' / f'{name}.cat', catalog / f'{name}.cat')
            run(30, 'C:\\WINDOWS\\SYSTEM\\SUCATREG.EXE', f'SUCATREG.EXE /i:{name}.inf')
        # The INF of each installed device is opened once with the 32-bit SETUPAPI.DLL on a real disk (DEVMGR32.DLL, for the
        # interfaces of WDM devices), and SETUPAPI leaves its compiled copy, the .PNF, beside the INF and beside the layout
        # INFs it names. The device step here calls SETUPX alone, so SETUPAPI opens each INF now; the section named does not
        # exist. The same two protocol INFs as above are left out (NETDI installs them, without a devnode), and the two
        # SUCATREG names (no device). InstallHinfSection ends by starting "runonce -r", which would run the entries a real
        # installation keeps for later (^mm2ent and the like): RUNONCE.EXE is out of the way meanwhile.
        journal = (self.tree / 'C.registry').read_bytes().decode('latin-1')
        runonce = self.spelled(self.spelled(drive / 'WINDOWS', 'SYSTEM'), 'RUNONCE.EXE'); away = runonce.with_name(runonce.name + '.off')
        runonce.rename(away)
        for name in sorted({m.lower() for m in re.findall(r'(?i)OEM Name.{1,3}C:\\WINDOWS\\INF\\([a-z0-9_]*\.INF)', journal)}
                           - {'netfam.inf', 'nettrans.inf', 'net.inf', 'netcli.inf'}):
            run(20, 'C:\\WINDOWS\\RUNDLL32.EXE', f'rundll32.exe setupapi,InstallHinfSection NeoNone 128 C:\\WINDOWS\\INF\\{name}')
        away.rename(runonce)
        # InstallHinfSection's own entry for that runonce goes; HWSetup and the wallpaper request come back (above).
        self.regedit(f'[{KEY}\\RunOnce]\n"GrpConv"=-\n\n[{KEY}\\Setup]\n"HWSetup"="1"\n"WallPaperRestore"="1"\n')
        # A PC has no sound hardware at its first boot; Neo98 has a MIDI synthesizer, and MMSYS.CPL's job made it the instrument
        # of the MIDI mapper. shortcut: Neo98 has no switch to start without it, so the three entries are taken back here.
        self.regedit('[-HKEY_LOCAL_MACHINE\\System\\CurrentControlSet\\Control\\MediaProperties\\PrivateProperties\\Midi\\Ports\\NEO98 MIDI Synth]\n\n'
                     '[HKEY_LOCAL_MACHINE\\System\\CurrentControlSet\\Control\\MediaProperties\\PrivateProperties\\Midi\\Schemes\\Default\\00]\n@=""\n\n'
                     '[HKEY_USERS\\.Default\\Software\\Microsoft\\Windows\\CurrentVersion\\Multimedia\\MIDIMap]\n"CurrentInstrument"=""\n')
        # The time zone: Setup turns the Date/Time job of the first boot (taken out above) into "TIMEDATE.CPL,,/Z <zone>" when the
        # answer file names a TimeZone, as Neo98's does (tools/win98_time_zone.py ZONE). Windows' own page writes the zone into the
        # hive and removes TIMEZONE.INF's DisableAutoDaylightTimeSet.
        run(30, 'C:\\WINDOWS\\RUNDLL32.EXE', 'RUNDLL32.EXE SHELL32.DLL,Control_RunDLL TIMEDATE.CPL,,/Z W. Europe')
        # tools/setupvalues.py: the values Setup's own code leaves in its keys at the end (computed from this installation's
        # choices and its files) and firstboot.reg, what Windows writes at its first start.
        self.need(self.tool('setupvalues.py', self.tree, drive / 'NEOPOST.REG'), "the values of Setup's end could not be made")
        run(30, 'C:\\WINDOWS\\REGEDIT.EXE', 'REGEDIT.EXE /S C:\\NEOPOST.REG'); (drive / 'NEOPOST.REG').unlink()

    def finish(self):
        """The registry as text (Windows' own REGEDIT /E), the files Windows makes at its first start (tools/finish.py), real
        hives (tools/reg2hive.py), this installation's own files gone, and a fresh drive of Neo98 in the target."""
        drive = self.drive; export = drive / 'NEODIR.REG'; export.unlink(missing_ok=True)
        self.run(80, 'C:\\WINDOWS\\REGEDIT.EXE', 'REGEDIT.EXE /E C:\\NEODIR.REG')
        if not export.is_file() or not export.stat().st_size: raise Failed('the registry could not be read back')
        self.need(self.tool('finish.py', self.tree), 'the files of the first start could not be made')
        self.need(self.tool('reg2hive.py', export, drive / 'WINDOWS'), 'the registry could not be written')
        source = self.work / 'final-src'; shutil.rmtree(source, ignore_errors=True); drive.rename(source)
        shutil.rmtree(source / 'NEOINF'); export = source / 'NEODIR.REG'; export.unlink()
        for path in [*source.glob('.neo98-*'), *(self.spelled(self.spelled(source / 'WINDOWS', 'SYSTEM'), name) for name in ('OEMINFO.INI', 'OEMLOGO.BMP'))]:
            path.unlink(missing_ok=True)   # Neo98's own, written again at each start
        # From here the folder is this run's (direct_setup.install removes it after a failure): noted before the import,
        # which may be stopped between making the folder and returning, and only when nobody else has made one meanwhile.
        self.pages(source)
        if not Path(os.environ['NEO98_DIRECT_TARGET']).exists(): (self.work / 'target-made').touch()
        self.imported(source, os.environ['NEO98_DIRECT_TARGET'])
        self.need(self.tool('neo98steps.py', os.environ['NEO98_DIRECT_TOOLS'], os.environ['NEO98_DIRECT_TARGET'], os.environ['NEO98_DIRECT_ISO']),
                  'drive C: could not be finished')


def install(work, key, progress):
    """True when Windows is installed in NEO98_DIRECT_TARGET, False when Windows did not accept the key (the tree before
    the key step stays: the next call goes on there), Failed otherwise."""
    steps = Steps(work, progress); drive = steps.drive; run = steps.run

    def counted(name, tool):   # what a tool's program notes in C:\NAME.INI, of the number the tool left beside the tree
        done = {'NEOCLASS.INI': lambda text: len(re.findall(r'^\d+=', text, re.M)),
                'NEODEV.INI': lambda text: len(re.search(r'^r=(\w+)', text, re.M).group(1).rstrip('Z')) // 3}[name]
        return drive / name, done, lambda: int((steps.tree / tool).read_text())
    try:
        # The file "seeded" says the tree before the key is there: a run that stopped at the product key goes on from here.
        if not (steps.work / 'seeded').is_file():
            progress.step(2, 7, 'copying the Windows files'); steps.lay_out(); (steps.work / 'seeded').touch()
        # The product key: Windows' own check (SETUPX.DLL PIDGEN3, PIDGEN.DLL) must accept it, or nothing is installed.
        progress.step(7, 9, 'checking the product key')
        checked = steps.tool('productkey.py', 'm', input=key + '\n')
        if checked.returncode == 3: return False   # refused; any other failure is not the key's
        steps.need(checked, 'the product key could not be checked')
        (steps.work / 'seeded').unlink()
        # The device classes (Services\\Class) come first, as in Setup: its SYSTEM.1ST, the registry before the first boot, has
        # every class, and a section run later overwrites a class value (Media's Icon "0" over the "-1" of the class INFs).
        for name in ('classes.count', 'devices.count'): (steps.tree / name).unlink(missing_ok=True)
        progress.step(9, 15, 'preparing the devices', counted('NEOCLASS.INI', 'classes.count'))
        steps.need(steps.tool('classes.py', 'm', 400), 'the device classes could not be installed')
        # STI.INF's [ClassInstall] also writes Control\\StillImage\\Logging, and SYSTEM.1ST has no such key.
        # shortcut: what in Setup drops it is not found; only this key of a class INF is known to go, upgrade if another shows up.
        steps.regedit('[-HKEY_LOCAL_MACHINE\\System\\CurrentControlSet\\Control\\StillImage]\n')
        steps.sections()
        steps.need(steps.tool('upper83.py', 'm'), 'the names of the files could not be set')
        # At the restart after Setup's copying, WININIT.EXE (a DOS program) packs the drivers of SYSTEM\\VMM32 into VMM32.VXD for
        # Windows' kernel. Neo98 has no such kernel and reads neither, so they stay as Setup's copying left them.
        # The same restart: Setup's code gives the DOS files of the root their names (finish.py does the rest of the root at
        # the end). The first-boot jobs need COMMAND.COM: the shell makes "MS-DOS Prompt" a .PIF only when it finds the program.
        for path in list(drive.iterdir()):
            if path.name.upper() == 'WINBOOT.NEW': path.rename(drive / 'IO.SYS')
            if path.name.upper() == 'COMMAND.NEW':
                path.rename(drive / 'COMMAND.COM'); shutil.copy2(drive / 'COMMAND.COM', steps.spelled(drive / 'WINDOWS', 'COMMAND.COM'))
        # NETDI's queued calls (Setup\\NetSetup\\QueuedAPI): NETTRANS.INF [WSock2.Install] queues the Winsock 1 provider, and it
        # is the first of the catalog, before the ones the TCP/IP device brings.
        run(20, 'C:\\WINDOWS\\RUNDLL.EXE', 'rundll.exe netdi.dll,FirstBootCall')
        steps.need(steps.tool('machine.py'), 'the description of the PC could not be made')   # machine.reg
        # The devices of the machine (machine.reg): CONFIGMG's devnodes, installed by SETUPX.DLL's device installer and the
        # class installers. NETTRANS.INF copies SERVICES "only where it is missing" (flag 16). On a real disk the network
        # installer is the one that finds it missing, copies it and notes it in Control\\InstalledFiles; here the section
        # run before has it already.
        steps.spelled(drive / 'WINDOWS', 'SERVICES').unlink(missing_ok=True)
        # Every device is counted; after the last one the network's own installer works on, up to a third of the time they took.
        progress.step(46, 75, 'installing the devices', counted('NEODEV.INI', 'devices.count'), 69)
        steps.need(steps.tool('devices.py', 'm', 400), 'a device could not be installed')
        steps.need(steps.tool('upper83.py', 'm'), 'the names of the files could not be set')   # again: the installers are 16-bit code as well
        steps.first_boot()
        progress.step(97, 100, 'finishing drive C:')
        steps.finish()
        progress.step(100, 100, 'Windows 98 installed')
        return True
    finally:
        steps.log.close()
