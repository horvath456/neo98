#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-or-later
"""Build the pinned DOSBox Pure core for the ARM64 host as a static library.

DOSBox Pure is the DOS runtime of NEO98: an original DOS program runs in it,
and the core is compiled natively for ARM64 and linked into the host runners.
This script follows tools/build_unicorn_host.py. The pinned tree under
`third_party/dosbox-pure` is never edited; it is cloned into
`build/dosbox-pure-host/source`, the NEO98 patches are written into the clone,
and every translation unit of the upstream Makefile is compiled into
`build/dosbox-pure-host/lib/libdosbox-pure.a`. tools/dosbox_pure_neo98.h is
copied into the clone as neo98_dbp.h; it is the interface the patches add.


The build is skipped when the stamp matches: same patched sources, same
interface header, same compiler, same flags, same import manifest.

    build/analysis-venv/bin/python tools/build_dosbox_pure.py [--force] [--jobs N]
"""
from __future__ import annotations

import argparse
import concurrent.futures
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'third_party/dosbox-pure'
OUT = ROOT / 'build/dosbox-pure-host'
INTERFACE = ROOT / 'tools/dosbox_pure_neo98.h'
# Copied into the clone beside the interface: the record of the 3dfx Voodoo,
# which the interface includes, and the code voodoo.cpp includes (patch_voodoo).
EXTRA = {'neo98_adc.inc': ROOT / 'tools/dosbox_pure_adc.inc', 'dos_voodoo_frame.h': ROOT / 'src/dos_voodoo_frame.h', 'neo98_voodoo.inc': ROOT / 'tools/dosbox_pure_voodoo.inc',
         'neo98_serial.inc': ROOT / 'tools/dosbox_pure_serial.inc',
         'neo98_paste.inc': ROOT / 'tools/dosbox_pure_paste.inc',
         'neo98_files.inc': ROOT / 'tools/dosbox_pure_files.inc',
         'neo98_clipboard.inc': ROOT / 'tools/dosbox_pure_clipboard.inc',
         'neo98_dpmi.inc': ROOT / 'tools/dosbox_pure_dpmi.inc',
         'neo98_packet.inc': ROOT / 'tools/dosbox_pure_packet.inc'}
# An extra file only one translation unit includes: a change compiles that unit alone.
INCLUDED_BY = {'neo98_adc.inc': 'src/hardware/sblaster.cpp', 'neo98_voodoo.inc': 'src/hardware/voodoo.cpp',
               'neo98_serial.inc': 'src/hardware/serialport/serialport.cpp',
               'neo98_paste.inc': 'dosbox_pure_libretro.cpp',
               'neo98_files.inc': 'dosbox_pure_libretro.cpp',
               'neo98_clipboard.inc': 'dosbox_pure_libretro.cpp',
               'neo98_dpmi.inc': 'dosbox_pure_libretro.cpp',
               'neo98_packet.inc': 'dosbox_pure_libretro.cpp'}
LIBRARY_NAME = 'libdosbox-pure.a'
# The same objects as a dynamic library that exports the libretro entry points
# and the shared state alone. The host loads one copy of it per DOS session,
# because the core keeps its machine in globals.
DYLIB_NAME = ('dosbox-pure.dll' if sys.platform == 'win32' else
              'libdosbox-pure.so' if sys.platform.startswith('linux') else 'libdosbox-pure.dylib')
EXPORTS = ['_retro_set_environment', '_retro_set_video_refresh', '_retro_set_audio_sample',
           '_retro_set_audio_sample_batch', '_retro_set_input_poll', '_retro_set_input_state', '_retro_init',
           '_retro_deinit', '_retro_load_game', '_retro_unload_game', '_retro_run', '_retro_get_system_av_info',
           '_retro_serialize_size', '_retro_serialize', '_retro_unserialize', # saved states
           '__Z14DBP_Neo98Statev']  # Neo98DbpState *DBP_Neo98State, C++ linkage
# The flags of the upstream Makefile for a macOS build, without the shared
# library bits. The dynamic recompiler for ARM64 is built (C_DYNREC with
# risc_armv8le.h, include/config.h); its code cache lives in MAP_JIT memory
# (patch_dyn_cache below), and the core option "core" chooses it.
# -flto: measured on 24 September 2026 with tools/bench_dos_vm.py, the
# interpreter at cycles=max runs 13 percent faster (median of seven runs,
# 5.17 s against 5.93 s), the recompiler is unchanged; -O3 did not measurably
# help, and -mcpu=apple-m1 is the default of the arm64 macOS target already
# (the library is byte for byte the same).
# The compiler of the system (Xcode or the Command Line Tools), not the first
# clang++ on PATH. Every object is LLVM bitcode (-flto), and the system linker
# reads it with the libLTO of the system; the Homebrew clang that
# neo98.tool_environment puts first on PATH writes a newer bitcode that this
# linker rejects ("Unknown attribute kind"), so the core failed to link in the
# host suite while it built from a plain shell.
CXX = '/usr/bin/clang++'
FLAGS = ['-std=gnu++11', '-O2', '-flto', '-DNDEBUG', '-fomit-frame-pointer', '-fexceptions',
         '-Wno-address-of-packed-member', '-Wno-format', '-Wno-switch', '-Wno-psabi',
         '-Wno-unknown-warning-option', '-Wno-deprecated-declarations', '-Wno-deprecated',
         '-D__LIBRETRO__', '-D_FILE_OFFSET_BITS=64', '-pthread',
         '-fno-ident', '-ffunction-sections']
# Flags no saved state depends on: they are part of the build identity, not of
# archive_identity. On an Intel Mac the core keeps its frame pointers: without
# them the system's unwinder loses its way through these frames, and the
# exception that ends a DOS machine whose program still runs
# (Neo98DosShutdown) ended the whole host instead.
MACHINE_FLAGS = ['-fno-omit-frame-pointer'] if sys.platform == 'darwin' and platform.machine() == 'x86_64' else []
if sys.platform.startswith('linux') or sys.platform == 'win32':
    sys.path.insert(0, str(ROOT))
    import neo98
    CXX = shutil.which('clang++', path=neo98.tool_environment()['PATH'])
    FLAGS += ['-fPIC']
if sys.platform == 'win32':
    DYLIB_NAME = 'dosbox-pure.dll'
    if platform.machine().lower() in ('arm64', 'aarch64'):
        FLAGS += ['-ffixed-x18']
    FLAGS += ['-DWIN32', '-D_WIN32', '-include', str(ROOT / 'tools/dosbox_windows_prelude.h')]


def replace_once(text, marker, replacement):
    assert text.count(marker) == 1, 'marker not found exactly once: ' + marker[:60]
    return text.replace(marker, replacement)


