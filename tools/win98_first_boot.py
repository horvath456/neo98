#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""What Windows 98 puts back at the end of its first boot, for a folder of setup.

On the first boot after the copy, SETUPX.DLL `CfgClean1stBoot /CLEAN` works
through `[Reg1stBootClean]` of MSDOS.INF ("lines to remove from the registry
during 1st boot"): it saves each listed value under
`HKLM\\Software\\Microsoft\\Windows\\CurrentVersion\\Setup\\Reg1stBootClean\\
<root>:<key>:<value>` (RootKey, SubKey, ValueName, DataString) and deletes it.
Among them are the `.Current` sounds of SystemStart, SystemExit, Open and Close
("disable sounds for startup and close program"), so the boots of setup stay
quiet. The RunOnce entry `RestoreCfgAuto` of MSDOS.INF,
`RUNDLL.EXE SETUPX.DLL,CfgClean1stBoot /RESTORE msdos.inf`, puts them back
on the same boot: enumerates the saved keys, creates
RootKey\\SubKey and sets ValueName to DataString as REG_SZ, then the saved key
is deleted, and the parent key once it is empty.

In the folder `setup` copies out of QEMU the restore never took effect: the
installation ends from the same RunOnce pass (NEO98Finish, tools/setup_win98.py),
the four saved keys are still in SYSTEM.DAT, and `SystemStart\\.Current` has no
value, so Windows started without "The Microsoft Sound". This module
writes what /RESTORE writes, as records of the registry journal beside the
folder; the hives stay as setup left them, like the time zone of
tools/win98_time_zone.py.

    build/analysis-venv/bin/python tools/win98_first_boot.py [--folder FOLDER] [--show]

The same pass ends with RUNONCE.EXE putting back the wallpaper Setup
replaced with its own picture (1STBOOT.BMP, blue, `HKU\\.Default\\Control
Panel\\Desktop` "Wallpaper" in SUBASE.INF): with
`HKLM\\...\\CurrentVersion\\Setup` "WallPaperRestore" "1" it deletes that value
(and "HWSetup" before it), writes Setup's "WallPaper" (empty after a new
installation) and "TileWallpaper" ("1" when there is none) into the user's
Desktop key and deletes the key RunOnce\\Setup (read in RUNONCE.EXE at
401917h to 401A8Eh). The folder still had the setup picture, and every
first desktop was blue; Windows 98 SE under QEMU shows the teal desktop
after the same first boot. `wallpaper_records` writes what RUNONCE writes,
except the deletion of RunOnce\\Setup, whose programs the first start of
Neo98's shell still runs (FIRST-START.md).

Without --show it appends the records to the journal of the folder, once (the
saved keys are gone afterwards). Run it with NEO98 closed.
"""
from __future__ import annotations

import argparse
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import import_registry  # noqa: E402
import win98_c  # noqa: E402
import win98_folder  # noqa: E402

SAVED = "Software\\Microsoft\\Windows\\CurrentVersion\\Setup\\Reg1stBootClean"
# turns the RootKey text into a handle. HKCU of Win98 without user
# profiles is HKU\.Default, the key the journal names for it.
ROOTS = {"HKLM": "HKEY_LOCAL_MACHINE", "HKCU": "HKEY_USERS\\.Default", "HKU": "HKEY_USERS",
         "HKCR": "HKEY_LOCAL_MACHINE\\Software\\Classes"}
REG_SZ = 1


def saved(folder):
    """The saved values of the folder's SYSTEM.DAT, in the order SETUPX
    enumerates them: (saved key, root, key, value name, data)."""
    hive = import_registry.parse(Path(folder) / "WINDOWS/SYSTEM.DAT")["tree"]
    encoding = win98_c.ansi_encoding(folder)
    parent = SAVED.lower()
    out = []
    for lower, (full, name, path, values) in hive.items():
        if path.lower() != parent:
            continue
        fields = {value.lower(): payload.rstrip(b"\0").decode(encoding, "surrogateescape") for value, kind, payload in values}
        root = ROOTS.get(fields.get("rootkey", "").upper())
        if root is None or "subkey" not in fields:
            continue
        out.append((full, root, fields["subkey"], fields.get("valuename", ""), fields.get("datastring", "")))
    return out


SETUP = "Software\\Microsoft\\Windows\\CurrentVersion\\Setup"
DESKTOP = "HKEY_USERS\\.Default\\Control Panel\\Desktop"


def setup_values(folder):
    """The values of HKLM\\...\\CurrentVersion\\Setup in the folder's SYSTEM.DAT."""
    system = Path(folder) / "WINDOWS/SYSTEM.DAT"
    if not system.is_file():
        return {}
    encoding = win98_c.ansi_encoding(folder)
    hive = import_registry.parse(system)["tree"]
    for lower, (full, name, path, values) in hive.items():
        if full.lower() == SETUP.lower():
            return {value.lower(): payload.rstrip(b"\0").decode(encoding, "surrogateescape") for value, kind, payload in values}
    return {}


