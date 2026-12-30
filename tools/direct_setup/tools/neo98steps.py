#!/usr/bin/env python3
"""neo98steps.py NEO98_TOOLS FOLDER ISO: what Neo98's setup does to a folder after QEMU's installation
(tools/setup_win98.py import_folder), with Neo98's own modules: its cleanup (the jobs of Windows' start that have
nothing to do here), the time zone of the answer file, the Glide driver, and the CD's cabinets on C:."""
import sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
import win98_c, win98_folder, win98_time_zone, win98_glide_driver, win98_cabs, win98_first_boot
folder = Path(sys.argv[2]); journal = win98_c.journal(folder)
# The marker of the import says "ready"; this folder is that only when setup has finished it (setup_win98.finish_folder).
(folder / win98_c.MARKER).unlink(missing_ok=True)
win98_folder.cleanup(folder, folder, journal)
win98_time_zone.apply(folder, journal)
win98_glide_driver.apply(folder, journal)
win98_first_boot.apply_wallpaper(folder, journal)   # RUNONCE's wallpaper restore, which Neo98's setup does itself (setup_win98.py)
win98_cabs.apply(Path(sys.argv[3]), folder, journal)
print('Neo98 steps done:', journal)