def patch_libretro(text):
    """The NEO98 hooks in the libretro core.

    1. The interface header and the shared state.
    2. Z:NEO98END.COM, the last line of the autoexec: it reads the DOS return
       code of the program and ends the shell, the way PUREMENU -FINISH ends it
       when the menu time is zero.
    3. The drives: the host directories of NEO98 instead of the content path.
    4. The autoexec: working directory, program, NEO98END.
    5. The end: when the machine has stopped the core reports it to the host
       instead of opening its own menu or asking the frontend to shut down.
    """
    text = replace_once(text, '#include "core_options.h"\n', '''#include "core_options.h"
#include "include/dos_inc.h"
#include "neo98_dbp.h"
// NEO98: the state the host shares with the core.
static Neo98DbpState DBP_Neo98;
Neo98DbpState* DBP_Neo98State() { return &DBP_Neo98; }
void DBP_Neo98MouseSteps() { DBP_Neo98.mouse_steps = true; }
bool DBP_Neo98Active() { return DBP_Neo98.active; }
const char* DBP_Neo98Environment() { return DBP_Neo98.environment; }
// NEO98: what the machine's shell says, in the words of Windows 98's
// COMMAND.COM. The shell still runs the autoexec: the PIF's batch file and
// the program; its own wording ("Illegal command", "Drive L does not
// exist! You must mount it first") is DOSBox's. Null keeps the core's.
const char* DBP_Neo98Message(const char* name)
{
	if (!DBP_Neo98.active) return NULL;
	static const char* const words[][2] = {
		{ "SHELL_EXECUTE_ILLEGAL_COMMAND", "Bad command or file name\\n" },
		{ "SHELL_EXECUTE_DRIVE_NOT_FOUND", "Invalid drive specification\\n" },
		{ "SHELL_ILLEGAL_PATH", "Invalid directory\\n" },
		{ "SHELL_ILLEGAL_SWITCH", "Invalid switch - %s\\n" },
		{ "SHELL_MISSING_PARAMETER", "Required parameter missing\\n" },
		{ "SHELL_SYNTAXERROR", "Syntax error\\n" },
		{ "SHELL_CMD_CHDIR_ERROR", "Invalid directory\\n" },
		{ "SHELL_CMD_CHDIR_HINT", "" },
		{ "SHELL_CMD_CHDIR_HINT_2", "" },
		{ "SHELL_CMD_CHDIR_HINT_3", "" },
		{ "SHELL_CMD_MKDIR_ERROR", "Unable to create directory\\n" },
		{ "SHELL_CMD_RMDIR_ERROR", "Invalid path, not directory,\\nor directory not empty\\n" },
		{ "SHELL_CMD_DEL_ERROR", "Access denied\\n" },
		{ "SHELL_CMD_FILE_NOT_FOUND", "File not found\\n" },
		{ "SHELL_CMD_SET_OUT_OF_SPACE", "Out of environment space\\n" },
		{ "SHELL_CMD_GOTO_LABEL_NOT_FOUND", "Label not found\\n" },
		{ "SHELL_CMD_GOTO_MISSING_LABEL", "Label not found\\n" },
		{ "SHELL_CMD_ECHO_ON", "ECHO is on\\n" },
		{ "SHELL_CMD_ECHO_OFF", "ECHO is off\\n" },
		{ "SHELL_CMD_PAUSE", "Press any key to continue . . .\\n" },
	};
	for (const auto& w : words) if (!strcmp(name, w[0])) return w[1];
	return NULL;
}
''')
    text = replace_once(text, 'static void init_dosbox_load_dosboxconf(', '''// NEO98: Z:NEO98END.COM. The autoexec runs it after the program. The DOS
// return code is what INT 21h/4Ch left behind; ending the first shell stops
// the machine, and retro_run then reports the end to the host.
// NEO98: the code of the last program that ended other than the command
// interpreter, a Windows program DOS handed over included: a batch file runs
// in COMMAND.COM /C, whose own code is no answer, and the window of a batch
// file ends with the code of its last program, as it did when the
// machine's shell ran it.
static Bit8u neo98_program_code;
static bool neo98_program_ended;
void DBP_Neo98ProgramCode(Bit16u psp, Bit8u code)
{
	if (psp)
	{
		char name[9];
		DOS_MCB((Bit16u)(psp - 1)).GetFileName(name);
		if (!strcasecmp(name, "COMMAND")) return;
	}
	neo98_program_code = code;
	neo98_program_ended = true;
}

struct DBP_Neo98EndProgramImpl : Program
{
	virtual void Run() override
	{
		DBP_Neo98.exit_code = dos.return_code;
		if (neo98_program_ended && strstr(DBP_Neo98.command, "COMMAND.COM /C ")) DBP_Neo98.exit_code = neo98_program_code;
		DBP_Neo98.program_finished = true;
		// Let the machine draw the screen the program left behind before it
		// stops: a program that prints and ends inside one frame would leave
		// no picture otherwise. Two frames, counted by GFX_EndUpdate.
		const Bit32u start = dbp_framecount;
		while (dbp_framecount < start + 2 && !first_shell->exit) CALLBACK_Idle();
		first_shell->exit = true;
	}
};
static void DBP_Neo98EndProgram(Program** make) { *make = new DBP_Neo98EndProgramImpl; }

// NEO98: Z:NEO98LIN.COM, the Initial size of the PIF's Screen page. What
// Windows 98 SE's DOS box does on a VGA for 43 and for 50 lines alike: 400
// scan lines (INT 10h AH=12h BL=30h), text mode 3, then the 8x8 font of the
// video BIOS with the rows recomputed (INT 10h AX=1112h), which makes 50
// rows: a program of a PIF of 43 lines found 50 rows of 8-pixel characters
// (tools/dos_probe_fixture.asm, R; tools/dos_window_fixture.c, rows).
struct DBP_Neo98LinesImpl : Program
{
	virtual void Run() override
	{
		const unsigned rows = DBP_Neo98.lines;
		if (rows != 43 && rows != 50) return;
		reg_ax = 0x1202; reg_bl = 0x30; CALLBACK_RunRealInt(0x10);
		reg_ax = 0x0003; CALLBACK_RunRealInt(0x10);
		reg_ax = 0x1112; reg_bl = 0; CALLBACK_RunRealInt(0x10);
	}
};
static void DBP_Neo98Lines(Program** make) { *make = new DBP_Neo98LinesImpl; }

// NEO98: DOS was asked to run a Windows program. Record it for the host with
// the DOS current directory; the DOS side goes on as if the program had
// returned at once, which is what a DOS box under Win98 does as well.
bool DBP_Neo98TextScreen(unsigned *columns, unsigned *rows, unsigned short *cells, unsigned capacity);
void DBP_Neo98PutScreen(unsigned columns, unsigned rows, const unsigned short *cells, unsigned column, unsigned row, unsigned start, unsigned end);
static void DBP_Neo98StandardHandles();
static void DBP_Neo98StandardHandlesBack();
static void DBP_Neo98ScreenHook();
void DBP_Neo98CtrlCOnce(); // neo98_files.inc
void DBP_Neo98LaunchWindows(const char* program, const char* arguments, bool wait)
{
	// One request at a time: a batch file that starts two Windows programs
	// inside one frame overwrote the first before the host read it.
	while (DBP_Neo98.windows_seen != DBP_Neo98.windows_request && !first_shell->exit) CALLBACK_Idle();
	safe_strncpy(DBP_Neo98.windows_program, program, sizeof(DBP_Neo98.windows_program));
	safe_strncpy(DBP_Neo98.windows_arguments, arguments, sizeof(DBP_Neo98.windows_arguments));
	char dir[DOS_PATHLENGTH + 4] = { (char)('A' + DOS_GetDefaultDrive()), ':', '\\\\', 0 };
	DOS_GetCurrentDir(0, dir + 3);
	safe_strncpy(DBP_Neo98.windows_directory, dir, sizeof(DBP_Neo98.windows_directory));
	DBP_Neo98.windows_wait = wait;
	DBP_Neo98.windows_done = false;
	DBP_Neo98.windows_exit_code = 0;
	unsigned shown = DBP_Neo98.console_serial;
	if (wait)
	{
		// The console of the program is this screen, as it is now.
		DBP_Neo98StandardHandles();
		if (!DBP_Neo98TextScreen(&DBP_Neo98.text_columns, &DBP_Neo98.text_rows, DBP_Neo98.text_cells, sizeof(DBP_Neo98.text_cells) / 2)) INT10_SetVideoMode(3);
		DBP_Neo98ScreenHook();
	}
	DBP_Neo98.windows_request++;
	// A console program: the DOS side waits, the frames go on meanwhile.
	while (wait && !first_shell->exit)
	{
		const bool done = DBP_Neo98.windows_done;
		if (shown != DBP_Neo98.console_serial)
		{
			shown = DBP_Neo98.console_serial;
			DBP_Neo98PutScreen(DBP_Neo98.console_columns, DBP_Neo98.console_rows, DBP_Neo98.console_cells, DBP_Neo98.console_column, DBP_Neo98.console_row, DBP_Neo98.console_start, DBP_Neo98.console_end);
		}
		if (done)
		{
			DBP_Neo98StandardHandlesBack();
			if (DBP_Neo98.windows_interrupted) DBP_Neo98CtrlCOnce();
			break;
		}
		CALLBACK_Idle();
	}
}
unsigned DBP_Neo98WindowsExitCode() { return DBP_Neo98.windows_exit_code; }
bool DBP_Neo98WindowsInterrupted() { return DBP_Neo98.windows_interrupted; }

// NEO98: MS-DOS mode ends when DOS is asked to run Windows' WIN.COM (`win`
// at the prompt): Windows 98 starts again. The host ends the machine; the
// DOS side meanwhile goes on as if WIN.COM had returned.
bool DBP_Neo98WindowsAgain(const char* name)
{
	if (!DBP_Neo98.dos_mode) return false;
	char full[DOS_PATHLENGTH + 4];
	if (!DOS_Canonicalize(name, full)) return false;
	const char* leaf = strrchr(full, '\\\\');
	if (strcasecmp(leaf ? leaf + 1 : full, "WIN.COM")) return false;
	DBP_Neo98.windows_again = true;
	return true;
}

// NEO98: between two frames, while the machine's thread stands. Paste types
// the queued text (neo98_paste.inc). The screen feeds Mark/Copy.
#include "neo98_paste.inc"
static void DBP_Neo98MountDrives();
static void DBP_Neo98ScreenHook()
{
	// While a 3dfx Voodoo has the monitor, the text mode of the VGA behind
	// it is not what the screen shows.
	extern bool voodoo_is_active();
	if (voodoo_is_active() || !DBP_Neo98TextScreen(&DBP_Neo98.text_columns, &DBP_Neo98.text_rows, DBP_Neo98.text_cells, sizeof(DBP_Neo98.text_cells) / 2))
		DBP_Neo98.text_columns = DBP_Neo98.text_rows = 0;
	if (!DBP_Neo98TextCursor(&DBP_Neo98.cursor_column, &DBP_Neo98.cursor_row, &DBP_Neo98.cursor_start, &DBP_Neo98.cursor_end, &DBP_Neo98.cursor_height))
		DBP_Neo98.cursor_height = 0;
}
void DBP_Neo98FrameHook()
{
	if (!DBP_Neo98.active) return;
	// Drives that came while the machine ran (the host writes the list
	// between two calls of retro_run).
	if (DBP_Neo98.drives_changed) { DBP_Neo98.drives_changed = false; DBP_Neo98MountDrives(); }
	DBP_Neo98PasteFrame();
	DBP_Neo98ScreenHook();
}

// NEO98: the drives of the session. Each entry is a host directory behind a
// letter; the Win98 tree is mounted with a memory overlay, so a DOS program
// that writes to C: never changes the tree. A drive whose files the host
// keeps itself (the write layer of a game machine) asks the host for
// everything (neo98_files.inc). C: always exists, because the autoexec of
// DOSBox Pure starts there.
#include "neo98_files.inc"
// NEO98: the Close of the window, as Windows 95 and 98 offer it to a DOS
// program through INT 2Fh AX=168Fh (EDIT asks for it): DH=0 enables (DL=1)
// or disables it, DH=1 asks whether Close was chosen (AX=0 when it was),
// DH=2 acknowledges it, DH=3 cancels it; each answers AX=0. The window asks
// such a program instead of showing its question (src/x86_dos_vm.cpp).
static bool DBP_Neo98CloseAware()
{
	if (reg_ax != 0x168f) return false;
	switch (reg_dh)
	{
	case 0: DBP_Neo98.close_aware = reg_dl != 0; reg_ax = 0; return true;
	case 1: reg_ax = DBP_Neo98.close_requested ? 0 : 1; return true;
	case 2: DBP_Neo98.close_acknowledged++; reg_ax = 0; return true;
	case 3: DBP_Neo98.close_requested = false; DBP_Neo98.close_cancelled++; reg_ax = 0; return true;
	}
	return false;
}
// NEO98: INT 2Fh AX=1213h, the character on the stack in capitals, in AL.
// COMMAND.COM has its answer to "Terminate batch job (Y/N)?" from it and asked
// again for ever.
static bool DBP_Neo98Capital()
{
	if (reg_ax != 0x1213) return false;
	const Bit8u c = real_readb(SegValue(ss), reg_sp + 6);
	reg_al = c < 0x80 ? (Bit8u)toupper(c) : mem_readb(Real2Phys(dos.tables.upcase) + 2 + (c - 0x80));
	return true;
}
// NEO98: Windows itself, for a program that asks whether it runs under it
// (WIN.COM: "You are already running Windows."). A DOS box of Windows 98 SE
// answered INT 2Fh AX=1600h with AX=0A04h (enhanced mode, 4.10) and AX=160Ah
// with AX=0, BX=040Ah and CX=3 (tools/dos_probe_fixture.asm, R).
// AX=1684h asks for the entry of a virtual device: none has one, ES:DI is 0
// (NBTSTAT called what it had there before and hung). In MS-DOS
// mode, and with the PIF's "Prevent MS-DOS-based programs from detecting
// Windows", there is no answer.
static bool DBP_Neo98WindowsThere()
{
	if (reg_ax != 0x1600 && reg_ax != 0x160a && reg_ax != 0x1684) return false;
	if (DBP_Neo98.dos_mode || DBP_Neo98.hide_windows) return false;
	if (reg_ax == 0x1684) { SegSet16(es, 0); reg_di = 0; return true; }
	if (reg_ax == 0x1600) { reg_ax = 0x0a04; return true; }
	reg_ax = 0; reg_bx = 0x040a; reg_cx = 3;
	return true;
}
// NEO98: WINOLDAP's clipboard (INT 2Fh AX=17xxh, neo98_clipboard.inc).
#include "neo98_clipboard.inc"
// NEO98: the packet driver of a network card (INT 60h, neo98_packet.inc).
#include "neo98_packet.inc"
// NEO98: the DPMI host of a DOS box of Windows (INT 2Fh AX=1687h, neo98_dpmi.inc).
#include "neo98_dpmi.inc"
// The host already knows the medium. Only during these constructors,
// bypass DOSBox Pure's search for images on guest drives.
int DBP_Neo98CdromType = 0;
// The CD the host reads itself, during the constructor of its drive.
const Neo98DbpDisc *DBP_Neo98CdromDisc = NULL;
// The drives of DBP_Neo98.drives, each letter DOS does not have yet: at the
// start, and again for drives that came while the machine ran. A letter it
// has stays as it is, also when the host has another folder behind it now:
// a program may run from the drive.
static void DBP_Neo98MountDrives()
{
	for (unsigned i = 0; i != DBP_Neo98.drive_count && i != Neo98DbpState::DriveCapacity; i++)
	{
		const Neo98DbpDrive& d = DBP_Neo98.drives[i];
		const char letter = (char)(d.letter & 0x5F);
		if (letter < 'A' || letter > 'Z' || Drives[letter-'A']) continue;
		if (d.files)
		{
			DOS_Drive* kept = new neo98Drive(*d.files, letter);
			Drives[letter-'A'] = kept;
			mem_writeb(Real2Phys(dos.tables.mediaid) + (letter-'A') * 9, kept->GetMediaByte());
			continue;
		}
		if (!d.directory[0]) continue;
		if (d.cdrom)
		{
			// Both drives register with MSCDEX. Never fall back to a writable
			// local drive if the disc has gone away or cannot be opened.
			struct stat info;
			if (!d.disc && stat(d.directory, &info)) continue;
			int error = -1;
			DOS_Drive* disc;
			if (d.disc)
			{
				DBP_Neo98CdromType = 1;
				DBP_Neo98CdromDisc = d.disc;
				disc = new isoDrive(letter, d.directory, 0xF8, error);
				DBP_Neo98CdromDisc = NULL;
			}
			else if (S_ISDIR(info.st_mode))
			{
				std::string dir = d.directory;
				if (dir.back() != '/') dir += '/';
				if (dir.size() + DOS_PATHLENGTH >= CROSS_LEN) continue;
				DBP_Neo98CdromType = 2;
				disc = new cdromDrive(letter, dir.c_str(), 2048, 1, 65535, 0, 0xF8, error);
				if (error == 5) error = 0; // MSCDEX's limited directory emulation
			}
			else if (S_ISREG(info.st_mode) && strlen(d.directory) < CROSS_LEN)
			{
				DBP_Neo98CdromType = 1;
				disc = new isoDrive(letter, d.directory, 0xF8, error);
			}
			else continue;
			DBP_Neo98CdromType = 0;
			if (error)
			{
				delete disc;
				if (MSCDEX_HasDrive(letter)) MSCDEX_RemoveDrive(letter);
				log_cb(RETRO_LOG_ERROR, "[NEO98] cannot mount CD-ROM %c: (%d)\\n", letter, error);
				continue;
			}
			Drives[letter-'A'] = disc;
			mem_writeb(Real2Phys(dos.tables.mediaid) + (letter-'A') * 9, disc->GetMediaByte());
			continue;
		}
		std::string dir = d.directory;
		if (dir[dir.size() - 1] != '/') dir += '/';
		dir_information* dirp = open_directory(dir.c_str());
		if (!dirp) { log_cb(RETRO_LOG_ERROR, "[NEO98] cannot open directory %s for drive %c:\\n", dir.c_str(), letter); continue; }
		close_directory(dirp);
		localDrive* local = new localDrive(dir.c_str(), 512, 32, 32765, 16000, 0xF8);
		DOS_Drive* drive = local;
		if (d.overlay_directory[0])
		{
			// The writes go to the overlay directory of the Windows side; the
			// union drive of DOSBox Pure keeps deletions and renames of the
			// tree below in its modification records.
			std::string over = d.overlay_directory;
			if (over[over.size() - 1] != '/') over += '/';
			if (dir_information* overp = open_directory(over.c_str()))
			{
				close_directory(overp);
				drive = new unionDrive(*local, *new localDrive(over.c_str(), 512, 32, 32765, 16000, 0xF8), true, true);
			}
			else drive = new unionDrive(*local, (const char*)NULL, true, false);
		}
		else if (d.memory_overlay) drive = new unionDrive(*local, (const char*)NULL, true, false);
		Drives[letter-'A'] = drive;
		mem_writeb(Real2Phys(dos.tables.mediaid) + (letter-'A') * 9, drive->GetMediaByte());
	}
}
static void DBP_Neo98Mount()
{
	// The DOS of a DOS box of Windows 98 SE: MS-DOS 7.10 (INT 21h AX=3000h
	// answered 0A07h, 3306h BX 0A07h; tools/dos_dpmi_api_fixture.asm, R).
	dos.version.major = 7;
	dos.version.minor = 10;
	DBP_Neo98DpmiInstall();
	DBP_Neo98PacketInstall();
	DOS_DelMultiplexHandler(DBP_Neo98CloseAware);
	DOS_AddMultiplexHandler(DBP_Neo98CloseAware);
	DOS_DelMultiplexHandler(DBP_Neo98Clipboard);
	DOS_AddMultiplexHandler(DBP_Neo98Clipboard);
	DOS_DelMultiplexHandler(DBP_Neo98Capital);
	DOS_AddMultiplexHandler(DBP_Neo98Capital);
	DOS_DelMultiplexHandler(DBP_Neo98WindowsThere);
	DOS_AddMultiplexHandler(DBP_Neo98WindowsThere);
	DBP_Neo98MountDrives();
	if (!Drives['C'-'A'])
	{
		DOS_Drive* drive = new unionDrive(*new memoryDrive(), (const char*)NULL, true, false);
		Drives['C'-'A'] = drive;
		mem_writeb(Real2Phys(dos.tables.mediaid) + ('C'-'A') * 9, drive->GetMediaByte());
	}
}

// NEO98: the autoexec of the session. The working directory of the PIF, the
// program with its parameters, then NEO98END. Without a program the shell
// stays at the prompt; `exit` ends it because the menu time option is zero.
static void DBP_Neo98Autoexec(std::string& data)
{
	// The search path of a DOS box under Win98, from its AUTOEXEC.BAT: the
	// external commands of the tree (CHOICE, MORE, EDIT, XCOPY ...) run in
	// the machine, only the internal ones come from this shell.
	const char* dir = DBP_Neo98.working_directory;
	if (dir[0] && dir[1] == ':')
	{
		data += (char)(dir[0] & 0x5F); data += ":\\n";
		if (dir[2]) { data += "cd "; data += dir + 2; data += '\\n'; }
	}
	if (DBP_Neo98.lines == 43 || DBP_Neo98.lines == 50) data += "Z:NEO98LIN\\n";
	// The batch file of the PIF, the AUTOEXEC.BAT of MS-DOS mode.
	data += DBP_Neo98.prelude;
	const char* command = DBP_Neo98.command;
	if (!command[0]) return;
	// A batch file needs `call`, otherwise the autoexec never comes back.
	size_t len = strlen(command), name_end = 0;
	while (name_end < len && command[name_end] != ' ') name_end++;
	if (name_end >= 4 && !strncasecmp(command + name_end - 4, ".BAT", 4)) data += "call ";
	data += command;
	data += "\\nZ:NEO98END\\n";
}

static void init_dosbox_load_dosboxconf(''')
    # A drive the host keeps is not walked when the machine starts: upstream
    # looks through every drive for disc images and for the game's name, a
    # local drive for at most 500 directories, any other kind without a
    # limit, which here was the whole of drive C: at every start.
    text = replace_once(text, '''	for (int i = 0; i != ('Z'-'A'); i++)
		if (Drives[i])
			DriveFileIterator(Drives[i], Local::FileIter, i,''', '''	for (int i = 0; i != ('Z'-'A'); i++)
		if (Drives[i] && !dynamic_cast<neo98Drive*>(Drives[i]) && // NEO98: do not scan inserted discs either
			!(DBP_Neo98.active && MSCDEX_HasDrive(char('A' + i))))
			DriveFileIterator(Drives[i], Local::FileIter, i,''')
    text = replace_once(text, '''	check_variables();
	dbp_boot_time = time_cb();
	control->Init();''', '''	check_variables();
	if (DBP_Neo98.active)
	{
		// NEO98: the memory the PIF grants. The machine is built from the
		// section right after this.
		if (Section* dos = control->GetSection("dos"))
		{
			dos->HandleInputline(DBP_Neo98.xms ? "xms=true" : "xms=false");
			dos->HandleInputline(DBP_Neo98.ems ? "ems=true" : "ems=false");
			// No upper memory, as in a DOS box of Windows without EMM386:
			// the last block of conventional memory ends at A000h then
			// (patch_conventional), not at the paragraph that links the
			// upper memory.
			dos->HandleInputline("umb=false");
		}
	}
	dbp_boot_time = time_cb();
	control->Init();''')
    text = replace_once(text, '''	extern const char* RunningProgram;
	bool was_game_running = dbp_game_running;''', '''	extern const char* RunningProgram;
	// NEO98: a program that starts or ends has not counted the mouse's steps.
	if (strncmp(DBP_Neo98.running_program, RunningProgram, sizeof(DBP_Neo98.running_program) - 1)) DBP_Neo98.mouse_steps = false;
	safe_strncpy(DBP_Neo98.running_program, RunningProgram, sizeof(DBP_Neo98.running_program)); // NEO98: for the window title
	DBP_Neo98.close_aware = false; // NEO98: a program that starts or ends has not asked for Close
	bool was_game_running = dbp_game_running;''')
    text = replace_once(text, '''	PROGRAMS_MakeFile("XCOPY.COM", DBP_PureXCopyProgram);
''', '''	PROGRAMS_MakeFile("XCOPY.COM", DBP_PureXCopyProgram);
	PROGRAMS_MakeFile("NEO98END.COM", DBP_Neo98EndProgram);
	PROGRAMS_MakeFile("NEO98LIN.COM", DBP_Neo98Lines);
''')
    text = replace_once(text, '''	if (!dbp_skip_c_mount)
	{
		dbp_legacy_save = false;
		std::string save_file = DBP_GetSaveFile(SFT_GAMESAVE); // this can set dbp_legacy_save to true, needed by DBP_Mount
''', '''	if (!dbp_skip_c_mount && DBP_Neo98.active)
	{
		DBP_Neo98Mount();
	}
	else if (!dbp_skip_c_mount)
	{
		dbp_legacy_save = false;
		std::string save_file = DBP_GetSaveFile(SFT_GAMESAVE); // this can set dbp_legacy_save to true, needed by DBP_Mount
''')
    text = replace_once(text, '''		bool auto_mount = true;
		autoexec->ExecuteDestroy();
		if (!force_puremenu && dbp_menu_time != (signed char)-1 && path_extlen == 3 &&''', '''		bool auto_mount = true;
		autoexec->ExecuteDestroy();
		if (DBP_Neo98.active)
		{
			std::string& data = static_cast<Section_line*>(autoexec)->data;
			data += "@echo off\\n";
			DBP_Neo98Autoexec(data);
		}
		else if (!force_puremenu && dbp_menu_time != (signed char)-1 && path_extlen == 3 &&''')
    # The machine runs on in its own thread from one TCM_NEXT_FRAME to the next
    # TCM_FINISH_FRAME, so the hook belongs between them. At the top of
    # retro_run it looked at the BIOS keyboard buffer through the TLB while the
    # machine rebuilt it: "No byte handler for read from 1048", a machine that
    # crashed after some minutes (Arachne, which maps its EMS pages all the time).
    # NEO98_DOS_FRAME_HOOKS repeats it for tools/test_dos_frame_hook.py.
    text = replace_once(text, '''	DBP_ThreadControl(skip_emulate ? TCM_RESUME_FRAME : TCM_NEXT_FRAME);
''', '''	static const int neo98_hooks = getenv("NEO98_DOS_FRAME_HOOKS") ? atoi(getenv("NEO98_DOS_FRAME_HOOKS")) : 1;
	for (int i = 0; i < neo98_hooks; i++) DBP_Neo98FrameHook(); // NEO98: paste keys, the text screen

	DBP_ThreadControl(skip_emulate ? TCM_RESUME_FRAME : TCM_NEXT_FRAME);
''')
    text = replace_once(text, '''			handle_state_exited:
			DBP_Buffer& buf = dbp_buffers[buffer_active];
			if (!dbp_crash_message.empty()) // unexpected shutdown
				DBP_Shutdown();
''', '''			handle_state_exited:
			DBP_Buffer& buf = dbp_buffers[buffer_active];
			if (DBP_Neo98.active)
			{
				// NEO98: the machine has stopped. Report it and keep showing
				// the last picture; the host decides what happens to the window.
				if (dbp_state == DBPSTATE_EXITED) DBP_Neo98ScreenHook(); // what the last frame left on the screen
				if (!dbp_crash_message.empty())
				{
					DBP_Neo98.crashed = true;
					safe_strncpy(DBP_Neo98.crash_message, dbp_crash_message.c_str(), sizeof(DBP_Neo98.crash_message));
					DBP_Shutdown();
				}
				DBP_Neo98.finished = true;
				if (buf.video) video_cb(buf.video, buf.width, buf.height, buf.width * 4);
				return;
			}
			if (!dbp_crash_message.empty()) // unexpected shutdown
				DBP_Shutdown();
''')
    # 4b. A program that ends inside the first frame. Upstream takes a machine
    # that has exited when the frontend first asks for the av info as a
    # reboot wish of PUREMENU and resets it, which runs the autoexec a
    # second time: a batch file that only starts Windows programs ends in
    # the first frame and started each of them twice. Z:NEO98END
    # ended it on purpose; the host reads the end instead.
    text = replace_once(text, '''	DBP_ThreadControl(TCM_FINISH_FRAME);
	if (dbp_biosreboot || dbp_state == DBPSTATE_EXITED)
	{''', '''	DBP_ThreadControl(TCM_FINISH_FRAME);
	if (dbp_biosreboot || (dbp_state == DBPSTATE_EXITED && !(DBP_Neo98.active && DBP_Neo98.program_finished))) // NEO98
	{''')
    # 5. A second machine in the same process. RetroArch unloads the core's
    # library between two games, so upstream frees the picture buffers in
    # retro_deinit and never looks at their capacity again. Here the core
    # stays linked in: the next retro_init must see an empty buffer, or the
    # scaler writes its first frame through the null pointer.
    text = replace_once(text, '''	for (DBP_Buffer& buf : dbp_buffers) { if (buf.video) { free(buf.video); buf.video = NULL; } }
}''', '''	for (DBP_Buffer& buf : dbp_buffers) { if (buf.video) { free(buf.video); buf.video = NULL; } buf.cap = buf.width = buf.height = 0; } // NEO98: the capacity too
}''')
    # 6. The 3dfx Voodoo drawn by the host (patch_voodoo). With a sink in the
    # shared state the card records what it draws, as it does for
    # upstream's OpenGL renderer, but no OpenGL context is asked for and
    # the record goes to the sink once a frame.
    text = replace_once(text, '''(dbp_hw_render.context_type == RETRO_HW_CONTEXT_NONE ? "1" : "4")''',
                        '''(dbp_hw_render.context_type == RETRO_HW_CONTEXT_NONE && !(DBP_Neo98.active && DBP_Neo98.voodoo_frame) ? "1" : "4")''')
    text = replace_once(text, '''		if (dbp_hw_render.context_type == RETRO_HW_CONTEXT_NONE && (atoi(voodoo_perf) & 0x4))''',
                        '''		if (dbp_hw_render.context_type == RETRO_HW_CONTEXT_NONE && (atoi(voodoo_perf) & 0x4) && !(DBP_Neo98.active && DBP_Neo98.voodoo_frame))''')
    text = replace_once(text, '''	if (voodoo_perf[0] == 'a' || voodoo_perf[0] == '4') // 3dfx wants to use OpenGL, request hardware render context''',
                        '''	if (!(DBP_Neo98.active && DBP_Neo98.voodoo_frame) && (voodoo_perf[0] == 'a' || voodoo_perf[0] == '4')) // NEO98: the host draws the card''')
    text = replace_once(text, '''	if (dbp_opengl_draw && voodoo_ogl_mainthread()) { view_width *= voodoo_ogl_scale; view_height *= voodoo_ogl_scale; }''',
                        '''	extern void voodoo_neo98_frame();
	if (DBP_Neo98.active && DBP_Neo98.voodoo_frame) voodoo_neo98_frame(); // NEO98
	else if (dbp_opengl_draw && voodoo_ogl_mainthread()) { view_width *= voodoo_ogl_scale; view_height *= voodoo_ogl_scale; }''')
    # 7. Saved states. The host calls retro_serialize and
    # retro_unserialize itself, between two frames; what the archive said
    # goes to the shared state, so the host can tell the person why a
    # state was refused instead of pointing at a log line.
    text = replace_once(text, '''	if (dbp_game_running && ar.mode == DBPArchive::MODE_LOAD) dbp_lastmenuticks = DBP_GetTicks(); // force show menu on immediate emulation crash
''', '''	if (dbp_game_running && ar.mode == DBPArchive::MODE_LOAD) dbp_lastmenuticks = DBP_GetTicks(); // force show menu on immediate emulation crash
	if (ar.mode == DBPArchive::MODE_LOAD || ar.mode == DBPArchive::MODE_SAVE) { DBP_Neo98.state_error = ar.had_error; DBP_Neo98.state_error_info = ar.error_info; DBP_Neo98.state_warnings = ar.warnings; } // NEO98
''')
    return text


def patch_paging_busy(text):
    """Whether the machine is inside a page fault that a call of DOS or of
    the BIOS ran into (PageFaultCore runs the program's handler on the host
    stack of that call). """
    return text + """
// NEO98: a state is not taken while a host call waits for the program's page fault handler.
bool PAGING_NEO98_InFault(void) { return pf_queue.used != 0; }
"""


def patch_callback_busy(text):
    """The same for a real-mode interrupt or routine the host called and
    waits for (CALLBACK_RunRealInt, CALLBACK_RunRealFar)."""
    text = replace_once(text, """void CALLBACK_RunRealFar(Bit16u seg,Bit16u off) {""", """int neo98_nested_runs = 0; // NEO98: calls of the host into the program that have not returned
void CALLBACK_RunRealFar(Bit16u seg,Bit16u off) {""")
    text = replace_once(text, """	reg_eip=off;
	SegSet16(cs,seg);
	DOSBOX_RunMachine();
""", """	reg_eip=off;
	SegSet16(cs,seg);
	neo98_nested_runs++;
	DOSBOX_RunMachine();
	neo98_nested_runs--;
""")
    return replace_once(text, """	SegSet16(cs,CB_SEG);
	DOSBOX_RunMachine();
""", """	SegSet16(cs,CB_SEG);
	neo98_nested_runs++;
	DOSBOX_RunMachine();
	neo98_nested_runs--;
""")


def patch_exception_trace(text):
    """NEO98_DOS_STATE_TRACE=1: the exceptions of the processor after a state
    was put in go to the log (the first 400), to see what a program that
    fails after a load ran into. """
    return replace_once(text, """void CPU_Exception(Bitu which,Bitu error ) {
//	LOG_MSG("Exception %d error %x",which,error);
""", """int neo98_exception_log = 0; // NEO98: set by DBPSerialize_All after a load
void CPU_Exception(Bitu which,Bitu error ) {
//	LOG_MSG("Exception %d error %x",which,error);
	if (neo98_exception_log > 0) { neo98_exception_log--; fprintf(stderr, "DOSVM exception %u error %x at %04x:%08x cr2 %08x esp %08x\\n", (unsigned)which, (unsigned)error, (unsigned)SegValue(cs), (unsigned)reg_eip, (unsigned)paging.cr2, (unsigned)reg_esp); }
""")


