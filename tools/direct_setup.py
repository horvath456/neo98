#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Install Windows 98 from the CD without QEMU: Windows' own Setup engine runs inside Neo98.

The files of the CD's WIN98 folder are laid out by its INFs, SETUPX.DLL installs every section, class and device,
and RUNONCE.EXE runs the jobs of the first start, all as programs of neo98-cli (tools/direct_setup/install.py has the
steps and the reasons). tools/setup_win98.py installs this way wherever the build has a neo98-cli, and in a QEMU
machine otherwise or with --qemu; it checks the image and the folder before and writes the done-marker after.

A key Windows does not accept costs no restart: the tree before the key step stays in the work folder, and the next
run with the same image begins at the key.

Needs cabextract and nasm (the setup toolkit of a release has both, tools/setup_toolkit.py).
neo98-cli is built on Linux x64 and on macOS (neo98.py, cli_command); tools/mac_app.py puts it into Contents/MacOS,
where cli() looks.
Tried with the English, German, Spanish and Russian OEM CDs and the French one from a shop. What it does not get through
is installed in a QEMU machine after it (tools/setup_win98.py), as is every CD unsuited() names; the Russian one is not.
"""
import contextlib, math, os, shutil, struct, subprocess, sys, threading, time
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
sys.path.insert(0, str(TOOLS))
import win98_c, win98_iso

SCRIPTS = TOOLS / 'direct_setup'
# The cabinets the layout INFs name. Not MINI.CAB (the Windows 3.1 the DOS part of Setup starts on: its KRNL386.EXE
# and USER.EXE would hide the real ones), CHL99.CAB or WIN98_OL.CAB.
CABINETS = ('PRECOPY', 'BASE', 'NET', 'DRIVER', 'CATALOG', 'WIN98_')
COMMANDS = ('cabextract', 'nasm')


class Progress:
    """How far the installation is, in percent, for the setup windows: "progress: 42", a line of its own each time the
    number grows, between the "setup: ..." lines that name the step.

    Every step has a share, from installations timed on a Mac (M2) and on a PC. Inside a step the share fills by what
    the Windows program that runs has counted (C:\\NEOSEC.INI and the like). Where nothing counts it fills by the time
    the step should take, at the speed this computer had so far, and never quite reaches the end by that alone."""
    def __init__(self, shown=True):
        self.shown = shown; self.lock = threading.Lock(); self.last = -1; self.begun = None; self.ended = threading.Event()
        self.start = self.counted = self.end = 0; self.count = None; self.since = self.entered = time.monotonic(); self.thread = None

    def line(self, text):   # one write: the lines of two threads do not mix
        sys.stdout.write(text + '\n'); sys.stdout.flush()

    def step(self, start, end, text=None, count=None, counted=None):
        """The installation is at `start` percent, and the step that begins ends at `end`. count = (file, number, total)
        for a step that counts: number(text of the file) of total() are done. Where the count covers only the first part
        of the step, that part ends at `counted`."""
        with self.lock:
            now = time.monotonic()
            if self.begun is None: self.begun = (now, start)
            self.start, self.end, self.count, self.counted, self.since = start, end, count, end if counted is None else counted, now
            self.entered = now; self.waiting = True
            if text: self.line('setup: ' + text)
            self.show(start)
        if self.shown and not self.thread:
            self.thread = threading.Thread(target=self.watch, daemon=True); self.thread.start()

    def show(self, percent):
        percent = min(100, int(percent))
        if self.shown and percent > self.last: self.last = percent; self.line(f'progress: {percent}')

    def reached(self):
        """The part of self.count that is done, 0 to 1; 1 without one."""
        if not self.count: return 1
        file, number, total = self.count
        try: return min(1, number(Path(file).read_text('latin-1')) / total())
        except (OSError, ValueError, AttributeError, ZeroDivisionError): return 0   # not there yet, or just being written

    def tick(self):
        now = time.monotonic(); done = self.reached()
        began, first = self.begun
        speed = (self.entered - began) / (self.start - first) if self.start - first >= 5 else 1.5   # seconds for one percent
        if self.count and done < 1:
            self.since = now; share = self.counted - self.start
            # The program needs a moment before it counts the first one: a part of the share goes by time as well.
            self.waiting = self.waiting and not done
            if self.waiting: done = min(.4, (now - self.entered) / (share * speed) / 2)
            return self.show(self.start + share * done)
        start = self.counted if self.count else self.start
        part = (now - self.since) / max(.1, (self.end - start) * speed)
        self.show(start + (self.end - start) * min(.99, part if part < .8 else 1 - .2 * math.exp((.8 - part) / .2)))

    def watch(self):
        while not self.ended.wait(.5):
            with self.lock: self.tick()

    def close(self):
        self.ended.set()
        if self.thread: self.thread.join()


def cli():
    """neo98-cli: NEO98_CLI, the one of the package this script lies in (Linux: usr/bin, Mac: Contents/MacOS), or the
    one of a build. None: this build has none."""
    package = TOOLS.parent.parent.parent   # .parent, not parents[n]: a checkout may lie right below the root
    for path in (os.environ.get('NEO98_CLI'), package.parent / 'bin/neo98-cli', package / 'MacOS/neo98-cli',
                 TOOLS.parent / 'build/native-app/neo98-cli'):
        if path and Path(path).is_file():
            return Path(path)
    return None


def unsuited(iso):
    """Why this image is installed in a QEMU machine, or None. A CD that came with a PC (ProductType 9, "OEM") and one
    from a shop (1) differ in the product keys PIDGEN takes (tools/direct_setup/tools/productkey.py) and in one section
    of SETUPC.INF (tools/direct_setup/tools/direct.py)."""
    if not cli(): return 'this build has no neo98-cli'
    if win98_iso.product_type(iso) not in ('9', '1'): return 'this kind of CD has not been tried'
    return None


def win98_times(iso):
    """{name in small letters: seconds} of the WIN98 folder: the clock time the CD notes, read as local time, as
    cabextract reads the times of the cabinets. win98_iso.setup_files has checked the volume before."""
    def records(image, lba, size):
        image.seek(lba * 2048); data = image.read(size); at = 0
        while at < size:
            length = data[at]
            if not length: at = (at // 2048 + 1) * 2048; continue
            record = data[at:at + length]; at += length
            yield record[33:33 + record[32]].decode('ascii', 'replace').upper().split(';')[0], record
    with Path(iso).open('rb') as image:
        sector = 16   # the primary volume descriptor: not always the first one (a boot record can stand before it)
        while image.seek(sector * 2048) >= 0 and image.read(1) not in (b'\x01', b'\xff', b''):
            sector += 1
        image.seek(sector * 2048 + 156); root = image.read(34)
        folder = next(r for name, r in records(image, *struct.unpack_from('<I4xI', root, 2)) if name == 'WIN98')
        return {name.lower(): time.mktime((1900 + r[18], r[19], r[20], r[21], r[22], r[23], 0, 0, -1))
                for name, r in records(image, *struct.unpack_from('<I4xI', folder, 2)) if not r[25] & 2}


def unpack(iso, flat):
    """flat = the WIN98 folder as SETUPX may ask for it: the members of the cabinets, the loose files, the cabinets."""
    files = win98_iso.setup_files(iso); times = win98_times(iso); cabinets = []
    flat.mkdir()
    with Path(iso).open('rb') as image:
        for name, (lba, size, flags) in sorted(files.items()):
            if flags & 2: continue
            target = flat / name.lower()
            image.seek(lba * win98_iso.SECTOR)
            with target.open('wb') as out:
                for at in range(0, size, 1 << 20): out.write(image.read(min(1 << 20, size - at)))
            os.utime(target, (times[name.lower()], times[name.lower()]))
            if name.endswith('.CAB') and name.startswith(CABINETS) and name[:-4].rstrip('0123456789') in CABINETS:
                cabinets.append(target)
    # -L: small letters, as the names of the loose files. A member a later cabinet repeats is the same file.
    done = subprocess.run(['cabextract', '-q', '-L', '-d', str(flat / '.members'), *map(str, cabinets)], capture_output=True, text=True)
    if done.returncode and 'differing Set IDs' not in done.stderr:
        raise RuntimeError('The cabinets of the CD could not be unpacked: ' + done.stderr.strip()[-300:])
    for member in (flat / '.members').iterdir():
        member.replace(flat / member.name)   # a member wins over a loose file of its name, as on the CD Setup reads
    (flat / '.members').rmdir()


def install(iso, folder, work_root, key, record, percent=False):
    """Make `folder` drive C: from the checked image `iso` (its record of setup_win98.check_iso). False: Windows did
    not accept the key, and the next call goes on at the key. percent: with the lines of Progress."""
    with contextlib.closing(Progress(percent)) as progress:
        return carry_out(iso, folder, work_root, key, record, progress)


def of_the_cd(iso, record):
    """What the steps have to know about the CD. The record of a CD known by its checksum (tools/win98_isos.json) is
    shorter than the one of a CD known by its files."""
    import setup_win98
    settings = setup_win98.LANGUAGES[setup_win98.iso_language(record)]
    return {'NEO98_DIRECT_LOCALE': settings['locale'],
            'NEO98_DIRECT_KEYBOARD': settings['keyboard'],
            'NEO98_DIRECT_PRODUCT': record.get('product_type') or win98_iso.product_type(iso),
            'NEO98_DIRECT_PAGES': '%d %d' % setup_win98.code_pages(record)}


def carry_out(iso, folder, work_root, key, record, progress):
    import setup_win98
    missing = [name for name in COMMANDS if not shutil.which(name)]
    if missing:
        raise RuntimeError('Missing ' + ', '.join(missing) + '. Install: ' + ('sudo apt' if sys.platform.startswith('linux') else 'brew') + ' install ' + ' '.join(missing))
    # Absolute: the steps run with the work folder as their own.
    iso, folder, work_root = Path(iso).resolve(), Path(folder).absolute(), Path(work_root).absolute()
    work = work_root / ('direct-' + record['sha256'][:16])
    setup_win98.check_space(work, folder)
    if not (work / 'seeded').is_file():          # else: the last run stopped at the product key
        shutil.rmtree(work, ignore_errors=True)
        shutil.copytree(SCRIPTS, work, ignore=shutil.ignore_patterns('__pycache__'))
        progress.step(1, 2, 'unpacking the CD')
        unpack(iso, work / 'flat')
    os.environ.update(NEO98_DIRECT_WORK=str(work), NEO98_DIRECT_CLI=str(cli()), NEO98_DIRECT_ISO=str(iso),
                      NEO98_DIRECT_TOOLS=str(TOOLS), NEO98_DIRECT_TARGET=str(folder), NEO98_LOG_TO_FILE='0', **of_the_cd(iso, record))
    os.environ.setdefault('NEO98_CLI_IDLE_SKIP_MS', '10')   # nobody watches these programs (tools/neo98_cli.cpp)
    for name in ('NEO98_WIN98_ROOT', 'NEO98_APP_MODE'): os.environ.pop(name, None)

    def discard():
        # The folder only when this run made it (install.py notes that): one that appeared meanwhile is somebody's.
        if (work / 'target-made').is_file():
            shutil.rmtree(folder, ignore_errors=True); win98_c.journal(folder).unlink(missing_ok=True)
        shutil.rmtree(work, ignore_errors=True)
    # An empty folder, or what an attempt that did not end left there, makes way (setup_win98 has refused any other).
    if win98_c.ready(folder) or setup_win98.foreign_folder(folder): raise RuntimeError(f'{folder} is in use')
    shutil.rmtree(folder, ignore_errors=True); win98_c.journal(folder).unlink(missing_ok=True)
    sys.path.insert(0, str(work)); import install as steps
    try:
        if not steps.install(work, key, progress):
            return False
        if not (folder / 'WINDOWS').is_dir(): raise steps.Failed('drive C: was not made')
    except (Exception, SystemExit) as error:   # SystemExit: a step's sys.exit (direct.py, inside)
        log = Path(work_root) / 'direct-setup-failed.log'
        if (work / 'install.log').is_file(): shutil.copyfile(work / 'install.log', log)
        discard()
        reason = str(error) if isinstance(error, (steps.Failed, SystemExit)) else f'{type(error).__name__}: {error}'
        raise RuntimeError(f"Windows' Setup engine did not get through ({reason.replace(key, '...')}); its log is {log}") from None
    except BaseException:   # cancelled: a Windows program that runs ends with the exception (subprocess.run)
        discard()
        raise
    shutil.rmtree(work, ignore_errors=True)
    return True