def wallpaper_records(folder):
    """The journal records of RUNONCE.EXE's wallpaper restore for the folder,
    or none when Setup asks for no restore."""
    encoding = win98_c.ansi_encoding(folder)
    values = setup_values(folder)
    if values.get("wallpaperrestore", "").strip() != "1":
        return []
    setup = "HKEY_LOCAL_MACHINE\\" + SETUP
    out = [win98_folder.journal_record(4, setup, "HWSetup"), win98_folder.journal_record(4, setup, "WallPaperRestore"),
           win98_folder.journal_record(1, DESKTOP)]
    # RegSetValueExA with lstrlenA bytes; the registry of Windows 98 keeps
    # the terminating zero, and an empty string reads back as one byte
    # (tools/program_walk_fixture.c).
    for name, data in (("TileWallpaper", values.get("tilewallpaper", "1")), ("Wallpaper", values.get("wallpaper", ""))):
        raw = data.encode(encoding, "surrogateescape") + b"\0"
        out.append(win98_folder.journal_record(3, DESKTOP, name) + struct.pack("<II", REG_SZ, len(raw)) + raw)
    return out


def wallpaper_chosen(journal):
    """Whether the journal sets the Desktop key's wallpaper itself: the user
    has chosen one since setup, and the restore would undo the choice."""
    journal = Path(journal)
    if not journal.is_file():
        return False
    body = journal.read_bytes()[len(win98_folder.JOURNAL_SIGNATURE):]
    roots = (DESKTOP.upper(), "HKEY_CURRENT_USER\\CONTROL PANEL\\DESKTOP")
    return any(kind == 3 and path.upper() in roots and name.upper() == "WALLPAPER"
               for kind, path, name in win98_folder.journal_walk(body))


def apply_wallpaper(folder, journal=None):
    """RUNONCE's wallpaper restore for a folder of an earlier setup, once,
    unless the user has chosen a wallpaper since. Returns whether it wrote."""
    journal = Path(journal or win98_c.journal(folder))
    if wallpaper_applied(journal) or wallpaper_chosen(journal):
        return False
    rows = wallpaper_records(folder)
    if not rows:
        return False
    existing = journal.read_bytes() if journal.is_file() else b""
    if not existing.startswith(win98_folder.JOURNAL_SIGNATURE):
        existing = win98_folder.JOURNAL_SIGNATURE
    journal.parent.mkdir(parents=True, exist_ok=True)
    journal.write_bytes(existing + b"".join(rows))
    return True


def records(folder):
    """The journal records of CfgClean1stBoot /RESTORE for the folder."""
    rows = saved(folder)
    encoding = win98_c.ansi_encoding(folder)
    out = []
    for key, root, subkey, name, data in rows:
        path = root + "\\" + subkey
        raw = data.encode(encoding, "surrogateescape") + b"\0"
        out.append(win98_folder.journal_record(1, path, encoding=encoding))
        out.append(win98_folder.journal_record(3, path, name, encoding=encoding) + struct.pack("<II", REG_SZ, len(raw)) + raw)
        out.append(win98_folder.journal_record(2, "HKEY_LOCAL_MACHINE\\" + key, encoding=encoding))
    if rows:
        out.append(win98_folder.journal_record(2, "HKEY_LOCAL_MACHINE\\" + SAVED))
    return out


def applied(journal):
    """Whether the journal already deletes the key of the saved values."""
    journal = Path(journal)
    if not journal.is_file():
        return False
    body = journal.read_bytes()[len(win98_folder.JOURNAL_SIGNATURE):]
    target = ("HKEY_LOCAL_MACHINE\\" + SAVED).upper()
    return any(kind == 2 and path.upper() == target for kind, path, _ in win98_folder.journal_walk(body))


def wallpaper_applied(journal):
    """Whether the journal already holds RUNONCE's deletion of WallPaperRestore."""
    journal = Path(journal)
    if not journal.is_file():
        return False
    body = journal.read_bytes()[len(win98_folder.JOURNAL_SIGNATURE):]
    target = ("HKEY_LOCAL_MACHINE\\" + SETUP).upper()
    return any(kind == 4 and path.upper() == target and name.upper() == "WALLPAPERRESTORE"
               for kind, path, name in win98_folder.journal_walk(body))


def apply(folder, journal=None):
    """Append the restore to the journal beside `folder`, once. Returns the
    number of values restored."""
    journal = Path(journal or win98_c.journal(folder))
    rows = [] if applied(journal) else records(folder)
    wallpaper = [] if wallpaper_applied(journal) else wallpaper_records(folder)
    if not rows and not wallpaper:
        return 0
    restored = len(saved(folder)) if rows else 0
    rows = rows + wallpaper
    existing = journal.read_bytes() if journal.is_file() else b""
    if not existing.startswith(win98_folder.JOURNAL_SIGNATURE):
        existing = win98_folder.JOURNAL_SIGNATURE
    journal.parent.mkdir(parents=True, exist_ok=True)
    journal.write_bytes(existing + b"".join(rows))
    return restored + (1 if wallpaper else 0)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__.split("\n", 1)[0])
    parser.add_argument("--folder", type=Path, default=win98_c.FOLDER)
    parser.add_argument("--show", action="store_true", help="only print the saved values")
    args = parser.parse_args(argv)
    if args.show:
        for key, root, subkey, name, data in saved(args.folder):
            print(f"{root}\\{subkey} [{name or '(Standard)'}] = {data!r}")
        return 0
    win98_c.require(args.folder)
    journal = win98_c.journal(args.folder)
    restored = apply(args.folder, journal)
    # The autostart entries the cleanup removes stay removed after the
    # restore (SchedulingAgent is one of the saved values).
    if restored:
        win98_folder.registry_overlay(args.folder, journal)
    print(f"Restored {restored} first-boot values to {journal}" if restored
          else f"Nothing to restore: {journal} already contains the values or SYSTEM.DAT has no saved values")
    return 0


if __name__ == "__main__":
    sys.exit(main())