def patch_serialize(text):
    """The searches of the drives the host keeps are part of a state
    (DBPSerialize_Neo98 in tools/dosbox_pure_files.inc). """
    text = replace_once(text, '''			case __LINE__: DBPSERIALIZE_GET_FVER(DBPSerialize_IDE,     >=8); break;
''', '''			case __LINE__: DBPSERIALIZE_GET_FVER(DBPSerialize_IDE,     >=8); break;
			case __LINE__: DBPSERIALIZE_GET_FUNC(DBPSerialize_Neo98       ); break; // NEO98
''')
    # NEO98_STATE_SECTIONS=1 prints where each part of a state begins, to find
    # what differs between two states.
    text = replace_once(text, '''	void (*func)(DBPArchive& ar); //const char* func_name;
	#define DBPSERIALIZE_GET_FUNC(FUNC) void FUNC(DBPArchive& ar); func = FUNC; //func_name = #FUNC
''', '''	void (*func)(DBPArchive& ar); const char* func_name = ""; // NEO98
	static const bool neo98_sections = (getenv("NEO98_STATE_SECTIONS") != NULL);
	#define DBPSERIALIZE_GET_FUNC(FUNC) void FUNC(DBPArchive& ar); func = FUNC; func_name = #FUNC
''')
    text = replace_once(text, '''		//size_t old_off = ar.GetOffset();
		func(ar);
''', '''		if (neo98_sections && ar.mode == DBPArchive::MODE_SAVE) fprintf(stderr, "DOSVM state section %s at %u\\n", func_name, (unsigned)ar.GetOffset()); // NEO98
		func(ar);
''')
    text = replace_once(text, """void DBPSerialize_All(DBPArchive& ar, bool dos_running, bool game_running)
{
""", """extern int neo98_exception_log; // NEO98: src/cpu/cpu.cpp
extern int neo98_nested_runs;   // NEO98: src/cpu/callback.cpp
bool PAGING_NEO98_InFault(void); // NEO98: src/cpu/paging.cpp
#include "neo98_dbp.h" // NEO98
void DBPSerialize_All(DBPArchive& ar, bool dos_running, bool game_running)
{
	if (ar.mode == DBPArchive::MODE_LOAD && getenv("NEO98_DOS_STATE_TRACE")) neo98_exception_log = 400;
	// NEO98: no state while a call of the host waits for the program on its own stack.
	if (ar.mode == DBPArchive::MODE_SAVE || ar.mode == DBPArchive::MODE_SIZE)
	{
		// (The shell runs a program through CALLBACK_RunRealInt, so one such
		// call is open as long as any program runs; neo98_nested_runs is
		// counted for the one who looks, and is no reason by itself.)
		(void)neo98_nested_runs;
		DBP_Neo98State()->state_busy = PAGING_NEO98_InFault() ? 1 : 0;
		if (DBP_Neo98State()->state_busy) { ar.had_error = DBPArchive::ERR_GAMENOTRUNNING; return; }
	}
""")
    return replace_once(text, '#include <stdio.h>\n', '#include <stdio.h>\n#include <stdlib.h> /* getenv, NEO98 */\n')


def patch_shell(text):
    """No DOSBox banner at the prompt. Win98 prints none for a PIF-started
    prompt either; the MS-DOS window starts with the prompt itself."""
    text = replace_once(text, '''	if (cmd->FindString("/INIT",line,true)) {
		WriteOut(MSG_Get("SHELL_STARTUP_BEGIN"),VERSION);
''', '''	if (cmd->FindString("/INIT",line,true)) {
		extern bool DBP_Neo98Active();
		if (!DBP_Neo98Active()) { // NEO98: no banner
		WriteOut(MSG_Get("SHELL_STARTUP_BEGIN"),VERSION);
''')
    text = replace_once(text, '''		WriteOut(MSG_Get("SHELL_STARTUP_END"));

		strcpy(input_line,line.c_str());''', '''		WriteOut(MSG_Get("SHELL_STARTUP_END"));
		}

		strcpy(input_line,line.c_str());''')
    return text


def patch_shell_cmds(text):
    """A program name in double quotes. COMMAND.COM of MS-DOS 7 takes
    a leading quoted name as the command, spaces included, and drops the
    quotes: `"sb2.exe" -sw` runs SB2.EXE with ` -sw`. The DOSBox shell copied
    the quotes into the name and answered "Illegal command"."""
    text = replace_once(text, '''	char * cmd_write=cmd_buffer;
	while (*line) {
		if (*line == 32) break;''', '''	char * cmd_write=cmd_buffer;
	if (*line == '"') { // NEO98: quoted program name
		const char * close = strchr(line + 1, '"');
		if (close && (size_t)(close - line - 1) < CMD_MAXLINE - 1) {
			memcpy(cmd_write, line + 1, close - line - 1);
			cmd_write += close - line - 1;
			line = (char *)close + 1;
		}
	}
	while (*line) {
		if (*line == 32) break;''')
    return text


def patch_execute(text):
    """A Windows program behind the DOS stub goes to Windows. MS-DOS 7 inside a
    Win98 DOS box hands a PE or NE image to WINOLDAP, which runs it as a
    Windows process; the prompt or the batch file continues at once. The
    core records the request for the host and answers the EXEC call as if the
    program had returned with code 0. """
    text = replace_once(text, '#include "dosbox.h"\n', '''#include "dosbox.h"
// NEO98: see neo98_dbp.h and the patch in tools/build_dosbox_pure.py.
bool DBP_Neo98Active();
void DBP_Neo98LaunchWindows(const char* program, const char* arguments, bool wait);
unsigned DBP_Neo98WindowsExitCode();
bool DBP_Neo98WindowsInterrupted();
void DBP_Neo98ProgramCode(Bit16u psp, Bit8u code);
bool DBP_Neo98WindowsAgain(const char* name);
''')
    text = replace_once(text, 'bool DOS_Execute(char * name,PhysPt block_pt,Bit8u flags) {\n', '''// Whether the NE image at `ne` is one of Borland's 16-bit DOS extender: it
// imports the module RTM, which its DOS stub brings (Win98Ne::IsDosExtended).
static bool DBP_Neo98DosExtended(Bit16u fhandle, Bit32u ne)
{
	Bit8u head[0x40], word[2], name[4]; Bit16u n = sizeof(head); Bit32u at = ne;
	if (!DOS_SeekFile(fhandle,&at,DOS_SEEK_SET) || !DOS_ReadFile(fhandle,head,&n) || n != sizeof(head)) return false;
	const Bit32u count = head[0x1e] | head[0x1f] << 8, references = ne + (head[0x28] | head[0x29] << 8), names = ne + (head[0x2a] | head[0x2b] << 8);
	for (Bit32u i = 0; i < count; i++)
	{
		at = references + i * 2; n = 2;
		if (!DOS_SeekFile(fhandle,&at,DOS_SEEK_SET) || !DOS_ReadFile(fhandle,word,&n) || n != 2) return false;
		at = names + (word[0] | word[1] << 8); n = 4;
		if (!DOS_SeekFile(fhandle,&at,DOS_SEEK_SET) || !DOS_ReadFile(fhandle,name,&n)) return false;
		if (n == 4 && name[0] == 3 && name[1] == 'R' && name[2] == 'T' && name[3] == 'M') return true;
	}
	return false;
}
bool DOS_Execute(char * name,PhysPt block_pt,Bit8u flags) {
''')
    # MS-DOS mode: `win` brings Windows back (DBP_Neo98WindowsAgain).
    text = replace_once(text, '''	/* Check for EXE or COM File */
	bool iscom=false;
''', '''	// NEO98: WIN.COM in MS-DOS mode ends the machine; DOS goes on as if it
	// had returned until the host has ended it.
	if (flags==LOADNGO && DBP_Neo98Active() && DBP_Neo98WindowsAgain(name)) {
		dos.return_code = 0; dos.return_mode = RETURN_EXIT;
		return true;
	}
	/* Check for EXE or COM File */
	bool iscom=false;
''')
    text = replace_once(text, '''			if (imagesize+headersize<512) imagesize = 512-headersize;
		}
	}
''', '''			if (imagesize+headersize<512) imagesize = 512-headersize;
			// NEO98: a PE or NE image behind the stub is a Windows program,
			// but not the NE one of Borland's DOS extender.
			if (head.reloctable >= 0x40 && DBP_Neo98Active())
			{
				Bit8u newheader[4]; Bit16u n = 4; Bit32u at = 0x3c;
				if (DOS_SeekFile(fhandle,&at,DOS_SEEK_SET) && DOS_ReadFile(fhandle,newheader,&n) && n == 4)
				{
					Bit32u offset = newheader[0] | ((Bit32u)newheader[1] << 8) | ((Bit32u)newheader[2] << 16) | ((Bit32u)newheader[3] << 24);
					Bit8u sig[2]; n = 2;
					if (offset >= 0x40 && offset < 0x10000000 && DOS_SeekFile(fhandle,&offset,DOS_SEEK_SET) && DOS_ReadFile(fhandle,sig,&n) && n == 2 &&
					    ((sig[0] == 'P' && sig[1] == 'E') || (sig[0] == 'N' && sig[1] == 'E' && !DBP_Neo98DosExtended(fhandle, offset))))
					{
						char full[DOS_PATHLENGTH + 4]; if (!DOS_Canonicalize(name, full)) strcpy(full, name);
						char tail[128] = {0};
						PhysPt tailpt = Real2Phys(block.exec.cmdtail);
						Bit8u taillen = mem_readb(tailpt);
						if (taillen > 126) taillen = 126;
						MEM_BlockRead(tailpt + 1, tail, taillen);
						tail[taillen] = 0;
						for (char* t = tail; *t; t++) if (*t == '\\r' || *t == '\\n') *t = 0;
						// The subsystem word of the PE header: 3 is a console program,
						// which runs inside the DOS box under Win98 and is waited for.
						bool console = false;
						if (sig[0] == 'P')
						{
							Bit8u subsystem[2]; n = 2; Bit32u at2 = offset + 0x5c;
							if (DOS_SeekFile(fhandle,&at2,DOS_SEEK_SET) && DOS_ReadFile(fhandle,subsystem,&n) && n == 2) console = subsystem[0] == 3 && subsystem[1] == 0;
						}
						DOS_CloseFile(fhandle);
						DBP_Neo98LaunchWindows(full, tail[0] == ' ' ? tail + 1 : tail, console);
						dos.return_code = console ? (Bit8u)DBP_Neo98WindowsExitCode() : 0;
						dos.return_mode = console && DBP_Neo98WindowsInterrupted() ? RETURN_CTRLC : RETURN_EXIT;
						DBP_Neo98ProgramCode(0, dos.return_code);
						return true;
					}
				}
				at = 0; DOS_SeekFile(fhandle,&at,DOS_SEEK_SET);
			}
		}
	}
''')
    return text


def patch_int10(text):
    """The text screen of page 0 for the host: Mark and Copy of the toolbar
    read the characters, not the pixels, as WINOLDAP reads the VM's video
    memory."""
    return text + '''
#include "vga.h"

// NEO98: the text screen of page 0, or false in a graphics mode.
bool DBP_Neo98TextScreen(unsigned *columns, unsigned *rows, unsigned short *cells, unsigned capacity)
{
	if (!CurMode || CurMode->type != M_TEXT || !CurMode->twidth || !CurMode->theight) return false;
	unsigned w = (unsigned)CurMode->twidth, h = (unsigned)CurMode->theight;
	// The rows the BIOS counts: 43 or 50 after an 8x8 font was loaded.
	const unsigned bios_rows = (unsigned)phys_readb(PhysMake(BIOSMEM_SEG, BIOSMEM_NB_ROWS)) + 1;
	if (bios_rows > h && bios_rows <= 60) h = bios_rows;
	if (w * h > capacity) return false;
	// This is a host inspection, not a guest virtual-memory access. DPMI
	// may have paging enabled and a transient VGA mapping while Glide starts.
	// Read the VGA backing store directly; mem_readw(B8000h) instead follows
	// the guest page tables and could invoke a handler without byte reads.
	const Bitu base = vga.svga.bank_read_full;
	for (unsigned i = 0; i < w * h; i++) {
		const Bitu offset = (base + i * 2) & (vga.vmemwrap - 1);
		cells[i] = host_readw(vga.mem.linear + offset);
	}
	*columns = w; *rows = h;
	return true;
}
// NEO98: the other way, the console of a Windows program DOS waits for: its
// cells into page 0, and the cursor, whose lines count as in CGA (06h to 07h;
// ~0 leaves them as they are).
void DBP_Neo98PutScreen(unsigned columns, unsigned rows, const unsigned short *cells, unsigned column, unsigned row, unsigned start, unsigned end)
{
	if (!CurMode || CurMode->type != M_TEXT || !columns || !rows) return;
	const unsigned w = (unsigned)CurMode->twidth, h = (unsigned)phys_readb(PhysMake(BIOSMEM_SEG, BIOSMEM_NB_ROWS)) + 1;
	const Bitu base = vga.svga.bank_read_full;
	for (unsigned y = 0; y < rows && y < h; y++)
		for (unsigned x = 0; x < columns && x < w; x++)
			host_writew(vga.mem.linear + ((base + (y * w + x) * 2) & (vga.vmemwrap - 1)), cells[y * columns + x]);
	INT10_SetCursorPos((Bit8u)(row < h ? row : h - 1), (Bit8u)(column < w ? column : w - 1), 0);
	const Bit16u shape = (Bit16u)(start << 8 | end);
	if (start != ~0u && phys_readw(PhysMake(BIOSMEM_SEG, BIOSMEM_CURSOR_TYPE)) != shape) INT10_SetCursorShape((Bit8u)start, (Bit8u)end);
}
// NEO98: the cursor of page 0: its cell from the BIOS, its scan lines as the
// VGA draws them and the height of a character cell in scan lines. The BIOS
// word keeps what the program asked for (06h..07h in CGA terms); a VGA BIOS
// scales that to the 16-line cell when it programs CRTC 0Ah/0Bh (cursor
// emulation), so the registers are what the screen shows.
bool DBP_Neo98TextCursor(unsigned *column, unsigned *row, unsigned *start, unsigned *end, unsigned *height)
{
	if (!CurMode || CurMode->type != M_TEXT) return false;
	const Bit16u position = phys_readw(PhysMake(BIOSMEM_SEG, BIOSMEM_CURSOR_POS));
	const Bit16u shape = phys_readw(PhysMake(BIOSMEM_SEG, BIOSMEM_CURSOR_TYPE));
	*column = position & 0xff; *row = position >> 8;
	*start = shape >> 8; *end = shape & 0xff;
	if (IS_EGAVGA_ARCH) { *start = vga.crtc.cursor_start & 0x3f; *end = vga.crtc.cursor_end & 0x1f; }
	*height = phys_readb(PhysMake(BIOSMEM_SEG, BIOSMEM_CHAR_HEIGHT));
	return true;
}
'''


def patch_drives(text):
    # cdromDrive::UnMount needs MSCDEX too. After MSCDEX_ShutDown it
    # cannot unregister, leaving a stale drive in the DOS destructor.
    return replace_once(text, 'dynamic_cast<isoDrive*>(Drives[i])) && Drives[i]->UnMount()',
                        'dynamic_cast<isoDrive*>(Drives[i]) || dynamic_cast<cdromDrive*>(Drives[i])) && Drives[i]->UnMount()')


def patch_mscdex(text):
    # A host directory can open for reading like a file on Unix. Tell
    # MSCDEX which interface to use instead of probing it as an image.
    text = replace_once(text, 'switch (CDROM_GetMountType(physicalPath,forceCD)) {',
                        '''extern int DBP_Neo98CdromType;
	switch (DBP_Neo98CdromType ? DBP_Neo98CdromType : CDROM_GetMountType(physicalPath,forceCD)) {''')
    # A failed SetDevice is not counted in numDrives, so neither
    # RemoveDrive nor the MSCDEX destructor will release the interface.
    return replace_once(text, 'if (!cdrom[numDrives]->SetDevice(physicalPath,forceCD)) {',
                        '''if (!cdrom[numDrives]->SetDevice(physicalPath,forceCD)) {
		if (DBP_Neo98CdromType == 1) { // NEO98
			delete cdrom[numDrives];
			cdrom[numDrives] = NULL;
			CDROM_Interface_Image::images[numDrives] = NULL;
		}''')


def patch_cdrom_image(text):
    # Open exactly the host ISO, never a similarly named guest file or
    # a cue sheet referring to other files.
    text = replace_once(text, '\tdos_file = FindAndOpenDosFile(filename, NULL, NULL, relative_to);',
                        '''	extern int DBP_Neo98CdromType;
	if (DBP_Neo98CdromType == 1) { // NEO98
		dos_file = rawFile::TryOpen(filename);
		if (dos_file) dos_file->AddRef();
	} else dos_file = FindAndOpenDosFile(filename, NULL, NULL, relative_to);''')
    # The disc of a CUE sheet or an NRG image: the host reads it, with the
    # reader the Windows side has (tools/host_cd_image.h), so both sides
    # find the same tracks at the same places.
    text = replace_once(text, '#define MAX_LINE_LENGTH 512', '#include "neo98_dbp.h" // NEO98\n#define MAX_LINE_LENGTH 512')
    return replace_once(text, '\tif (LoadCueSheet(path)) return true;',
                        '''	extern int DBP_Neo98CdromType; // NEO98
	extern const Neo98DbpDisc *DBP_Neo98CdromDisc;
	if (const Neo98DbpDisc *disc = DBP_Neo98CdromDisc) {
		struct HostTrack : public BinaryFile {
			const Neo98DbpDisc &disc; unsigned index; int bytes;
			HostTrack(const Neo98DbpDisc &disc, unsigned index, int bytes, bool &error)
				: BinaryFile("", error), disc(disc), index(index), bytes(bytes) { }
			bool read(Bit8u *buffer, int seek, int count) {
				return seek >= 0 && count >= 0 && disc.read(disc.owner, index, (unsigned)seek, buffer, (unsigned)count);
			}
			int getLength() { return bytes; }
		};
		ClearTracks();
		for (unsigned i = 0; i <= disc->tracks; ++i) {
			Track track = {(int)i + 1, 0, (int)disc->lead_out, 0, 0, 0, false, NULL}; // the lead-out
			Neo98DbpTrack given;
			if (i != disc->tracks) {
				if (!disc->track(disc->owner, i, given)) { ClearTracks(); return false; }
				bool no_file;
				track.attr = given.audio ? 0 : 0x40;
				track.start = (int)given.start;
				track.length = (int)given.length;
				track.sectorSize = (int)given.sector_bytes;
				track.mode2 = given.mode2;
				track.file = new HostTrack(*disc, i, (int)(given.length * given.sector_bytes), no_file);
			}
			tracks.push_back(track);
		}
		return disc->tracks != 0;
	}
	if (DBP_Neo98CdromType == 1) return LoadIsoFile(path);
	if (LoadCueSheet(path)) return true;''')


def patch_cache(text):
    """What the Windows side does not show (tools/legacy_data.h) does not
    appear in a DOS directory either: the sidecar files of the host volume,
    .neo98-index and .neo98-volume and those of its earlier name, and what
    macOS leaves on a volume (.DS_Store, AppleDouble files). Windows' own
    DIR lists long names, so they would show as they are."""
    # Upstream erases the synthetic dot entries at the drive root without
    # deleting their records. Linux directory enumeration exposes both.
    text = replace_once(text, '{ if (isroot) filelist.erase(it); goto founddot; }',
                        '{ if (isroot) { delete *it; filelist.erase(it); } goto founddot; }')
    text = replace_once(text, '{ if (isroot) filelist.erase(it); goto founddotdot; }',
                        '{ if (isroot) { delete *it; filelist.erase(it); } goto founddotdot; }')
    return replace_once(text, '''void DOS_Drive_Cache::CreateEntry(CFileInfo* dir, const char* name, bool is_directory) {
	CFileInfo* info = new CFileInfo;''', '''bool DBP_Neo98Active();
// NEO98: names of the host that are no files of Windows (tools/legacy_data.h).
static bool DBP_Neo98HostOnly(const char* name)
{
	static const char earlier[] = { '.', 97, 114, 109, 57, 56, '-', 0 };
	if (!strncasecmp(name, ".neo98", 6) || !strncasecmp(name, earlier, 7) || !strncmp(name, "._", 2)) return true;
	static const char* const mac[] = { ".DS_Store", ".fseventsd", ".Spotlight-V100", ".Trashes", ".TemporaryItems", ".DocumentRevisions-V100" };
	for (const char* m : mac) if (!strcmp(name, m)) return true;
	return false;
}
void DOS_Drive_Cache::CreateEntry(CFileInfo* dir, const char* name, bool is_directory) {
	if (DBP_Neo98Active() && DBP_Neo98HostOnly(name)) return; // NEO98: what the Windows side does not show
	CFileInfo* info = new CFileInfo;''')


# The dynamic recompiler on Apple silicon. A page there is either writable or
# executable for a thread, never both: memory from mmap with MAP_JIT may hold
# code, and pthread_jit_write_protect_np switches the calling thread between
# writing and executing it. The switch is per thread. DOSBox Pure writes code
# on the thread that runs the machine (a block when it is translated) and on
# the thread that applies the core options (the default blocks of cache_init
# and of the cache reset); each of these places switches to writing before and
# back to executing after, so the resting state of every thread stays
# "execute". Linking and invalidating blocks write no code in the dynrec core:
# a block jumps to its successor through the pointer link[n].to of its
# CacheBlockDynRec, and invalidation only clears those records. After writing,
# sys_icache_invalidate makes the instruction cache see the new code. The
# approach follows dosbox-staging (src/cpu/dyn_cache.h: MAP_JIT in cache_init,
# dyn_mem_write, dyn_mem_execute and dyn_cache_invalidate;
# src/cpu/core_dynrec/decoder.h: the calls around CreateCacheBlock),
# GPL-2.0-or-later like DOSBox Pure.
JIT_HELPERS = '''
// NEO98: executable memory, on Apple silicon after dosbox-staging's
// dyn_mem_write, dyn_mem_execute and dyn_cache_invalidate
// (src/cpu/dyn_cache.h, GPL-2.0-or-later). tools/build_dosbox_pure.py.
#if defined(__APPLE__) && defined(__aarch64__)
#define DBP_NEO98_MAP_JIT 1
#include <sys/mman.h>
#include <pthread.h>
#include <libkern/OSCacheControl.h>
static inline void dyn_mem_write(void) { pthread_jit_write_protect_np(0); }
static inline void dyn_mem_execute(void) { pthread_jit_write_protect_np(1); }
static inline void dyn_cache_invalidate(const void *start, size_t size) { sys_icache_invalidate(const_cast<void *>(start), size); }
#else
#if defined(__linux__)
// Pages from mmap: 4 KiB inside a block of malloc cannot be made executable
// alone where a page has 16 KiB (Raspberry Pi 5).
#define DBP_NEO98_MAP_JIT 1
#include <sys/mman.h>
#ifndef MAP_JIT
#define MAP_JIT 0
#endif
#endif
static inline void dyn_mem_write(void) {}
static inline void dyn_mem_execute(void) {}
static inline void dyn_cache_invalidate(const void *start, size_t size) { __builtin___clear_cache((char *)start, (char *)start + size); }
#endif
'''
if sys.platform == 'win32':
    JIT_HELPERS = JIT_HELPERS.replace(
        'static inline void dyn_cache_invalidate(const void *start, size_t size) { sys_icache_invalidate(const_cast<void *>(start), size); }\n#else',
        'static inline void dyn_cache_invalidate(const void *start, size_t size) { sys_icache_invalidate(const_cast<void *>(start), size); }\n'
        '#elif defined(_WIN32)\n'
        '#include <windows.h>\n'
        'static inline void dyn_mem_write(void) {}\n'
        'static inline void dyn_mem_execute(void) {}\n'
        'static inline void dyn_cache_invalidate(const void *start, size_t size) {\n'
        '    FlushInstructionCache(GetCurrentProcess(), start, size);\n'
        '}\n#else',
        1)


def patch_dyn_cache(text):
    """The code cache in memory of mmap (MAP_JIT on macOS), and the switches around the code that
    cache_init and the cache reset write (see JIT_HELPERS)."""
    text = replace_once(text, 'class CodePageHandlerDynRec;\t// forward\n', JIT_HELPERS + '\nclass CodePageHandlerDynRec;\t// forward\n')
    text = replace_once(text, '''#else
			cache_code_start_ptr=(Bit8u*)malloc(CACHE_TOTAL+CACHE_MAXSIZE+PAGESIZE_TEMP-1+PAGESIZE_TEMP);
#endif
			if(!cache_code_start_ptr) E_Exit("Allocating dynamic cache failed");''', '''#elif defined(DBP_NEO98_MAP_JIT)
			cache_code_start_ptr=(Bit8u*)mmap(NULL, CACHE_TOTAL+CACHE_MAXSIZE+PAGESIZE_TEMP-1+PAGESIZE_TEMP,
				PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANON|MAP_JIT, -1, 0);
			if (cache_code_start_ptr == (Bit8u*)MAP_FAILED) cache_code_start_ptr = NULL;
#else
			cache_code_start_ptr=(Bit8u*)malloc(CACHE_TOTAL+CACHE_MAXSIZE+PAGESIZE_TEMP-1+PAGESIZE_TEMP);
#endif
			if(!cache_code_start_ptr) E_Exit("Allocating dynamic cache failed");''')
    text = replace_once(text, '''#if (C_HAVE_MPROTECT)
			if(mprotect(''', '''#if (C_HAVE_MPROTECT) && !defined(DBP_NEO98_MAP_JIT)
			if(mprotect(''')
    # cache_init: the default blocks for the block links and the run code.
    text = replace_once(text, '''		// setup the default blocks for block linkage returns
		cache.pos=&cache_code_link_blocks[0];
#ifndef WORDS_BIGENDIAN''', '''		// setup the default blocks for block linkage returns
		dyn_mem_write(); // NEO98
		cache.pos=&cache_code_link_blocks[0];
#ifndef WORDS_BIGENDIAN''')
    text = replace_once(text, '''		cache_block_closing(link_blocks[1].cache.start, cache.pos-link_blocks[1].cache.start);
#endif

		cache.free_pages=0;''', '''		cache_block_closing(link_blocks[1].cache.start, cache.pos-link_blocks[1].cache.start);
#endif
		dyn_mem_execute(); // NEO98
		dyn_cache_invalidate(cache_code_link_blocks, PAGESIZE_TEMP);

		cache.free_pages=0;''')
    text = replace_once(text, '''#elif defined(WIIU)
#else
		free(cache_code_start_ptr);
#endif''', '''#elif defined(WIIU)
#elif defined(DBP_NEO98_MAP_JIT)
		munmap(cache_code_start_ptr, CACHE_TOTAL+CACHE_MAXSIZE+PAGESIZE_TEMP-1+PAGESIZE_TEMP);
#else
		free(cache_code_start_ptr);
#endif''')
    return replace_once(text, '''		/* Setup the default blocks for block linkage returns */
		cache.pos=&cache_code_link_blocks[0];
		link_blocks[0].cache.start=cache.pos;
		dyn_return(BR_Link1,false);
		cache.pos=&cache_code_link_blocks[32];
		link_blocks[1].cache.start=cache.pos;
		dyn_return(BR_Link2,false);''', '''		/* Setup the default blocks for block linkage returns */
		dyn_mem_write(); // NEO98
		cache.pos=&cache_code_link_blocks[0];
		link_blocks[0].cache.start=cache.pos;
		dyn_return(BR_Link1,false);
		cache.pos=&cache_code_link_blocks[32];
		link_blocks[1].cache.start=cache.pos;
		dyn_return(BR_Link2,false);
		dyn_mem_execute(); // NEO98
		dyn_cache_invalidate(cache_code_link_blocks, 64);''')


def patch_decoder(text):
    """A block is translated with the thread switched to writing and runs only
    after the switch back and the invalidation of everything written, which
    may reach past the size of the block into the reserve at the end of the
    cache (see JIT_HELPERS)."""
    text = replace_once(text, '''	codepage->AddCacheBlock(decode.block);

	InitFlagsOptimization();''', '''	codepage->AddCacheBlock(decode.block);
	dyn_mem_write(); // NEO98

	InitFlagsOptimization();''')
    return replace_once(text, '''	decode.active_block->page.end=(Bit16u)decode.page.index;
//	LOG_MSG''', '''	decode.active_block->page.end=(Bit16u)decode.page.index;
	dyn_mem_execute(); // NEO98
	{
		const Bitu written=(Bitu)(cache.pos-decode.block->cache.start);
		dyn_cache_invalidate(decode.block->cache.start, written>decode.block->cache.size ? written : decode.block->cache.size);
	}
//	LOG_MSG''')


def patch_armv8(text):
    """The instruction cache after each block through the call of macOS; the
    DC CIVAC/IC IVAU loop of the backend is written for Linux."""
    guard = '#if defined(DBP_NEO98_MAP_JIT) || defined(_WIN32)' if sys.platform == 'win32' else '#if defined(DBP_NEO98_MAP_JIT)'
    return replace_once(text, '''static void cache_block_closing(const Bit8u* block_start,Bitu block_size) {
	//flush cache
	cache_flush((char *)block_start, (char *)(block_start+block_size));
}''', f'''static void cache_block_closing(const Bit8u* block_start,Bitu block_size) {{
	//flush cache
{guard}
	dyn_cache_invalidate(block_start, block_size); // NEO98
#else
	cache_flush((char *)block_start, (char *)(block_start+block_size));
#endif
}}''')


def patch_voodoo(text):
    """The 3dfx Voodoo drawn by the host (tools/dosbox_pure_voodoo.inc).

    Upstream's OpenGL path records what the card draws on the DOS thread and
    plays the record with OpenGL on the thread of retro_run. The record stays;
    these patches add to it what the pixel pipeline of Gpu::Backend takes:

    1. A vertex also carries its place without upstream's OpenGL correction,
       the iterated Z and 1/w, the iterated alpha (upstream puts zaColor
       there for a depth compare against it) and s/w, t/w and 1/w per TMU.
    2. A command also carries fbzMode unmasked, zaColor, tLOD and tDetail.
    3. A texture upload also carries its mip levels.
    4. A read through the linear frame buffer takes the host's pixels: what
       is recorded goes to the host first, as a card empties its FIFO, and
       the host brings the buffer back (neo98_voodoo_read_pixel).
    """
    text = replace_once(text, '#include "dbp_threads.h"\n', '#include "dbp_threads.h"\n#include "neo98_dbp.h" // NEO98\n')
    text = replace_once(text, """	INT32 smax, tmax;
	UINT32 textureidx;
	rgb_t buf[256*256];
};""", """	INT32 smax, tmax;
	UINT32 textureidx;
	UINT32 neo98_levels; // NEO98: the mip levels in buf, the largest first
	rgb_t buf[256*256 + 256*128];
};""")
    text = replace_once(text, """	float fogblend, mlodblend[2];
	struct { float sw,tw,w; } m[2];
};""", """	float fogblend, mlodblend[2];
	struct { float sw,tw,w; } m[2];
	// NEO98: what the host's pixel pipeline iterates (dosbox_pure_voodoo.inc)
	float neo98_x, neo98_y, neo98_z, neo98_oow, neo98_a;
	struct { float s,t,q; } neo98_m[2];
};""")
    text = replace_once(text, """	UINT32 textureidx[2];
};

struct ogl_clipping""", """	UINT32 textureidx[2];
	UINT32 neo98_fbz_mode, neo98_zacolor, neo98_lod[2], neo98_detail[2]; // NEO98
};

struct ogl_clipping""")
    # The two pixel commands: every field is compared, so the new ones are set.
    text = replace_once(text, """		cmd.geometry.textureidx[0] = cmd.geometry.textureidx[1] = 0;
		vogl->cmdbuf.AddCommand(cmd);""", """		cmd.geometry.textureidx[0] = cmd.geometry.textureidx[1] = 0;
		cmd.geometry.neo98_fbz_mode = cmd.geometry.neo98_zacolor = cmd.geometry.neo98_lod[0] = cmd.geometry.neo98_lod[1] = cmd.geometry.neo98_detail[0] = cmd.geometry.neo98_detail[1] = 0; // NEO98
		vogl->cmdbuf.AddCommand(cmd);""")
    text = replace_once(text, """	cmd.geometry.textureidx[0] = cmd.geometry.textureidx[1] = 0;

	if (memcmp(&cmd.geometry, &vogl->cmdbuf.last_geometry, sizeof(cmd.geometry)))""", """	cmd.geometry.textureidx[0] = cmd.geometry.textureidx[1] = 0;
	cmd.geometry.neo98_fbz_mode = cmd.geometry.neo98_zacolor = cmd.geometry.neo98_lod[0] = cmd.geometry.neo98_lod[1] = cmd.geometry.neo98_detail[0] = cmd.geometry.neo98_detail[1] = 0; // NEO98

	if (memcmp(&cmd.geometry, &vogl->cmdbuf.last_geometry, sizeof(cmd.geometry)))""")
    # The triangle command.
    text = replace_once(text, """	cmd.geometry.textureidx[0] = cmd.geometry.textureidx[1] = 0;
	if (!FBIINIT3_DISABLE_TMUS(reg[fbiInit3].u) && FBZCP_TEXTURE_ENABLE(FBZCOLORPATH))""", """	cmd.geometry.textureidx[0] = cmd.geometry.textureidx[1] = 0;
	cmd.geometry.neo98_fbz_mode = FBZMODE; // NEO98
	cmd.geometry.neo98_zacolor = reg[zaColor].u;
	cmd.geometry.neo98_lod[0] = cmd.geometry.neo98_lod[1] = cmd.geometry.neo98_detail[0] = cmd.geometry.neo98_detail[1] = 0;
	if (!FBIINIT3_DISABLE_TMUS(reg[fbiInit3].u) && FBZCP_TEXTURE_ENABLE(FBZCOLORPATH))""")
    text = replace_once(text, """			cmd.geometry.eff.tex_mode[i] = (TEXMODE & VOODOO_OGL_TEXMODE_USEDBITS);
""", """			cmd.geometry.eff.tex_mode[i] = (TEXMODE & VOODOO_OGL_TEXMODE_USEDBITS);
			cmd.geometry.neo98_lod[i] = tmu.reg[tLOD].u; // NEO98
			cmd.geometry.neo98_detail[i] = tmu.reg[tDetail].u;
""")
    text = replace_once(text, """				//GFX_ShowMsg("[VOGL] Preparing texture #%d with id %d and texkey %08x and size %d,%d", textureidx, vogl->textures.data[textureidx].id, texturekey, smax, tmax);
""", """				neo98_voodoo_levels(tu, tmu, ilod, tformat); // NEO98
""")
    # The vertices of the triangle.
    text = replace_once(text, """		vd.a = (float)(fbi.starta + ((dy * fbi.dady)>>4) + ((dx * fbi.dadx)>>4)) / (float)(1<<20);
""", """		vd.a = (float)(fbi.starta + ((dy * fbi.dady)>>4) + ((dx * fbi.dadx)>>4)) / (float)(1<<20);
		vd.neo98_a = vd.a; // NEO98
		vd.neo98_x = (float)x / 16.0f;
		vd.neo98_y = (float)y / 16.0f;
		vd.neo98_m[0].s = vd.neo98_m[0].t = vd.neo98_m[0].q = vd.neo98_m[1].s = vd.neo98_m[1].t = vd.neo98_m[1].q = 0.0f;
""")
    text = replace_once(text, """		vd.d = (float)d / (float)0xffff;
""", """		vd.d = (float)d / (float)0xffff;
		vd.neo98_z = (float)iterz / 4096.0f; // NEO98: 20.12 to the 16 bit depth
		vd.neo98_oow = (float)((double)iterw / 4294967296.0); // 16.32
""")
    text = replace_once(text, """			const INT64 titert = tmu.startt + ((dy * tmu.dtdy)>>4) + ((dx * tmu.dtdx)>>4);
""", """			const INT64 titert = tmu.startt + ((dy * tmu.dtdy)>>4) + ((dx * tmu.dtdx)>>4);
			// NEO98: s/w and t/w in texels of a texture 256 wide, and 1/w
			vd.neo98_m[i].s = (float)((double)titers / 4294967296.0);
			vd.neo98_m[i].t = (float)((double)titert / 4294967296.0);
			vd.neo98_m[i].q = (TEXMODE_ENABLE_PERSPECTIVE(TEXMODE) ? (float)((double)titerw / 4294967296.0) : 1.0f);
""")
    # Reads through the linear frame buffer.
    text = replace_once(text, """	const ogl_pixels* pixels; UINT32 off; const UINT8* rgba;
""", """	if (neo98_voodoo_sink()) return neo98_voodoo_read_pixel(x, y); // NEO98
	const ogl_pixels* pixels; UINT32 off; const UINT8* rgba;
""")
    text = replace_once(text, """static INLINE void voodoo_ogl_texture_clear(UINT32 tmunum, UINT32 texbase1, UINT32 texbase2)
{""", """#include "neo98_voodoo.inc" // NEO98

static INLINE void voodoo_ogl_texture_clear(UINT32 tmunum, UINT32 texbase1, UINT32 texbase2)
{""")
    # Saved states. Upstream reads the frame buffers back
    # from OpenGL before it saves; here they are the host's, and the host
    # hands them back the way it answers a read through the linear frame
    # buffer (neo98_voodoo_write_back). A load forgets the record and the
    # textures, which belonged to the machine before the load, and has the
    # host take the buffers of the state with the next frame (neo98_restore).
    text = replace_once(text, """		if (vogl && (v_perf & V_PERFFLAG_OPENGL) && (ar.mode == DBPArchive::MODE_SAVE || ar.mode == DBPArchive::MODE_SIZE))
""", """		if (neo98_voodoo_sink() && (ar.mode == DBPArchive::MODE_SAVE || ar.mode == DBPArchive::MODE_SIZE)) neo98_voodoo_write_back(); // NEO98
		if (vogl && (v_perf & V_PERFFLAG_OPENGL) && !neo98_voodoo_sink() && (ar.mode == DBPArchive::MODE_SAVE || ar.mode == DBPArchive::MODE_SIZE)) // NEO98
""")
    text = replace_once(text, """			if (vogl_active && !usevogl) voodoo_ogl_state::Deactivate();
""", """			if (vogl_active && neo98_voodoo_sink()) voodoo_ogl_state::Deactivate(); // NEO98
			neo98_lfb.valid = neo98_lfb.pending = neo98_lfb.scanned = neo98_lfb.wanted = 0;
			if (neo98_voodoo_sink() && ar.mode == DBPArchive::MODE_LOAD) neo98_restore = true;
			if (vogl_active && !usevogl) voodoo_ogl_state::Deactivate();
""")
    return text


# The conditions of Jcc, SETcc and CMOVcc in the order of their low nibble.
CONDITIONS = ['O', 'NO', 'B', 'NB', 'Z', 'NZ', 'BE', 'NBE', 'S', 'NS', 'P', 'NP', 'L', 'NL', 'LE', 'NLE']


def patch_cmov_normal(text, width):
    """CMOVcc Gv,Ev (0F 40 to 0F 4F) in the interpreter. Upstream stops at
    the Pentium MMX; a program built for the Pentium Pro (gcc -march=i686)
    ended as an illegal opcode. The source operand is read whether or not the
    condition holds, as the processor does, so a bad address faults either way."""
    case, reg, ea, load, kind = (('CASE_0F_W', 'rmrw', 'earw', 'LoadMw', 'Bit16u') if width == 16 else
                                 ('CASE_0F_D', 'rmrd', 'eard', 'LoadMd', 'Bit32u'))
    get_reg, get_ea = ('GetRMrw', 'GetEArw') if width == 16 else ('GetRMrd', 'GetEArd')
    lines = ''.join(
        f"\t{case}(0x{0x40 + i:02x})\t\t\t\t\t\t\t\t\t\t\t\t/* CMOV{name} (NEO98) */\n"
        f"\t\t{{\n\t\t\t{get_reg};\n"
        f"\t\t\tif (rm >= 0xc0) {{{get_ea};if (TFLG_{name}) *{reg}=*{ea};}}\n"
        f"\t\t\telse {{GetEAa;const {kind} neo98_value={load}(eaa);if (TFLG_{name}) *{reg}=neo98_value;}}\n"
        f"\t\t\tbreak;\n\t\t}}\n" for i, name in enumerate(CONDITIONS))
    marker = f"\t{case}(0x80)\t\t\t\t\t\t\t\t\t\t\t\t/* JO */\n"
    return replace_once(text, marker, lines + marker)


def patch_fpu(text):
    """The x87 instructions of the Pentium Pro: FCMOVcc (DA C0 to DA DF,
    DB C0 to DB DF) and FCOMI, FUCOMI, FCOMIP, FUCOMIP (DB E8 to DB F7,
    DF E8 to DF F7), which compare into the flags of the processor."""
    text = replace_once(text, '#include "fpu_instructions.h"\n', """#include "fpu_instructions.h"
// NEO98: the comparisons of the Pentium Pro set ZF, PF and CF as FCOM sets
// C3, C2 and C0, clear OF, SF and AF, and leave the status word alone.
#include "../cpu/lazyflags.h"
static void FPU_NEO98_FCOMI(Bitu st, Bitu other, bool unordered) {
	const Bit16u saved = fpu.sw;
	if (unordered) FPU_FUCOM(st, other); else FPU_FCOM(st, other);
	const Bit16u compared = fpu.sw;
	fpu.sw = saved;
	FillFlags();
	SETFLAGBIT(ZF, compared & 0x4000);
	SETFLAGBIT(PF, compared & 0x0400);
	SETFLAGBIT(CF, compared & 0x0100);
	SETFLAGBIT(OF, false);
	SETFLAGBIT(SF, false);
	SETFLAGBIT(AF, false);
}
""")
    text = replace_once(text, """	switch(group){
	case 0x05:
		switch(sub){
		case 0x01:		/* FUCOMPP */""", """	switch(group){
	case 0x00: if (TFLG_B) FPU_FST(STV(sub),TOP); break;	/* FCMOVB (NEO98) */
	case 0x01: if (TFLG_Z) FPU_FST(STV(sub),TOP); break;	/* FCMOVE */
	case 0x02: if (TFLG_BE) FPU_FST(STV(sub),TOP); break;	/* FCMOVBE */
	case 0x03: if (TFLG_P) FPU_FST(STV(sub),TOP); break;	/* FCMOVU */
	case 0x05:
		switch(sub){
		case 0x01:		/* FUCOMPP */""")
    text = replace_once(text, """	switch (group) {
	case 0x04:
		switch (sub) {
		case 0x00:				//FNENI""", """	switch (group) {
	case 0x00: if (TFLG_NB) FPU_FST(STV(sub),TOP); break;	/* FCMOVNB (NEO98) */
	case 0x01: if (TFLG_NZ) FPU_FST(STV(sub),TOP); break;	/* FCMOVNE */
	case 0x02: if (TFLG_NBE) FPU_FST(STV(sub),TOP); break;	/* FCMOVNBE */
	case 0x03: if (TFLG_NP) FPU_FST(STV(sub),TOP); break;	/* FCMOVNU */
	case 0x05: FPU_NEO98_FCOMI(TOP,STV(sub),true); break;	/* FUCOMI */
	case 0x06: FPU_NEO98_FCOMI(TOP,STV(sub),false); break;	/* FCOMI */
	case 0x04:
		switch (sub) {
		case 0x00:				//FNENI""")
    text = replace_once(text, """	case 0x04:
		switch(sub){
			case 0x00:     /* FNSTSW AX*/""", """	case 0x05: FPU_NEO98_FCOMI(TOP,STV(sub),true); FPU_FPOP(); break;	/* FUCOMIP (NEO98) */
	case 0x06: FPU_NEO98_FCOMI(TOP,STV(sub),false); FPU_FPOP(); break;	/* FCOMIP */
	case 0x04:
		switch(sub){
			case 0x00:     /* FNSTSW AX*/""")
    return text


def patch_dyn_fpu(text):
    """The same x87 instructions in the recompiler: the handlers of the
    interpreter, called with the flags of the instructions before kept."""
    for number, condition in (('2', 'decode.modrm.reg < 4'),
                              ('3', '(decode.modrm.reg < 4 || decode.modrm.reg == 5 || decode.modrm.reg == 6)'),
                              ('7', '(decode.modrm.reg == 5 || decode.modrm.reg == 6)')):
        text = replace_once(text, f"static void dyn_fpu_esc{number}(){{\n\tdyn_get_modrm();  \n", f"""static void dyn_fpu_esc{number}(){{
	dyn_get_modrm();
	if (decode.modrm.mod == 3 && {condition}) {{ // NEO98: FCMOVcc, FCOMI and their kin
		AcquireFlags(FMASK_TEST);
		gen_call_function_I((void*)&FPU_ESC{number}_Normal,decode.modrm.val);
		return;
	}}
""")
    return text


def patch_dyn_opcodes(text):
    """CMOVcc in the recompiler: the condition as for a conditional jump,
    and the move skipped when it does not hold."""
    return replace_once(text, "static void dyn_loop(LoopTypes type) {\n", """// NEO98: CMOVcc Gv,Ev
static void dyn_cmov(BranchTypes btype) {
	dyn_get_modrm();
	AcquireFlags(FMASK_TEST);
	dyn_branchflag_to_reg(btype);
	const Bit8u* skip=gen_create_branch_on_zero(FC_RETOP,true);
	if (decode.modrm.mod<3) {
		dyn_fill_ea(FC_ADDR);
		dyn_read_word(FC_ADDR,FC_OP1,decode.big_op);
	} else {
		MOV_REG_WORD_TO_HOST_REG(FC_OP1,decode.modrm.rm,decode.big_op);
	}
	MOV_REG_WORD_FROM_HOST_REG(FC_OP1,decode.modrm.reg,decode.big_op);
	gen_fill_branch(skip);
}

static void dyn_loop(LoopTypes type) {
""")


def patch_dyn_decoder_cmov(text):
    marker = ("\t\t\t\t// short conditional jumps\n"
              "\t\t\t\tcase 0x80:case 0x81:case 0x82:case 0x83:case 0x84:case 0x85:case 0x86:case 0x87:\t\n")
    return replace_once(text, marker, """				// NEO98: conditional moves
				case 0x40:case 0x41:case 0x42:case 0x43:case 0x44:case 0x45:case 0x46:case 0x47:
				case 0x48:case 0x49:case 0x4a:case 0x4b:case 0x4c:case 0x4d:case 0x4e:case 0x4f:
					dyn_cmov((BranchTypes)(dual_code&0xf));
					break;

""" + marker)


def patch_cpu_type(name):
    """The processor types pentium_pro and pentium_ii: what a program asks
    CPUID for before it uses the instructions above. Family 6 with FPU, time
    stamp counter and CMOV, the Pentium II with MMX as well (patch_config);
    memory privilege checks as the Pentium."""
    def cpu_h(text):
        return replace_once(text, "#define CPU_ARCHTYPE_PENTIUMSLOW	0x50\n",
                            "#define CPU_ARCHTYPE_PENTIUMSLOW	0x50\n#define CPU_ARCHTYPE_PENTIUM_PRO		0x60 // NEO98\n"
                            "#define CPU_ARCHTYPE_PENTIUM_II		0x65 // NEO98\n")

    def cpu_cpp(text):
        text = replace_once(text, """			reg_edx=0x00000011;	/* FPU+TimeStamp/RDTSC */
""", """			reg_edx=0x00000011;	/* FPU+TimeStamp/RDTSC */
		} else if (CPU_ArchitectureType==CPU_ARCHTYPE_PENTIUM_PRO) { // NEO98
			reg_eax=0x611;		/* intel pentium pro */
			reg_ebx=0;			/* Not Supported */
			reg_ecx=0;			/* No features */
			reg_edx=0x00008011;	/* FPU+TimeStamp/RDTSC+CMOV */
		} else if (CPU_ArchitectureType==CPU_ARCHTYPE_PENTIUM_II) { // NEO98
			reg_eax=0x633;		/* intel pentium ii */
			reg_ebx=0;			/* Not Supported */
			reg_ecx=0;			/* No features */
			reg_edx=0x00808011;	/* FPU+TimeStamp/RDTSC+CMOV+MMX */
""")
        text = replace_once(text, """			CPU_ArchitectureType = CPU_ARCHTYPE_PENTIUMSLOW;
""", """			CPU_ArchitectureType = CPU_ARCHTYPE_PENTIUMSLOW;
		} else if (cputype == "pentium_pro") { // NEO98
			CPU_ArchitectureType = CPU_ARCHTYPE_PENTIUM_PRO;
		} else if (cputype == "pentium_ii") { // NEO98
			CPU_ArchitectureType = CPU_ARCHTYPE_PENTIUM_II;
""")
        # The reset value of DR6 is the Pentium's from the Pentium on.
        return replace_once(text, """		if (CPU_ArchitectureType==CPU_ARCHTYPE_PENTIUMSLOW) {
#else""", """		if (CPU_ArchitectureType>=CPU_ARCHTYPE_PENTIUMSLOW) { // NEO98: the Pentium Pro too
#else""")

    def paging(text):
        marker = "case CPU_ARCHTYPE_PENTIUMSLOW:\n"
        assert text.count(marker) == 3, 'the Pentium cases of paging.cpp'
        return text.replace(marker, marker.rstrip('\n') + " case CPU_ARCHTYPE_PENTIUM_PRO: case CPU_ARCHTYPE_PENTIUM_II: // NEO98\n")

    def dosbox(text):
        marker = '"pentium_slow", "'
        assert text.count(marker) == 2, 'the processor types of dosbox.cpp'
        return text.replace(marker, '"pentium_slow", "pentium_pro", "pentium_ii", "')

    def options(text):
        return replace_once(text, """			{ "pentium_slow", "Pentium (slow) - 586 instruction set with memory privilege checks" },
""", """			{ "pentium_slow", "Pentium (slow) - 586 instruction set with memory privilege checks" },
			{ "pentium_pro", "Pentium Pro (slow) - 686 instruction set with CMOV" },
			{ "pentium_ii", "Pentium II (slow) - 686 instruction set with CMOV and MMX" },
""")
    return {'cpu_h': cpu_h, 'cpu_cpp': cpu_cpp, 'paging': paging, 'dosbox': dosbox, 'options': options}[name]


def chain(*functions):
    def run(text):
        for function in functions:
            text = function(text)
        return text
    return run


def patch_config(text):
    """MMX on. Upstream ships the instructions (core_normal/prefix_0f_mmx.h,
    core_dynrec/dyn_mmx.h) and builds them only where it tested them."""
    return replace_once(text, "#define C_MMX 0 ", "#define C_MMX 1 ")


def patch_messages(text):
    """The shell's messages in Windows 98's words (DBP_Neo98Message): what the
    machine's own shell still runs, the autoexec with the PIF's batch file,
    answers as COMMAND.COM does."""
    return replace_once(text, '''const char * MSG_Get(char const * msg)
{
''', '''const char * MSG_Get(char const * msg)
{
	extern const char* DBP_Neo98Message(const char* name); // NEO98
	if (const char* neo98 = DBP_Neo98Message(msg)) return neo98;
''')


def patch_shell_environment(text):
    """The environment of a DOS box of Windows 98 (tools/dos_memory_fixture.c,
    docs/ENVIRONMENT.md): the session's strings the host hands over
    (DBP_Neo98.environment), in their order and spelling, as many as the
    shell's block holds; without them TMP, TEMP, PROMPT, winbootdir, PATH,
    COMSPEC and windir in this order, with the shell of this machine for
    COMSPEC and its drive Z: last in PATH. The Sound Blaster's BLASTER
    follows from the autoexec."""
    return replace_once(text, '''	/* Setup environment */
	PhysPt env_write=PhysMake(env_seg,0);
	MEM_BlockWrite(env_write,path_string,(Bitu)(strlen(path_string)+1));
	env_write += (PhysPt)(strlen(path_string)+1);
	MEM_BlockWrite(env_write,comspec_string,(Bitu)(strlen(comspec_string)+1));
	env_write += (PhysPt)(strlen(comspec_string)+1);
''', '''	/* Setup environment */
	PhysPt env_write=PhysMake(env_seg,0);
	extern bool DBP_Neo98Active();
	extern const char* DBP_Neo98Environment();
	if (DBP_Neo98Active() && DBP_Neo98Environment()[0]) { // NEO98: the session's variables, as Windows gives them
		// The block ends at DOS_MEM_START; its last zero, the count and the shell's name follow the strings.
		const PhysPt env_end = PhysMake(env_seg,0) + (PhysPt)(DOS_MEM_START-env_seg)*16 - 4 - (PhysPt)strlen(full_name);
		for (const char* s = DBP_Neo98Environment(); *s;) {
			const char* e = strchr(s,'\\n');
			const Bitu n = e ? (Bitu)(e-s) : (Bitu)strlen(s);
			if (!n || env_write + n + 1 >= env_end) break;
			MEM_BlockWrite(env_write,s,n); env_write += (PhysPt)n;
			mem_writeb(env_write++,0);
			if (!e) break;
			s = e+1;
		}
	} else if (DBP_Neo98Active()) { // NEO98: the variables of a DOS box of Windows 98
		static const char* const strings[] = { "TMP=C:\\\\WINDOWS\\\\TEMP", "TEMP=C:\\\\WINDOWS\\\\TEMP", "PROMPT=$p$g",
			"winbootdir=C:\\\\WINDOWS", "PATH=C:\\\\WINDOWS;C:\\\\WINDOWS\\\\COMMAND;Z:\\\\", "COMSPEC=Z:\\\\COMMAND.COM",
			"windir=C:\\\\WINDOWS" };
		for (const char* s : strings) { MEM_BlockWrite(env_write,s,(Bitu)(strlen(s)+1)); env_write += (PhysPt)(strlen(s)+1); }
	} else {
	MEM_BlockWrite(env_write,path_string,(Bitu)(strlen(path_string)+1));
	env_write += (PhysPt)(strlen(path_string)+1);
	MEM_BlockWrite(env_write,comspec_string,(Bitu)(strlen(comspec_string)+1));
	env_write += (PhysPt)(strlen(comspec_string)+1);
	}
''')


def patch_execute_memory(text):
    """The environment of a program and the end of a DPMI client. MS-DOS makes
    the program's copy of the environment as large as its strings, the
    word before the name and the name (Windows 98: 192 bytes for 160 of
    strings and C:\\MEMPLAIN.COM); DOSBox kept 83 bytes free and 256 at
    least. A program that ends takes the DPMI client it was with it."""
    text = replace_once(text, '''	Bit16u size=long2para(envsize+ENV_KEEPFREE);
''', '''	Bit16u size=long2para(envsize+ENV_KEEPFREE);
	{
		char envname[DOS_PATHLENGTH];
		if (DBP_Neo98Active() && DOS_Canonicalize(name,envname)) size=long2para(envsize+2+(Bitu)strlen(envname)+1); // NEO98
	}
''')
    text = replace_once(text, '''	if (size < 16) size = 16;
''', '''	if (size < 16 && !DBP_Neo98Active()) size = 16; // NEO98: as MS-DOS, the size of the strings
''')
    return replace_once(text, '''void DOS_Terminate(Bit16u pspseg,bool tsr,Bit8u exitcode) {
''', '''void DBP_Neo98DpmiTerminate(Bit16u psp); // NEO98: neo98_dpmi.inc
void DBP_Neo98ProgramCode(Bit16u psp, Bit8u code); // NEO98: dosbox_pure_libretro.cpp
void DOS_Terminate(Bit16u pspseg,bool tsr,Bit8u exitcode) {
	if (!tsr && DBP_Neo98Active()) DBP_Neo98DpmiTerminate(pspseg); // NEO98: a DPMI client ends with its program
	if (DBP_Neo98Active()) DBP_Neo98ProgramCode(pspseg, exitcode); // NEO98: the code of a batch file's window
''')


def patch_int_type(text):
    """The kind of the last interrupt, for the DPMI host (neo98_dpmi.inc):
    vector 08h of protected mode is the timer or a double fault, 0Dh the
    printer or a general protection fault."""
    text = replace_once(text, '''	lastint=num;
	FillFlags();
''', '''	lastint=num;
	neo98_last_int_type=type; // NEO98
	FillFlags();
''')
    return replace_once(text, '''void CPU_Interrupt(Bitu num,Bitu type,Bitu oldeip) {
''', '''Bitu neo98_last_int_type = 0; // NEO98: neo98_dpmi.inc
void CPU_Interrupt(Bitu num,Bitu type,Bitu oldeip) {
''')


def patch_conventional(text):
    """The end of conventional memory as a DOS box of Windows has it: the PIF's
    size counted from where Windows' MS-DOS ends (DBP_Neo98.conventional_top);
    INT 12h answers it, and the free block ends there, the rest of the
    first 640 KB a block of DOS's own. Without a limit the last block ends at
    A000h, as Windows' does (tools/dos_memory_fixture.c): the machine has no
    upper memory to link at 9FFFh then (umb=false)."""
    text = replace_once(text, '''		/* complete memory up to 640k available */
		/* last paragraph used to add UMB chain to low-memory MCB chain */
		mcb.SetSize(0x9FFE - DOS_MEM_START - mcb_sizes);
	}
''', '''		/* complete memory up to 640k available */
		/* last paragraph used to add UMB chain to low-memory MCB chain */
		mcb.SetSize(0x9FFE - DOS_MEM_START - mcb_sizes);
		if (DBP_Neo98Active()) mcb.SetSize(0x9FFF - DOS_MEM_START - mcb_sizes); // NEO98: no UMB link, the end at A000h
		const unsigned top = DBP_Neo98Active() ? DBP_Neo98State()->conventional_top : 0; // NEO98
		if (top > DOS_MEM_START + mcb_sizes + 0x100u && top < 0x9FFFu)
		{
			const unsigned start = DBP_Neo98State()->conventional_start;
			if (start > DOS_MEM_START + mcb_sizes + 1u && start + 0x100u < top)
			{
				// What Windows' MS-DOS holds below its first free block.
				mcb.SetPSPSeg(MCB_DOS);
				mcb.SetSize((Bit16u)(start - 1 - (DOS_MEM_START + mcb_sizes)));
				mcb.SetType(0x4d);
				mcb.SetPt((Bit16u)start);
				mcb.SetPSPSeg(MCB_FREE);
				mcb_sizes = (Bit16u)(start - DOS_MEM_START);
			}
			mcb.SetSize((Bit16u)(top - 1 - (DOS_MEM_START + mcb_sizes)));
			mcb.SetType(0x4d);
			DOS_MCB rest((Bit16u)top);
			rest.SetPSPSeg(MCB_DOS);
			rest.SetSize((Bit16u)(0x9FFF - top));
			rest.SetType(0x5a);
			mem_writew(BIOS_MEMORY_SIZE, (Bit16u)(top / 64));
		}
	}
''')
    return replace_once(text, '#include "dosbox.h"\n', '#include "dosbox.h"\n#include "bios.h"\n#include "neo98_dbp.h" // NEO98\n')


def patch_xms_limit(text):
    """XMS as a DOS box of Windows gives it (tools/dos_memory_fixture.c):
    version 3.00 of a driver 3.5Fh, the HMA there and DOS's, the free memory
    and the blocks within the PIF's XMS size (DBP_Neo98.xms_kb), the
    highest address after it."""
    text = replace_once(text, '#define XMS_DRIVER_VERSION					0x0301	/* my driver version 3.01 */',
                        '#define XMS_DRIVER_VERSION					0x035f	/* NEO98: the revision of Windows 95 and 98 */')
    text = replace_once(text, '''Bitu XMS_QueryFreeMemory(Bit16u& largestFree, Bit16u& totalFree) {
	/* Scan the tree for free memory and find largest free block */
	totalFree=(Bit16u)(MEM_FreeTotal()*4);
	largestFree=(Bit16u)(MEM_FreeLargest()*4);
	if (!totalFree) return XMS_OUT_OF_SPACE;
	return 0;
}
''', '''static Bitu XMS_Neo98Used() { // NEO98: KB in the blocks of the program
	Bitu used=0;
	for (Bitu i=1;i<XMS_HANDLES;i++) if (!xms_handles[i].free) used+=xms_handles[i].size;
	return used;
}
static Bitu XMS_Neo98Left() { // NEO98: KB the PIF still allows, or all
	const Bitu limit=DBP_Neo98Active() ? DBP_Neo98State()->xms_kb : ~0u;
	if (limit==~0u) return ~(Bitu)0;
	const Bitu used=XMS_Neo98Used();
	return used<limit ? limit-used : 0;
}
Bitu XMS_QueryFreeMemory(Bit16u& largestFree, Bit16u& totalFree) {
	/* Scan the tree for free memory and find largest free block */
	Bitu total=MEM_FreeTotal()*4, largest=MEM_FreeLargest()*4;
	const Bitu left=XMS_Neo98Left();
	if (total>left) total=left;
	if (largest>left) largest=left;
	totalFree=(Bit16u)(total>0xffff ? 0xffff : total);
	largestFree=(Bit16u)(largest>0xffff ? 0xffff : largest);
	if (!totalFree && left) return XMS_OUT_OF_SPACE;
	return 0;
}
''')
    text = replace_once(text, '''	MemHandle mem;
	if (size!=0) {
		Bitu pages=(size/4) + ((size & 3) ? 1 : 0);''', '''	MemHandle mem;
	if (size>XMS_Neo98Left()) return XMS_OUT_OF_SPACE; // NEO98
	if (size!=0) {
		Bitu pages=(size/4) + ((size & 3) ? 1 : 0);''')
    text = replace_once(text, '''	if (xms_handles[handle].locked>0) return XMS_BLOCK_LOCKED;
	Bitu pages=newSize/4 + ((newSize & 3) ? 1 : 0);''', '''	if (xms_handles[handle].locked>0) return XMS_BLOCK_LOCKED;
	if (newSize>xms_handles[handle].size && newSize-xms_handles[handle].size>XMS_Neo98Left()) return XMS_OUT_OF_SPACE; // NEO98
	Bitu pages=newSize/4 + ((newSize & 3) ? 1 : 0);''')
    text = replace_once(text, '''		reg_bx=XMS_DRIVER_VERSION;
		reg_dx=0;	/* No we don't have HMA */
		break;
	case XMS_ALLOCATE_HIGH_MEMORY:								/* 01 */
		reg_ax=0;
		reg_bl=HIGH_MEMORY_NOT_EXIST;
		break;
	case XMS_FREE_HIGH_MEMORY:									/* 02 */
		reg_ax=0;
		reg_bl=HIGH_MEMORY_NOT_EXIST;
		break;
''', '''		reg_bx=XMS_DRIVER_VERSION;
		reg_dx=DBP_Neo98Active() ? 1 : 0;	/* NEO98: the HMA is there, DOS has it */
		break;
	case XMS_ALLOCATE_HIGH_MEMORY:								/* 01 */
		reg_ax=0;
		reg_bl=DBP_Neo98Active() ? HIGH_MEMORY_IN_USE : HIGH_MEMORY_NOT_EXIST;
		break;
	case XMS_FREE_HIGH_MEMORY:									/* 02 */
		reg_ax=0;
		reg_bl=DBP_Neo98Active() ? HIGH_MEMORY_NOT_ALLOCATED : HIGH_MEMORY_NOT_EXIST;
		break;
''')
    text = replace_once(text, '''		reg_ecx = (MEM_TotalPages()*MEM_PAGESIZE)-1;			// highest known physical memory address
''', '''		reg_ecx = (MEM_TotalPages()*MEM_PAGESIZE)-1;			// highest known physical memory address
		if (DBP_Neo98Active() && DBP_Neo98State()->xms_kb!=~0u)
		{
			// NEO98: the sizes of 32 bits and the highest address after the PIF's XMS.
			const Bitu left=XMS_Neo98Left();
			Bitu total=MEM_FreeTotal()*4, largest=MEM_FreeLargest()*4;
			if (total>left) total=left;
			if (largest>left) largest=left;
			reg_eax=(Bit32u)largest; reg_edx=(Bit32u)total;
			reg_ecx=0x10ffff + DBP_Neo98State()->xms_kb * 1024;
		}
''')
    return replace_once(text, '#include "dosbox.h"\n', '#include "dosbox.h"\n#include "neo98_dbp.h" // NEO98\n')


PATCHES = {
    'include/config.h': patch_config,
    'src/cpu/core_normal/prefix_0f.h': lambda text: patch_cmov_normal(text, 16),
    'src/cpu/core_normal/prefix_66_0f.h': lambda text: patch_cmov_normal(text, 32),
    'src/fpu/fpu.cpp': patch_fpu,
    'src/cpu/core_dynrec/dyn_fpu.h': patch_dyn_fpu,
    'src/cpu/core_dynrec/decoder_opcodes.h': patch_dyn_opcodes,
    'include/cpu.h': patch_cpu_type('cpu_h'),
    'src/cpu/cpu.cpp': chain(patch_cpu_type('cpu_cpp'), patch_exception_trace, patch_int_type),
    'src/cpu/paging.cpp': chain(patch_cpu_type('paging'), patch_paging_busy),
    'src/cpu/callback.cpp': patch_callback_busy,
    'src/dosbox.cpp': patch_cpu_type('dosbox'),
    'core_options.h': patch_cpu_type('options'),
    'src/hardware/voodoo.cpp': patch_voodoo,
    'src/cpu/dyn_cache.h': patch_dyn_cache,
    'src/cpu/core_dynrec/decoder.h': chain(patch_decoder, patch_dyn_decoder_cmov),
    'src/cpu/core_dynrec/risc_armv8le.h': patch_armv8,
    'dosbox_pure_libretro.cpp': patch_libretro,
    'src/shell/shell.cpp': patch_shell,
    'src/shell/shell_cmds.cpp': patch_shell_cmds,
    'src/dos/dos_execute.cpp': chain(patch_execute, patch_execute_memory),
    'src/dos/dos_memory.cpp': patch_conventional,
    'src/ints/xms.cpp': patch_xms_limit,
    'src/ints/int10.cpp': patch_int10,
    'src/dos/drives.cpp': patch_drives,
    'src/dos/dos_mscdex.cpp': patch_mscdex,
    'src/dos/cdrom_image.cpp': patch_cdrom_image,
    'src/dos/drive_cache.cpp': patch_cache,
    'src/dbp_serialize.cpp': patch_serialize,
}


def patch_mouse(text):
    # A Voodoo game keeps VGA in text mode but sets its own INT33 range.
    # Respect that range independent of which CPU mode dispatches the event.
    text = replace_once(text, 'Bit16s min_x,max_x,min_y,max_y;',
                        'Bit16s min_x,max_x,min_y,max_y;\n\tbool neo98_absolute_range;')
    text = replace_once(text, 'CurMode && CurMode->type == M_TEXT && AllowINT33RMAccess()',
                        'CurMode && CurMode->type == M_TEXT && !mouse.neo98_absolute_range')
    text = replace_once(text, 'x*real_readw(BIOSMEM_SEG,BIOSMEM_NB_COLS)*8',
                        'x*phys_readw(PhysMake(BIOSMEM_SEG,BIOSMEM_NB_COLS))*8')
    text = replace_once(text, 'y*(IS_EGAVGA_ARCH?(real_readb(BIOSMEM_SEG,BIOSMEM_NB_ROWS)+1):25)*8',
                        'y*(IS_EGAVGA_ARCH?(phys_readb(PhysMake(BIOSMEM_SEG,BIOSMEM_NB_ROWS))+1):25)*8')
    # A range from 0 to N has N + 1 places, and the last one belongs to the
    # last piece of the screen: 639 was never reached, and half the pointer's
    # way it stood one pixel too far left. In text mode a program may end its
    # range at the first pixel of the last cell (Borland C++: 632), and that
    # cell was never reached; the range counts up to the end of the cell.
    text = replace_once(text, 'mouse.x = x*mouse.max_x;\n\t\t\t\tmouse.y = y*mouse.max_y;',
                        '''const int neo98_cell = CurMode && CurMode->type == M_TEXT ? 7 : 0; // NEO98
				mouse.x = x*((mouse.max_x | neo98_cell) + 1);
				mouse.y = y*((mouse.max_y | neo98_cell) + 1);''')
    # 0014h called in real mode while a DPMI client's handler is set answers
    # the client's selector and offset, not the host's entry (neo98_dpmi.inc).
    text = replace_once(text, '''			// Return old values
			reg_cx = oldMask;''', '''			// Return old values
			DBP_Neo98MouseOwner(oldSeg, oldOfs); // NEO98
			reg_cx = oldMask;''')
    text = replace_once(text, 'static struct {', 'bool DBP_Neo98MouseOwner(Bit16u &segment, Bit16u &offset); // NEO98: neo98_dpmi.inc\nvoid DBP_Neo98MouseSteps(); // NEO98\nstatic struct {')
    # A program that reads the motion counters moves a pointer of its own
    # (Arachne): the window holds the mouse for it (DBP_Neo98.mouse_steps).
    text = replace_once(text, '''	case 0x0b:	/* Read Motion Data */
''', '''	case 0x0b:	/* Read Motion Data */
		DBP_Neo98MouseSteps(); // NEO98
''')
    text = replace_once(text, 'mouse.mode = mode;',
                        'mouse.mode = mode;\n\tmouse.neo98_absolute_range = false;')
    # The alternate event handlers of 0018h and 0019h, as the driver of a DOS
    # box of Windows 98 keeps them (tools/dos_dpmi_api_fixture.asm, R): one
    # for Shift (20h), one for Ctrl (40h), one for Alt (80h), a later one of
    # the same key in its place (22h after 24h, 30h after 22h, 84h after
    # 81h); a mask without one of them or with all three (E1h) fails (AX
    # FFFFh); 0019h finds the handler of the key in CX (BX:DX, CX its mask:
    # 24h found 22h) or answers AX FFFFh and zeros; a reset keeps them. An
    # event with that key down calls its handler where its mask takes the
    # event. No handler is set at the start (0014h answered 0000:0000, where
    # DOSBox's driver had 6362:0000).
    text = replace_once(text, '\tBit16u sub_mask;\n', '\tBit16u sub_mask;\n\tBit16u neo98_alt_mask[8], neo98_alt_seg[8], neo98_alt_ofs[8]; // NEO98\n')
    text = replace_once(text, 'mouse.sub_seg=0x6362;	// magic value', 'mouse.sub_seg=0; // NEO98: none, as Windows 98 answers')
    # The driver of a DOS box of Windows 98 says version 8.30 (0024h BX 0830h).
    text = replace_once(text, 'reg_bx=0x805;	//Version 8.05 woohoo', 'reg_bx=0x830; // NEO98: 8.30, as Windows 98\'s')
    text = replace_once(text, '''	case 0x31: /* Get Current Minimum/Maximum virtual coordinates */''', '''	case 0x18: /* NEO98: Set alternate event handler */
		{
			const unsigned keys = (reg_cx >> 5) & 7;
			if (keys != 1 && keys != 2 && keys != 4) { reg_ax = 0xffff; break; }
		}
		mouse.neo98_alt_mask[(reg_cx >> 5) & 7] = reg_cx;
		mouse.neo98_alt_seg[(reg_cx >> 5) & 7] = SegValue(es);
		mouse.neo98_alt_ofs[(reg_cx >> 5) & 7] = reg_dx;
		Mouse_Used();
		break;
	case 0x19: /* NEO98: Get user alternate event handler */
		{
			const unsigned at = (reg_cx >> 5) & 7;
			if ((at != 1 && at != 2 && at != 4) || !mouse.neo98_alt_mask[at]) { reg_ax = 0xffff; reg_bx = reg_cx = reg_dx = 0; break; }
			reg_cx = mouse.neo98_alt_mask[at];
			reg_bx = mouse.neo98_alt_seg[at];
			reg_dx = mouse.neo98_alt_ofs[at];
		}
		break;
	case 0x31: /* Get Current Minimum/Maximum virtual coordinates */''')
    text = replace_once(text, '''		if ((mouse.sub_mask & mouse.event_queue[mouse.events].type) && AllowINT33RMAccess()) {''', '''		// NEO98: with Shift, Ctrl or Alt down the handler of that combination.
		Bit16u neo98_mask = mouse.sub_mask, neo98_seg = mouse.sub_seg, neo98_ofs = mouse.sub_ofs;
		{
			const Bit8u keys = mem_readb(0x417);
			const unsigned at = ((keys & 3) ? 1 : 0) | ((keys & 4) ? 2 : 0) | ((keys & 8) ? 4 : 0);
			if (at && (mouse.neo98_alt_mask[at] & mouse.event_queue[mouse.events].type & 0x1f))
			{
				neo98_mask = mouse.neo98_alt_mask[at];
				neo98_seg = mouse.neo98_alt_seg[at];
				neo98_ofs = mouse.neo98_alt_ofs[at];
			}
		}
		if ((neo98_mask & mouse.event_queue[mouse.events].type) && AllowINT33RMAccess()) {''')
    text = replace_once(text, '''			CPU_Push16(mouse.sub_seg);
			CPU_Push16(mouse.sub_ofs);''', '''			CPU_Push16(neo98_seg);
			CPU_Push16(neo98_ofs);''')
    for axis in ('x', 'y'):
        text = replace_once(text, 'mouse.min_%s=min;' % axis,
                            'mouse.neo98_absolute_range = true;\n\t\t\tmouse.min_%s=min;' % axis)
    return text


PATCHES['src/ints/mouse.cpp'] = patch_mouse


def patch_timer(text):
    """Timer 0's counter goes round together with its interrupt. The counter
    is worked out from the time, the interrupt is an event; the dynamic core
    takes a block's cycles at its start, so a read of the counter inside a
    block can find the period over while the event still waits for the end of
    the block. A program that keeps the time by its interrupts plus the
    counter (DJGPP's uclock, games with a fast timer) then sees it go back by
    a whole period, and a wait for the retrace that is timed that way ends at
    once. A latch that finds the period over raises the interrupt there and
    puts the next one where the period ends."""
    text = replace_once(text, '''static void counter_latch(Bitu counter) {
	/* Fill the read_latch of the selected counter with current count */
	PIT_Block * p=&pit[counter];
	p->go_read_latch=false;
''', '''// NEO98: timer 0's period over at a latch, its event not yet run (patch_timer).
static void neo98_pit0_due(void) {
	if ((pit[0].mode != 2 && pit[0].mode != 3) || pit[0].new_mode) return;
	if (PIC_FullIndex() - pit[0].start < pit[0].delay) return;
	PIC_RemoveEvents(PIT0_Event);
	do {
		PIC_ActivateIRQ(0);
		pit[0].start += pit[0].delay;
		if (GCC_UNLIKELY(pit[0].update_count)) {
			pit[0].delay=(1000.0f/((float)PIT_TICK_RATE/(float)pit[0].cntr));
			pit[0].update_count=false;
		}
	} while (PIC_FullIndex() - pit[0].start >= pit[0].delay);
	PIC_AddEvent(PIT0_Event, (float)(pit[0].start + pit[0].delay - PIC_FullIndex()));
}

static void counter_latch(Bitu counter) {
	/* Fill the read_latch of the selected counter with current count */
	PIT_Block * p=&pit[counter];
	p->go_read_latch=false;
	if (counter == 0) neo98_pit0_due(); // NEO98
''')
    return text


PATCHES['src/hardware/timer.cpp'] = patch_timer


def patch_dynrec_irq_basic(text):
    """The dynamic recompiler of the hosts other than x86 (Apple silicon) let
    an interrupt that came while interrupts were off wait after STI or a POPF
    that turned them on again, until the block chain ran out of cycles: a
    millisecond and more. The recompiler of x86 hosts and the interpreter take
    it at the next instruction. A program that turns interrupts off for a
    moment, as one reading the timer's counter does, got its timer interrupt
    late (music by the timer stumbled) and saw its time go back by a period.
    The block now leaves after STI and such a POPF when an interrupt waits, as
    dyn_check_irqrequest of core_dyn_x86 does."""
    text = replace_once(text, 'enum save_info_type {db_exception, cycle_check, string_break, trap};',
                        'enum save_info_type {db_exception, cycle_check, string_break, trap, irq_request}; // NEO98: irq_request')
    text = replace_once(text, '''				dyn_return(BR_Trap);
				break;
		}
	}
	used_save_info_dynrec=0;''', '''				dyn_return(BR_Trap);
				break;
			case irq_request: // NEO98: an interrupt waits after STI or POPF (patch_dynrec_irq_basic)
				decode.cycles=save_info_dynrec[sct].cycles;
				dyn_reduce_cycles();
				gen_add_direct_word(&reg_eip,save_info_dynrec[sct].eip_change,decode.big_op);
				dyn_return(BR_Cycles);
				break;
		}
	}
	used_save_info_dynrec=0;''')
    return replace_once(text, '''bool DRC_CALL_CONV mem_readb_checked_drc(PhysPt address) DRC_FC;''', '''// NEO98: leave the block when an interrupt waits (patch_dynrec_irq_basic)
static void dyn_check_irqrequest(void) {
	gen_mov_word_to_reg(FC_OP1,(void*)&PIC_IRQCheck,true);
	save_info_dynrec[used_save_info_dynrec].branch_pos=gen_create_branch_long_nonzero(FC_OP1,true);
	if (!decode.cycles) decode.cycles++;
	save_info_dynrec[used_save_info_dynrec].cycles=decode.cycles;
	save_info_dynrec[used_save_info_dynrec].eip_change=decode.code-decode.code_start;
	if (!cpu.code.big) save_info_dynrec[used_save_info_dynrec].eip_change&=0xffff;
	save_info_dynrec[used_save_info_dynrec].type=irq_request;
	used_save_info_dynrec++;
}

bool DRC_CALL_CONV mem_readb_checked_drc(PhysPt address) DRC_FC;''')


def patch_dynrec_irq_decoder(text):
    """STI and POPF check for a waiting interrupt (patch_dynrec_irq_basic)."""
    text = replace_once(text, '''			gen_call_function_I((void *)&CPU_POPF,decode.big_op);
			dyn_check_exception(FC_RETOP);
			dyn_check_trapflag();
''', '''			gen_call_function_I((void *)&CPU_POPF,decode.big_op);
			dyn_check_exception(FC_RETOP);
			dyn_check_trapflag();
			dyn_check_irqrequest(); // NEO98
''')
    return replace_once(text, '''			gen_call_function_raw((void *)&CPU_STI);
			dyn_check_exception(FC_RETOP);
''', '''			gen_call_function_raw((void *)&CPU_STI);
			dyn_check_exception(FC_RETOP);
			dyn_check_irqrequest(); // NEO98
''')


PATCHES['src/cpu/core_dynrec/decoder_basic.h'] = patch_dynrec_irq_basic
PATCHES['src/cpu/core_dynrec/decoder.h'] = chain(PATCHES['src/cpu/core_dynrec/decoder.h'], patch_dynrec_irq_decoder)


def patch_serial(text):
    """A 16550 whose line is the host's (tools/dosbox_pure_serial.inc) for
    every port the host is attached to, whatever the core's own setting for
    it says, and a notice to it on every register write: that is when the
    machine takes the port. """
    text = replace_once(text, '#include "nullmodem.h"\n', '#include "nullmodem.h"\n#include "neo98_serial.inc" // NEO98\n')
    text = replace_once(text, """	if(serialports[i]==0) return;
	
#if SERIAL_DEBUG
		const char* const dbgtext[]={"THR","IER","FCR",""", """	if(serialports[i]==0) return;
	DBP_Neo98SerialTouched(i); // NEO98
	
#if SERIAL_DEBUG
		const char* const dbgtext[]={"THR","IER","FCR",""")
    return replace_once(text, """			if (type=="dummy") {
				serialports[i] = new CSerialDummy (i, &cmd);""", """			Neo98DbpState* neo98 = DBP_Neo98State(); // NEO98
			if (neo98->serial_attached && neo98->serial_attached(neo98->serial_owner, (unsigned)i)) {
				serialports[i] = new CSerialNeo98 (i, &cmd);
			}
			else if (type=="dummy") {
				serialports[i] = new CSerialDummy (i, &cmd);""")


PATCHES['src/hardware/serialport/serialport.cpp'] = patch_serial


def patch_bios_names(text):
    """The identification of the system BIOS a DOS program reads
    and (MSD, a game's setup): the machine is the port's, as its
    devices are on the Windows side (src/neo98_hardware.h). The
    words "IBM COMPATIBLE" stay; programs look for them."""
    text = replace_once(text, '"IBM COMPATIBLE 486 BIOS COPYRIGHT The DOSBox Team."',
                        '"IBM COMPATIBLE 486 BIOS COPYRIGHT NEO98." /* NEO98 */')
    return replace_once(text, '"DOSBox FakeBIOS v1.0"', '"NEO98 BIOS v1.0" /* NEO98 */')


def patch_vesa_names(text):
    """The vendor, product and revision VBE function 4F00h reports. The OEM
    string stays: it names the chip the core is (S3 Trio64), and programs
    choose their driver by it."""
    text = replace_once(text, 'string_vendorname[]="DOSBox Development Team"', 'string_vendorname[]="NEO98" /* NEO98 */')
    text = replace_once(text, 'string_productname[]="DOSBox - The DOS Emulator"',
                        'string_productname[]="NEO98 Display Adapter" /* NEO98 */')
    return replace_once(text, 'string_productrev[]="DOSBox " VERSION', 'string_productrev[]="NEO98 1.0" /* NEO98 */')


PATCHES['src/ints/bios.cpp'] = patch_bios_names
PATCHES['src/ints/int10_vesa.cpp'] = patch_vesa_names


# Native continuation fields live in the versioned NEO98 provider head,
# never in DBPSerialize_All's core archive. Preserve the previous archive
# identity for this explicitly compatible extension; the build identity
# still includes all patched code and the new helpers.
# The two display-name-only patches introduced by the hardware work also
# leave the legacy archive untouched. Keep those names out of its schema
# identity when this branch is integrated with that work.
ARCHIVE_PATCHES = dict(PATCHES)
EXTRA['neo98_resume.h'] = ROOT / 'tools/dosbox_pure_resume.h'
EXTRA['neo98_resume.inc'] = ROOT / 'tools/dosbox_pure_resume.inc'
INCLUDED_BY['neo98_resume.inc'] = 'src/cpu/callback.cpp'
EXTRA['neo98_dynrec_unwind.h'] = ROOT / ('tools/dosbox_pure_dynrec_unwind_linux.h'
                                         if sys.platform.startswith('linux') and platform.machine().lower() in ('aarch64', 'arm64')
                                         else 'tools/dosbox_pure_dynrec_unwind.h')
INCLUDED_BY['neo98_dynrec_unwind.h'] = 'src/cpu/core_dynrec.cpp'
EXPORTS += ['_DBP_Neo98ResumeSize', '_DBP_Neo98ResumeSave', '_DBP_Neo98ResumeLoad', '_DBP_Neo98ResumeLegacySafe']


def patch_callback_resume(text):
    text = replace_once(text, '#include "callback.h"\n', '#include "callback.h"\n#include "neo98_resume.h"\n')
    # Each native callback restores its own return address after its guest
    # routine returns. Those addresses must belong to the saved call chain.
    for function, tag in (('CALLBACK_Idle', '0x300'), ('CALLBACK_RunRealFar', '0x200'), ('CALLBACK_RunRealInt', '0x100 + intnum')):
        start = text.index('void ' + function + '(')
        end = text.index('\n}', start)
        part = text[start:end]
        anchor = 'Bit32u oldeip=reg_eip;' if function == 'CALLBACK_Idle' else 'Bit16u oldcs=SegValue(cs);'
        fields = 'auto cs = oldcs; auto ip = oldeip; '
        if function == 'CALLBACK_Idle':
            fields += 'auto flags = oldIF; ar << cs << ip << flags; if (apply && !ar.had_error) oldIF = flags; '
        else:
            fields += 'ar << cs << ip; '
        fields += 'if (apply && !ar.had_error) { oldcs = cs; oldeip = ip; }'
        part = replace_once(part, anchor, anchor + '\n\tNeo98ResumeFrame neo98_frame(' + tag + ', [&](DBPArchive& ar, bool apply) { ' + fields + ' });')
        text = text[:start] + part + text[end:]
    text = text.replace('neo98_nested_runs++;\n\tDOSBOX_RunMachine();\n\tneo98_nested_runs--;',
                        'Neo98NestedRun neo98_run(neo98_nested_runs);\n\tDOSBOX_RunMachine();')
    return text + '\n#include "neo98_resume.inc"\n'


def patch_shutdown_resume(text):
    text = replace_once(text, '#include "shell.h"\n', '#include "shell.h"\n#include "neo98_resume.h"\n')
    text = replace_once(text, '\tlooprecursion++;\n', '\tNeo98ScopeCount<Bit32u> neo98_depth(looprecursion);\n')
    text = replace_once(text, '\tif (--looprecursion == 0)\n', '\tif (looprecursion == 1)\n')
    text = replace_once(text, '\t} while (!ret);\n\tPAGE_FAULT_CATCH', '''\t} while (!ret);
\t// A forced stop did not complete pending guest callbacks or faults.
\t// Unwind their native callers instead of running their remaining work.
\tif (loop == DBP_ShutdownCPU::Loop && first_shell && first_shell->exit)
\t\tthrow Neo98DosShutdown();
\tPAGE_FAULT_CATCH''')
    return text + '''
void DOSBOX_NEO98_Shutdown()
{
#ifdef C_DBP_PAGE_FAULT_QUEUE_WIPE
    DBP_FreePageFaultWipe();
    DOSBOX_IsWipingPageFaultQueue = false;
#endif
}
'''


def patch_shell_shutdown(text):
    text = replace_once(text, '#include "shell.h"\n', '#include "shell.h"\n#include "neo98_resume.h"\n')
    return replace_once(text, '\tfirst_shell->Run();\n\tdelete first_shell;',
                        '\ttry { first_shell->Run(); }\n\tcatch (const Neo98DosShutdown&) { PAGING_NEO98_Shutdown(); DOSBOX_NEO98_Shutdown(); }\n\tdelete first_shell;')


def patch_paging_shutdown(text):
    return text + '''
// The guest is stopped and all native fault callers have unwound.
void PAGING_NEO98_Shutdown()
{
    pf_queue.used = 0;
    paging_prevent_exception_jump = false;
}
'''


def patch_dynrec_shutdown(text):
    # The FDE is valid for this reviewed emitter ABI only. A new register
    # allocation or prologue must be reviewed with its unwind description.
    architecture = PATCHES['src/cpu/core_dynrec/risc_armv8le.h'](
        (SOURCE / 'src/cpu/core_dynrec/risc_armv8le.h').read_text())
    for required in ('#define FC_ADDR HOST_r19', '#define FC_REGS_ADDR HOST_r20',
                     '#define FC_SEGS_ADDR HOST_r21', '#define readdata_addr HOST_r22',
                     'cache_addd( 0xa9bd7bfd )', 'cache_addd( 0x910003fd )',
                     'STP64_IMM(FC_ADDR, FC_REGS_ADDR, HOST_sp, 16)',
                     'STP64_IMM(FC_SEGS_ADDR, readdata_addr, HOST_sp, 32)',
                     'LDP64_IMM(FC_ADDR, FC_REGS_ADDR, HOST_sp, 16)',
                     'LDP64_IMM(FC_SEGS_ADDR, readdata_addr, HOST_sp, 32)',
                     'cache_addd( 0xa8c37bfd )'):
        assert required in architecture, 'ARM64 dynrec unwind ABI changed: ' + required
    start = architecture.index('static void gen_run_code(void)')
    end = architecture.index('#ifdef DRC_FLAGS_INVALIDATION', start)
    assert hashlib.sha256(architecture[start:end].encode()).hexdigest() == \
        '69733f87a3ec3cac32ea4ce6872cb31c78151264e3f2ee78f23ae427a4a642f0', \
        'ARM64 dynrec unwind ABI changed: complete entry/return emitters'
    text = replace_once(text, '#include "dyn_cache.h"',
                        '#include "dyn_cache.h"\n#include "neo98_dynrec_unwind.h"\nstatic Neo98DynrecUnwind neo98_dynrec_unwind;')
    text = replace_once(text, 'else if (!enable_cache && cache_initialized) cache_close();',
                        'else if (!enable_cache && cache_initialized) { neo98_dynrec_unwind.Reset(); cache_close(); }')
    return replace_once(text,
        '\n}\n\n//void CPU_Core_Dynrec_Cache_Close',
        '\n\tif (cache_initialized) neo98_dynrec_unwind.Set(cache_code, CACHE_TOTAL + CACHE_MAXSIZE);\n}\n\n//void CPU_Core_Dynrec_Cache_Close')


def patch_console_resume(text):
    text = replace_once(text, '#include "dos_inc.h"\n', '#include "dos_inc.h"\n#include "neo98_resume.h"\n')
    # Ctrl+C ends a line that is read (DBP_Neo98CtrlC).
    text = replace_once(text, '''		default:
			data[count++]=reg_al;
			break;
		}
		if(dos.echo)''', '''		default:
			data[count++]=reg_al;
			if (reg_al == 3 && *size > 1) { *size=count; reg_ax=oldax; return true; } // NEO98
			break;
		}
		if(dos.echo)''')
    return replace_once(text, '\tBit16u count=0;\n\tINT10_SetCurMode();\n', '''\tBit16u count=0;
    INT10_SetCurMode();
    const Bit16u neo98_capacity = *size;
    Neo98ResumeFrame neo98_frame(0x400, [&](DBPArchive& ar, bool apply) {
        Bit16u ax = oldax, consumed = count, request = *size;
        Bit8u cache = readcache;
        ar << ax << consumed << cache << request;
        if (consumed > request) { ar.had_error = DBPArchive::ERR_LAYOUT; return; }
        if (request > neo98_capacity) { ar.had_error = DBPArchive::ERR_GAMENOTRUNNING; return; }
        std::vector<Bit8u> prefix(consumed);
        if (ar.mode != DBPArchive::MODE_LOAD && consumed) memcpy(prefix.data(), data, consumed);
        if (consumed) ar.SerializeBytes(prefix.data(), consumed);
        if (apply && !ar.had_error) {
            oldax = ax; count = consumed; readcache = cache; *size = request;
            if (consumed) memcpy(data, prefix.data(), consumed);
        }
    });
''')


def patch_dos_resume(text):
    text = replace_once(text, '#include "dosbox.h"\n', '#include "dosbox.h"\n#include "neo98_resume.h"\n')
    # The long file names of a DOS box of Windows 98 (neo98_files.inc).
    text = replace_once(text, '''	case 0x71:					/* Unknown probably 4dos detection */
''', '''	case 0x71:					/* Unknown probably 4dos detection */
		if (DBP_Neo98Lfn()) break; // NEO98: long file names
''')
    text = replace_once(text, '#include "neo98_resume.h"\n', '#include "neo98_resume.h"\nbool DBP_Neo98Lfn(); // NEO98: neo98_files.inc\n'
                        'bool DBP_Neo98Dos21(); void DBP_Neo98Dos21After(); // NEO98: neo98_files.inc\n')
    # DOS's own answers as a DOS box of Windows 98 gives them (neo98_files.inc).
    text = replace_once(text, '''	static Bitu time_start = 0; //For emulating temporary time changes.

	switch (reg_ah) {''', '''	static Bitu time_start = 0; //For emulating temporary time changes.

	if (DBP_Neo98Dos21()) return CBRET_NONE; // NEO98: answers of Windows 98's DOS
	switch (reg_ah) {''')
    text = replace_once(text, '''		reg_al=0x00; /* default value */
		break;
	};
	return CBRET_NONE;
}''', '''		reg_al=0x00; /* default value */
		break;
	};
	DBP_Neo98Dos21After(); // NEO98
	return CBRET_NONE;
}''')
    text = replace_once(text, '\t\t\tBit8u read=0;Bit8u c;Bit16u n=1;\n', '''\t\t\tBit8u read=0;Bit8u c=0;Bit16u n=1;
            Neo98ResumeFrame neo98_frame(0x500, [&](DBPArchive& ar, bool apply) {
                auto address = data; auto room = free; auto used = read; auto character = c; auto amount = n;
                ar << address << room << used << character << amount;
                if (used > room || amount > 1) ar.had_error = DBPArchive::ERR_LAYOUT;
                if (apply && !ar.had_error) { data = address; free = room; read = used; c = character; n = amount; }
            });
''')
    # A Close of the window at COMMAND.COM's prompt ends its line, empty
    # (dosbox_pure_paste.inc, DBP_Neo98CloseLine).
    text = replace_once(text, '''			for(;!DBP_IsShuttingDown();) { // DBP: Added exit check to support shutdown/restart
				DOS_ReadFile(STDIN,&c,&n);
''', '''			DBP_Neo98LineInput(true); // NEO98
			for(;!DBP_IsShuttingDown();) { // DBP: Added exit check to support shutdown/restart
				DOS_ReadFile(STDIN,&c,&n);
				if (c == 13 && DBP_Neo98CloseLine()) read = 0; // NEO98: the line of a Close, empty
				if (c == 3 && DBP_Neo98ConsoleHandle(STDIN) && DBP_Neo98CtrlC()) { DBP_Neo98LineInput(false); return CBRET_NONE; } // NEO98
''')
    text = replace_once(text, '''			mem_writeb(data+1,read);
''', '''			DBP_Neo98LineInput(false); // NEO98
			mem_writeb(data+1,read);
''')
    # The character functions 01h and 08h read is Ctrl+C.
    text = replace_once(text, '''			DOS_ReadFile(STDIN,&c,&n);
			reg_al=c;
			dos.echo=false;
''', '''			DOS_ReadFile(STDIN,&c,&n);
			dos.echo=false;
			if (c == 3 && DBP_Neo98ConsoleHandle(STDIN) && DBP_Neo98CtrlC()) return CBRET_NONE; // NEO98
			reg_al=c;
''')
    text = replace_once(text, '''	case 0x08:		/* Direct Character Input, without echo (checks for breaks officially :)*/
		{
				Bit8u c;Bit16u n=1;
				DOS_ReadFile (STDIN,&c,&n);
''', '''	case 0x08:		/* Direct Character Input, without echo (checks for breaks officially :)*/
		{
				Bit8u c=0;Bit16u n=1;
				DOS_ReadFile (STDIN,&c,&n);
				if (c == 3 && DBP_Neo98ConsoleHandle(STDIN) && DBP_Neo98CtrlC()) return CBRET_NONE; // NEO98
''')
    text = replace_once(text, '''			if (DOS_ReadFile(reg_bx,dos_copybuf,&toread)) {
''', '''			if (DOS_ReadFile(reg_bx,dos_copybuf,&toread)) {
				if (toread && dos_copybuf[toread-1] == 3 && DBP_Neo98ConsoleHandle(reg_bx) && DBP_Neo98CtrlC()) { dos.echo=false; return CBRET_NONE; } // NEO98
''')
    text = replace_once(text, 'bool DBP_Neo98Dos21(); void DBP_Neo98Dos21After(); // NEO98: neo98_files.inc\n',
                        'bool DBP_Neo98Dos21(); void DBP_Neo98Dos21After(); // NEO98: neo98_files.inc\n'
                        'void DBP_Neo98LineInput(bool); bool DBP_Neo98CloseLine(); // NEO98: neo98_paste.inc\n'
                        'bool DBP_Neo98CtrlC(); bool DBP_Neo98ConsoleHandle(Bit16u); // NEO98: neo98_files.inc\n')
    return replace_once(text, '\t\t\tBit16u toread=DOS_GetAmount();\n', '''\t\t\tBit16u toread=DOS_GetAmount();
            Neo98ResumeFrame neo98_frame(0x600, [&](DBPArchive& ar, bool apply) {
                auto amount = toread; ar << amount; if (apply && !ar.had_error) toread = amount;
            });
''')


def patch_vesa_resume(text):
    text = replace_once(text, '#include "dosbox.h"\n', '#include "dosbox.h"\n#include "neo98_resume.h"\n')
    text = replace_once(text, 'Bit8u VESA_SetPalette(PhysPt data,Bitu index,Bitu count,bool wait) {', '''Bit8u VESA_SetPalette(PhysPt data,Bitu index,Bitu count,bool wait) {
    Neo98ResumeFrame neo98_frame(0x700, [&](DBPArchive& ar, bool apply) {
        auto address = data; auto first = index; auto amount = count;
        ar << address << first << amount;
        if (first > 255 || amount > 256 - first) ar.had_error = DBPArchive::ERR_LAYOUT;
        if (apply && !ar.had_error) { data = address; index = first; count = amount; }
    });
''')
    return replace_once(text, 'Bit8u VESA_SetDisplayStart(Bit16u x,Bit16u y,bool wait) {', '''Bit8u VESA_SetDisplayStart(Bit16u x,Bit16u y,bool wait) {
    // The only work after waiting for retrace is returning VESA_SUCCESS.
    Neo98ResumeFrame neo98_frame(0x701, [](DBPArchive&, bool) {});
''')


def patch_bios_resume(text):
    text = replace_once(text, '#include "dosbox.h"\n', '#include "dosbox.h"\n#include "neo98_resume.h"\n')
    return replace_once(text, '\t\t\tdouble timeout=PIC_FullIndex()+((double)count/1000.0)+1.0;\n', '''\t\t\tdouble timeout=PIC_FullIndex()+((double)count/1000.0)+1.0;
            Neo98ResumeFrame neo98_frame(0x800, [&](DBPArchive& ar, bool apply) {
                auto deadline = timeout; ar << deadline;
                if (!(deadline >= 0 && deadline < 1e15)) ar.had_error = DBPArchive::ERR_LAYOUT;
                if (apply && !ar.had_error) timeout = deadline;
            });
''')


def patch_resume_busy(text):
    text = replace_once(text, '#include "neo98_dbp.h" // NEO98\n', '#include "neo98_dbp.h" // NEO98\n#include "neo98_resume.h"\n')
    return replace_once(text, 'PAGING_NEO98_InFault() ? 1 : 0;', '(PAGING_NEO98_InFault() || !Neo98ResumeSafe()) ? 1 : 0;')


def patch_paste_keyboard(text):
    # Pause with Ctrl held is another key, Break: E0 46, and its release at once.
    text = replace_once(text, '\tcase KBD_pause:\n', '''\tcase KBD_pause:
		if ((keyb.down[KBD_leftctrl>>3] & (1<<(KBD_leftctrl&7))) || (keyb.down[KBD_rightctrl>>3] & (1<<(KBD_rightctrl&7)))) { // NEO98
			if (pressed) { KEYBOARD_AddBuffer(0xe0); KEYBOARD_AddBuffer(0x46); KEYBOARD_AddBuffer(0xe0); KEYBOARD_AddBuffer(0xc6); }
			return;
		}
''')
    return text + '\nunsigned KEYBOARD_Neo98Free() { return KEYBUFSIZE - keyb.used; }\nbool KEYBOARD_Neo98Empty() { return keyb.used == 0; }\n'


def patch_paste_bios(text):
    return text + """
// `frame`: asked by the host between two frames, not by the machine itself.
// That is an inspection of the memory, as the text screen's: it goes past the
// TLB and the page tables of a program with paging, whose page fault nobody
// could handle there.
static INLINE Bit8u BIOS_Neo98Byte(PhysPt at, bool frame) { return frame ? phys_readb(at) : mem_readb(at); }
static INLINE Bit16u BIOS_Neo98Word(PhysPt at, bool frame) { return frame ? phys_readw(at) : mem_readw(at); }
unsigned BIOS_Neo98PasteRoom(bool frame)
{
    // Pause (Ctrl+NumLock) drops the keys BIOS_AddKeyToBuffer gets.
    if (BIOS_Neo98Byte(BIOS_KEYBOARD_FLAGS2, frame) & 8) return 0;
    const unsigned start = machine == MCH_PCJR ? 0x1e : BIOS_Neo98Word(BIOS_KEYBOARD_BUFFER_START, frame);
    const unsigned end = machine == MCH_PCJR ? 0x3e : BIOS_Neo98Word(BIOS_KEYBOARD_BUFFER_END, frame);
    const unsigned head = BIOS_Neo98Word(BIOS_KEYBOARD_BUFFER_HEAD, frame), tail = BIOS_Neo98Word(BIOS_KEYBOARD_BUFFER_TAIL, frame);
    if (end <= start || head < start || head >= end || tail < start || tail >= end) return 0;
    return ((head + end - start - tail - 2) % (end - start)) / 2;
}
// A key of the text, for which BIOS_Neo98PasteRoom found room.
bool BIOS_Neo98AddKey(Bit16u code, bool frame)
{
    if (!frame) return BIOS_AddKeyToBuffer(code);
    const Bit16u start = machine == MCH_PCJR ? 0x1e : phys_readw(BIOS_KEYBOARD_BUFFER_START);
    const Bit16u end = machine == MCH_PCJR ? 0x3e : phys_readw(BIOS_KEYBOARD_BUFFER_END), tail = phys_readw(BIOS_KEYBOARD_BUFFER_TAIL);
    phys_writew(0x400 + tail, code);
    phys_writew(BIOS_KEYBOARD_BUFFER_TAIL, tail + 2 >= end ? start : (Bit16u)(tail + 2));
    return true;
}
bool BIOS_Neo98CapsLock() { return (phys_readb(BIOS_KEYBOARD_FLAGS1) & 0x40) != 0; }
bool BIOS_Neo98BufferEmpty(bool frame) { return BIOS_Neo98Word(BIOS_KEYBOARD_BUFFER_HEAD, frame) == BIOS_Neo98Word(BIOS_KEYBOARD_BUFFER_TAIL, frame); }
"""


def patch_paste_int16(text):
    # Fast pasting fills the BIOS buffer whenever a program asks INT 16h for
    # a key, so the text comes at the pace the program reads it, the way
    # Windows' keyboard driver answers INT 16h while it pastes.
    text = patch_paste_bios(text)
    # Break: INT 9 empties the keyboard's buffer, notes the key at 0040:0071
    # and calls INT 1Bh. Where no program has taken that vector, DOS has it,
    # and the next character DOS reads is Ctrl+C (DBP_Neo98Dos21).
    text = replace_once(text, '\tcase 0x46:flags2 |=0x10;break;', '''\tcase 0x46: // NEO98
		if (flags3 &0x02) { if (flags1 &0x04) BIOS_Neo98Break(); break; }
		flags2 |=0x10;break;''')
    text = replace_once(text, '\tcase 0xc6:flags1 ^=0x10;', '\tcase 0xc6:if (flags3 &0x02) break; /* NEO98 */ flags1 ^=0x10;')
    text = replace_once(text, 'static void add_key(Bit16u code) {\n', '''#include "cpu.h"
bool DBP_Neo98Unhandled(Bit8u vector); // NEO98: neo98_files.inc
static void BIOS_Neo98Break(void) {
	mem_writeb(BIOS_KEYBOARD_FLAGS, 0x80);
	mem_writeb(BIOS_KEYBOARD_FLAGS2, mem_readb(BIOS_KEYBOARD_FLAGS2) & 0xf7); // it ends a pause
	const Bit16u start = machine == MCH_PCJR ? 0x1e : mem_readw(BIOS_KEYBOARD_BUFFER_START);
	mem_writew(BIOS_KEYBOARD_BUFFER_HEAD, start);
	mem_writew(BIOS_KEYBOARD_BUFFER_TAIL, start);
	if (DBP_Neo98Unhandled(0x1b)) { BIOS_AddKeyToBuffer(0x2e03); return; }
	BIOS_AddKeyToBuffer(0);
	CPU_SW_Interrupt(0x1b, reg_eip); // it returns behind the callback of INT 9
}

static void add_key(Bit16u code) {
''')
    return replace_once(text, 'static Bitu INT16_Handler(void) {\n\tBit16u temp=0;\n',
                        'void DBP_Neo98PasteAsked();\nstatic Bitu INT16_Handler(void) {\n\tBit16u temp=0;\n'
                        '\tif (reg_ah == 0x00 || reg_ah == 0x01 || reg_ah == 0x10 || reg_ah == 0x11) DBP_Neo98PasteAsked();\n')


def patch_keyboard_layout(text):
    # The code page of the characters is the one COUNTRY= of CONFIG.SYS names
    # (Neo98DbpState::country_page), where the core would take the first page
    # the layout has: 808 for the Russian one, whose machines have 866.
    text = replace_once(text, '#include "dosbox.h"\n', '#include "dosbox.h"\n#include "neo98_dbp.h" // NEO98\nNeo98DbpState* DBP_Neo98State();\n')
    return replace_once(text, '\t\tif (extract_codepage) {\n', '''\t\tif (DBP_Neo98State()->active && DBP_Neo98State()->country_page && // NEO98
			loaded_layout->read_codepage_file("auto", (Bit32s)DBP_Neo98State()->country_page) == KEYB_NOERROR) extract_codepage = false;
		if (extract_codepage) {
''')


PATCHES['src/dos/dos_keyboard_layout.cpp'] = patch_keyboard_layout
PATCHES['src/hardware/keyboard.cpp'] = patch_paste_keyboard
PATCHES['src/ints/bios_keyboard.cpp'] = patch_paste_int16
PATCHES['src/cpu/callback.cpp'] = chain(PATCHES['src/cpu/callback.cpp'], patch_callback_resume)
PATCHES['src/dos/dev_con.h'] = patch_console_resume
PATCHES['src/dos/dos.cpp'] = patch_dos_resume
PATCHES['src/dbp_serialize.cpp'] = chain(PATCHES['src/dbp_serialize.cpp'], patch_resume_busy)
PATCHES['src/ints/int10_vesa.cpp'] = chain(PATCHES['src/ints/int10_vesa.cpp'], patch_vesa_resume)
PATCHES['src/ints/bios.cpp'] = chain(PATCHES['src/ints/bios.cpp'], patch_bios_resume)
PATCHES['src/dosbox.cpp'] = chain(PATCHES['src/dosbox.cpp'], patch_shutdown_resume)
PATCHES['src/shell/shell.cpp'] = chain(PATCHES['src/shell/shell.cpp'], patch_shell_shutdown, patch_shell_environment)
PATCHES['src/misc/messages.cpp'] = patch_messages
PATCHES['src/cpu/paging.cpp'] = chain(PATCHES['src/cpu/paging.cpp'], patch_paging_shutdown)
PATCHES['src/cpu/core_dynrec.cpp'] = patch_dynrec_shutdown

def patch_adc(text):
    text = replace_once(text, 'struct SB_INFO {', 'struct SB_INFO {\n    struct { bool active, paused, autoinit; Bitu left, block, batch; } adc;')
    text = replace_once(text, 'static SB_INFO sb;', 'static SB_INFO sb;\nstatic void DSP_ADC_Stop();')
    text = replace_once(text, 'static void DSP_Reset(void) {', 'static void DSP_Reset(void) {\n\tDSP_ADC_Stop();')
    start=text.index('static void DSP_ADC_CallBack(')
    end=text.index('static void DSP_ChangeRate(',start)
    text=text[:start]+'#include "neo98_adc.inc"\n\n'+text[end:]
    start=text.index('\tcase 0x24:\t/* Singe Cycle 8-Bit DMA ADC */')
    end=text.index('\tcase 0x14:',start)
    text=text[:start]+'\tcase 0x24: /* Single-cycle ADC, count is length minus one. */\n        DSP_ADC_Start(1+sb.dsp.in.data[0]+(sb.dsp.in.data[1]<<8),false);\n        break;\n    case 0x2c: /* Auto-init ADC uses the block size set by 48h. */\n        DSP_SB2_ABOVE;\n        DSP_ADC_Start(sb.dma.autosize ? sb.dma.autosize : 65536,true);\n        break;\n'+text[end:]
    text=replace_once(text, 'DSP_AddData(0x7f);   // fake silent input for Creative parrot','DSP_AddData(DSP_ADC_Direct());')
    text=replace_once(text, '\tcase 0x2c:\n\tcase 0x98:', '\tcase 0x98:')
    text=replace_once(text, '\tcase 0xd0:\t/* Halt 8-bit DMA */', '\tcase 0xd0:\t/* Halt 8-bit DMA */\n        if(sb.adc.active){sb.adc.paused=true;PIC_RemoveEvents(DSP_ADC_Event);break;}')
    text=replace_once(text, '\tcase 0xd4:\t/* Continue DMA 8-bit*/', '\tcase 0xd4:\t/* Continue DMA 8-bit*/\n        if(sb.adc.active){sb.adc.paused=false;DSP_ADC_Schedule();break;}')
    text=replace_once(text, '\t\tsb.dma.autoinit=false;\t\t//Should stop itself', '\t\tsb.dma.autoinit=false;\t\t//Should stop itself\n        sb.adc.autoinit=false;')
    text=replace_once(text, 'DSP_FinishReset, DSP_RaiseIRQEvent);', 'DSP_FinishReset, DSP_RaiseIRQEvent, DSP_ADC_Event);')
    # A DAC command cancels an ADC transfer, as a DSP reset does.
    for name in ('DSP_PrepareDMA_Old', 'DSP_PrepareDMA_New'):
        begin=text.index('static void '+name+'(');brace=text.index('{',begin)
        text=text[:brace+1]+'\n    DSP_ADC_Stop();'+text[brace+1:]
    return text

PATCHES['src/hardware/sblaster.cpp'] = patch_adc


def patch_ems(text):
    """The EMS of a DOS box of Windows 98 (docs/DOS-WINDOW-MEMORY.md): as
    much as the PIF's EMS size (Neo98DbpState::ems_kb, pages of 16 KB), and
    for Auto at most 16 MB free, as Windows 98 with EMM386 answered (1024 KB
    in the PIF: 64 pages in all and free, 60 after 4 were taken; Auto: 1024
    pages free before and after)."""
    text = replace_once(text, '''static Bit16u EMM_GetFreePages(void) {
	Bitu count=MEM_FreeTotal()/4;
''', '''#include "neo98_dbp.h" // NEO98
static Bitu EMM_Neo98Used(void);
// NEO98: the pages the PIF grants, ~0 where nothing limits them.
static Bitu EMM_Neo98Limit(void) {
	if (!DBP_Neo98Active() || DBP_Neo98State()->ems_kb == ~0u) return ~(Bitu)0;
	return DBP_Neo98State()->ems_kb / 16;
}
static Bit16u EMM_GetFreePages(void) {
	Bitu count=MEM_FreeTotal()/4;
	const Bitu limit = EMM_Neo98Limit(), used = EMM_Neo98Used();
	if (limit != ~(Bitu)0) { const Bitu left = limit > used ? limit - used : 0; if (count > left) count = left; }
	else if (DBP_Neo98Active() && count > 0x400) count = 0x400; // Auto: at most 16 MB free
''')
    text = replace_once(text, '''static bool INLINE ValidHandle(Bit16u handle) {''', '''static Bitu EMM_Neo98Used(void) {
	Bitu used = 0;
	for (Bitu i = 1; i < EMM_MAX_HANDLES; i++) if (emm_handles[i].pages != NULL_HANDLE) used += emm_handles[i].pages;
	return used;
}
// NEO98: the pages in all, the PIF's size where it sets one.
static Bit16u EMM_Neo98Total(void) {
	if (DBP_Neo98Active() && DBP_Neo98State()->ems_kb != ~0u) return (Bit16u)(DBP_Neo98State()->ems_kb / 16);
	return (Bit16u)(MEM_TotalPages()/4);
}

static bool INLINE ValidHandle(Bit16u handle) {''')
    text = replace_once(text, '''	if ((MEM_FreeTotal()/ 4) < pages) { return EMM_OUT_OF_LOG;}
	Bit16u handle = 1;''',
                        '''	if (EMM_GetFreePages() < pages) { return EMM_OUT_OF_LOG;} // NEO98: within the PIF's size
	Bit16u handle = 1;''')
    text = replace_once(text, '''	if (emm_handles[handle].pages != 0) {
		/* Check for enough pages */''', '''	if (pages > emm_handles[handle].pages && pages - emm_handles[handle].pages > EMM_GetFreePages()) return EMM_OUT_OF_LOG; // NEO98
	if (emm_handles[handle].pages != 0) {
		/* Check for enough pages */''')
    text = replace_once(text, '''	case 0x42:		/* Get number of pages */
		reg_dx=(Bit16u)(MEM_TotalPages()/4);		//Not entirely correct but okay''', '''	case 0x42:		/* Get number of pages */
		reg_dx=EMM_Neo98Total(); // NEO98: the PIF's size''')
    return replace_once(text, '''		case 0x01:	// get unallocated raw page count
			reg_dx=(Bit16u)(MEM_TotalPages()/4);		//Not entirely correct but okay''', '''		case 0x01:	// get unallocated raw page count
			reg_dx=EMM_Neo98Total(); // NEO98: the PIF's size''')


PATCHES['src/ints/ems.cpp'] = patch_ems

def patched_sources():
    return {name: function((SOURCE / name).read_text()) for name, function in PATCHES.items()}


def sources():
    """The translation units of the upstream Makefile: *.cpp, src/*.cpp,
    src/*/*.cpp and src/*/*/*.cpp, relative to the tree."""
    names = []
    for pattern in ('*.cpp', 'src/*.cpp', 'src/*/*.cpp', 'src/*/*/*.cpp'):
        names += [p.relative_to(SOURCE).as_posix() for p in SOURCE.glob(pattern)]
    return sorted(names)


def identity(patched):
    digest = hashlib.sha256()
    for name in sorted(patched):
        digest.update(name.encode())
        digest.update(hashlib.sha256(patched[name].encode()).digest())
    digest.update(INTERFACE.read_bytes())
    for name in sorted(EXTRA):
        digest.update(EXTRA[name].read_bytes())
    digest.update(json.dumps(FLAGS + MACHINE_FLAGS).encode())
    digest.update(json.dumps(sources()).encode())
    try:
        digest.update(subprocess.check_output([CXX, '--version'], text=True, stderr=subprocess.DEVNULL).encode())
    except Exception:
        digest.update(b'unknown clang++')
    digest.update((SOURCE / 'neo98-import.json').read_bytes())
    return digest.hexdigest()


# These complete source hashes pin only the reviewed, archive-neutral
# continuation addition. Editing a native field, a callback, or the helper
# invalidates the legacy key until compatibility is deliberately reviewed.
RESUME_COMPAT_SOURCES = {
    'src/cpu/core_dynrec.cpp': '65338673776370021502cb3e21ecaa160825d081a371eb54ee151a2e9c58beba',
    'src/cpu/callback.cpp': '19bcaa8647f3b90c330a0ba5d1d548fdc80c0614d97d0d0f67a5f86855adbd5c',
    'src/dos/dev_con.h': 'c648b92b2d3fedf90641175019440e402debcf52cb45e1bb2f3a858c7bcf319a',
    'src/dos/dos.cpp': '5929f50ce5a4b85d591df5eb9baf9247e915002e398d0e2f9e0d15393fe145ee',
    'src/dbp_serialize.cpp': '02896c85d4a7cdadde1a065bff669affca5034dcbd67e52dc7b469c7fd6d212a',
    'src/ints/bios.cpp': '2b1ab5d7f3c7e165bfaea3c954d99ce59d307d691d28c7257aed1b9e5a1ff762',
    'src/ints/int10_vesa.cpp': '7ec31908a96c699720e5ee45487f5e132f5d2de35ae9c7867a0eed64336fdd41',
    'src/cpu/paging.cpp': '8856f0b56a6251a655528d4ec02198f673db71d679ea0c159423d9a7913a08f7',
    'src/dosbox.cpp': '903adfc62153a1766886e20d06d92c53d9cabd221eb86af0e0b962ccdbdf560e',
    'src/shell/shell.cpp': '6ae55f4a72251f29c6a7d1de97b868c895b6102d7ab3bb8890d866ff2097dab4',
}
RESUME_COMPAT_EXTRA = {
    'neo98_dynrec_unwind.h': '3fff7084504d002a4c68b84b722447022a88dcb3756565c57cd6d8d6bd8ad8c4',
    'neo98_resume.h': '66da3d718ddac1adf913c59d0ecf96358772a253ffc8b3eaff0bb7bea4817caf',
    'neo98_resume.inc': '1d937175a7dc852c09284831129a8627e09f5361e34abad27ca623170f5bd6c9',
}

# Reviewed changes that leave every state as readable as before: the key made
# of these sources, and the one the states carry since. A change of anything
# makes another key, which is not here, so it stays strict until somebody
# looked at it. Per platform, as the flags are part of the key.
# - 0.2.40: LfnFail sets dos.errorcode, which every state holds; the DPMI host
#   takes over the descriptors of an older state (DpmiOldTable).
# - The code cache of the recompiler is memory of mmap on Linux too: a state
#   holds none of it (DBPSerialize_CPU_Core_Dynrec), a load starts it empty.
# - 0.2.42: the host's look between two frames, DOS_Execute for Borland's DOS
#   extender and the PSP calls of the DPMI host are code only.
# - 0.2.43: the CD of a CUE sheet or an NRG image is another way to read a
#   drive, and the player of the CD music is in every state as before. Deleting
#   with a wildcard keeps an unlink error in a local variable and reports it
#   through LfnFail. Code only: the range of the mouse in text screens, Break
#   and Ctrl+C, names of devices behind a path, INT 2Fh 1213h and 1684h, and
#   the console of a Windows program, during which no state is saved.
# - 0.2.45: the country of CONFIG.SYS comes from the host at every start of the
#   core, a load included, and no state holds it. Its answers are code only, and
#   the code page is loaded before the memory of the state, characters included.
COMPATIBLE_KEYS = {
    '72b4ddbc5a58': 'fbe7d185adee', # Linux, 0.2.38
    '2a74ed5f8bc3': 'fbe7d185adee', # Linux ARM64: its own unwind helper, which no state holds
    '42f29e97392a': '7730e2d0f87a', # macOS, 0.2.38
}


def archive_identity_sources():
    patched = patched_sources()
    extra = dict(EXTRA)
    helper_matches = all(hashlib.sha256(EXTRA[name].read_bytes()).hexdigest() == expected
                         for name, expected in RESUME_COMPAT_EXTRA.items())
    if helper_matches:
        for name, expected in RESUME_COMPAT_SOURCES.items():
            if hashlib.sha256(patched[name].encode()).hexdigest() != expected:
                break
        else:
            for name in RESUME_COMPAT_SOURCES:
                if name in ARCHIVE_PATCHES:
                    patched[name] = ARCHIVE_PATCHES[name]((SOURCE / name).read_text())
                else:
                    del patched[name]
            for name in RESUME_COMPAT_EXTRA:
                del extra[name]
    # Undo exactly the known branding literals. Additional native changes
    # leave a difference and therefore stay in the strict archive hash.
    names = {
        'src/ints/bios.cpp': (
            ('"IBM COMPATIBLE 486 BIOS COPYRIGHT NEO98." /* NEO98 */', '"IBM COMPATIBLE 486 BIOS COPYRIGHT The DOSBox Team."'),
            ('"NEO98 BIOS v1.0" /* NEO98 */', '"DOSBox FakeBIOS v1.0"')),
        'src/ints/int10_vesa.cpp': (
            ('string_vendorname[]="NEO98" /* NEO98 */', 'string_vendorname[]="DOSBox Development Team"'),
            ('string_productname[]="NEO98 Display Adapter" /* NEO98 */', 'string_productname[]="DOSBox - The DOS Emulator"'),
            ('string_productrev[]="NEO98 1.0" /* NEO98 */', 'string_productrev[]="DOSBox " VERSION')),
    }
    for name, replacements in names.items():
        normalized = patched[name]
        for current, prior in replacements:
            normalized = normalized.replace(current, prior)
        if normalized == (SOURCE / name).read_text():
            del patched[name]
    return patched, extra


def archive_identity():
    """What a saved state of the DOS machine depends on:
    the patched sources, the interface and the files
    built into it, the flags and the import. Not the compiler's version, and
    nothing of NEO98 beside the core: a state is laid out by the structures
    of these sources. Twelve hex digits; the host is compiled with them
    (tools/native_app.py) and writes them into every state."""
    patched, extra = archive_identity_sources()
    digest = hashlib.sha256()
    for name in sorted(patched):
        digest.update(name.encode())
        digest.update(hashlib.sha256(patched[name].encode()).digest())
    digest.update(INTERFACE.read_bytes())
    for name in sorted(extra):
        digest.update(extra[name].read_bytes())
    digest.update(json.dumps(FLAGS).encode())
    digest.update(json.dumps(sources()).encode())
    digest.update((SOURCE / 'neo98-import.json').read_bytes())
    return digest.hexdigest()[:12]


def state_identity():
    """The key the states carry."""
    key = archive_identity()
    return COMPATIBLE_KEYS.get(key, key)


def clone_tree(target):
    shutil.rmtree(target, ignore_errors=True)
    target.parent.mkdir(parents=True, exist_ok=True)
    # The resolved path: where third_party/dosbox-pure is a link (a worktree
    # that shares main's imports), cp -R would copy the link, and the patches
    # would then be written into the pinned source itself.
    origin = SOURCE.resolve()
    if sys.platform == 'win32':
        shutil.copytree(origin, target)
    elif subprocess.run(['cp', '-Rc', str(origin), str(target)], capture_output=True).returncode:
        subprocess.run(['cp', '-R', str(origin), str(target)], check=True, capture_output=True)
    if target.is_symlink() or target.resolve() == origin:
        raise SystemExit(f'{target} is not a copy of {origin}; refusing to patch the pinned source')


def compile_one(source, objects, environment):
    """One translation unit. The object is named after the text it was
    compiled from, so a change to one patched file recompiles that file alone
    and the rest is reused from the previous build."""
    relative = source
    digest = hashlib.sha256()
    digest.update(json.dumps(FLAGS + MACHINE_FLAGS).encode())
    digest.update((OUT / 'source' / relative).read_bytes())
    for name in PATCHES:
        if name.endswith('.h') or name == 'dosbox_pure_libretro.cpp':
            digest.update((OUT / 'source' / name).read_bytes())
    digest.update((OUT / 'source/neo98_dbp.h').read_bytes())
    for name in sorted(EXTRA):
        # The code of the Voodoo is included by one file alone.
        if name in INCLUDED_BY and relative != INCLUDED_BY[name]:
            continue
        digest.update((OUT / 'source' / name).read_bytes())
    target = objects / (relative.replace('/', '~') + '.' + digest.hexdigest()[:16] + '.o')
    if target.exists():
        return relative, 0, '', target
    command = [CXX, *FLAGS, *MACHINE_FLAGS, '-I' + str(OUT / 'source/include'), '-I' + str(OUT / 'source'),
               '-c', str(OUT / 'source' / relative), '-o', str(target)]
    result = subprocess.run(command, capture_output=True, text=True, env=environment, cwd=OUT / 'source')
    return relative, result.returncode, result.stderr, target


def library(force=False, jobs=None):
    """The built archive, rebuilt when the stamp no longer matches."""
    from unicorn_dependencies import ensure
    ensure('dosbox-pure')
    patched = patched_sources()
    stamp_path, result = OUT / 'stamp.json', OUT / 'lib' / LIBRARY_NAME
    want = identity(patched)
    if not force and result.exists() and (OUT / 'lib' / DYLIB_NAME).exists():
        try:
            if json.loads(stamp_path.read_text())['identity'] == want:
                return result
        except (OSError, ValueError, KeyError):
            pass
    source, objects = OUT / 'source', OUT / 'objects'
    clone_tree(source)
    for name, text in patched.items():
        (source / name).write_text(text)
    shutil.copy2(INTERFACE, source / 'neo98_dbp.h')
    for name, origin in EXTRA.items():
        shutil.copy2(origin, source / name)
    objects.mkdir(parents=True, exist_ok=True)
    environment = dict(os.environ)
    # Indirect host builds need the same control as the --jobs entry point.
    workers = max(1, jobs or int(os.environ.get('NEO98_DOSBOX_JOBS', min(4, os.cpu_count() or 1))))
    failed = []
    built = []
    with concurrent.futures.ThreadPoolExecutor(max_workers=workers) as pool:
        for relative, code, stderr, target in pool.map(lambda s: compile_one(s, objects, environment), sources()):
            if code:
                failed.append((relative, stderr))
            else:
                built.append(target)
    if failed:
        for relative, stderr in failed:
            print(f'--- {relative}\n{stderr}', file=sys.stderr)
        raise SystemExit(f'{len(failed)} translation units of DOSBox Pure failed')
    result.parent.mkdir(parents=True, exist_ok=True)
    if result.exists():
        result.unlink()
    archiver = 'llvm-ar' if sys.platform.startswith('linux') or sys.platform == 'win32' else 'ar'
    subprocess.run([archiver, 'rcs', str(result), *map(str, built)], check=True,
                   env=neo98.tool_environment() if sys.platform.startswith('linux') else environment)
    dylib = OUT / 'lib' / DYLIB_NAME
    exports = OUT / 'lib' / 'exports.txt'
    if sys.platform.startswith('linux') or sys.platform == 'win32':
        exports.write_text('{ global: ' + ' '.join(name[1:] + ';' for name in EXPORTS) + ' local: *; };\n')
    else:
        exports.write_text('\n'.join(EXPORTS) + '\n')
    temporary = dylib.with_name(f'{dylib.stem}.{os.getpid()}{dylib.suffix}')
    if sys.platform == 'win32':
        link_flags = ['-shared', '-fuse-ld=lld', '-Wl,--export-all-symbols']
    elif sys.platform.startswith('linux'):
        link_flags = ['-shared', '-fuse-ld=lld', '-Wl,-Bsymbolic', '-Wl,--version-script=' + str(exports)]
    else:
        link_flags = ['-dynamiclib', '-Wl,-exported_symbols_list,' + str(exports), '-install_name', '@rpath/' + DYLIB_NAME]
    link_libs = ['-lws2_32', '-lwinmm'] if sys.platform == 'win32' else []
    sys.path.insert(0, str(ROOT / 'tools'))
    from native_build import run_tool
    run_tool([CXX, *link_flags, '-pthread', '-flto', '-O2', *map(str, built), *link_libs, '-o', str(temporary)], check=True,
             env=neo98.tool_environment() if sys.platform.startswith('linux') or sys.platform == 'win32' else environment)
    os.replace(temporary, dylib)
    stamp_path.write_text(json.dumps({'identity': want,
                                      'version': json.loads((SOURCE / 'neo98-import.json').read_text())['version'],
                                      'patched': sorted(patched), 'objects': len(built)}, indent=1) + '\n')
    return result


def core_dylib(force=False, jobs=None):
    """The dynamic library of the core, built with the archive."""
    library(force=force, jobs=jobs)
    return OUT / 'lib' / DYLIB_NAME


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('--force', action='store_true', help='rebuild even when the stamp matches')
    parser.add_argument('--jobs', type=int, default=None,
                        help='parallel compilers, NEO98_DOSBOX_JOBS or at most four by default')
    arguments = parser.parse_args()
    print(library(force=arguments.force, jobs=arguments.jobs))
