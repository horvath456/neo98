// SPDX-License-Identifier: GPL-2.0-or-later
// What NEO98 and the DOSBox Pure core say to each other beside the libretro
// API. tools/build_dosbox_pure.py copies this file into the patched clone of
// the core as neo98_dbp.h; tools/host_dos_vm.cpp includes it from here. It is
// plain C++ without a DOSBox or libretro type, so both sides can include it.
// The core reads the state once, in init_dosbox: which host directories stand
// behind which drive letters, where the program starts and what it runs. It
// writes the state back when the program has ended: the DOS return code, or a
// crash. Everything else, memory size, machine type, cycles, goes through the
// core options of the libretro API.
#pragma once
// The record of the 3dfx Voodoo, src/dos_voodoo_frame.h; the host has read it
// with src/dos_vm.h, the clone of the core holds a copy beside this file.
#ifndef NEO98_DOS_VOODOO_FRAME_H
#include "dos_voodoo_frame.h"
#endif

// A drive whose files the host keeps itself: the write layer of a game
// machine, which the Windows side reaches through the same provider
// (tools/host_volume.h, HostVolume::Layered). The DOS drive of the core
// (tools/dosbox_pure_files.inc) holds nothing of its own; every call of DOS
// comes here, on the DOS thread, and the host answers with what both sides
// see: files, deletions, renames, 8.3 names. Paths are DOS paths below the
// root of the drive, "GAMES\\OMF\\OMF.EXE"; the root itself is "". The
// numbers returned are DOS error codes as Win32 has them (2, 3, 5, 32, 80,
// 145, 183), zero for success.
struct Neo98DbpEntry
{
    char name[13] = {};            // the 8.3 name
    char long_name[256] = {};      // the long name (INT 21h AX=71xxh), as the volume spells it
    unsigned attributes = 0, size = 0, date = 0, time = 0;
};
struct Neo98DbpFiles
{
    void *owner = nullptr;
    bool (*find)(void *owner, const char *path, Neo98DbpEntry &out) = nullptr;
    bool (*child)(void *owner, const char *directory, unsigned index, Neo98DbpEntry &out) = nullptr;
    unsigned (*read)(void *owner, const char *path, unsigned offset, void *buffer, unsigned size, unsigned &done) = nullptr;
    unsigned (*write)(void *owner, const char *path, unsigned offset, const void *buffer, unsigned size, unsigned &done) = nullptr;
    unsigned (*resize)(void *owner, const char *path, unsigned size) = nullptr;
    unsigned (*create)(void *owner, const char *path, unsigned attributes, bool directory) = nullptr;
    unsigned (*remove)(void *owner, const char *path, bool directory) = nullptr;
    unsigned (*rename)(void *owner, const char *from, const char *to) = nullptr;
    unsigned (*set_time)(void *owner, const char *path, unsigned date, unsigned time) = nullptr;
    // A file is open, or closed again: nobody removes or renames it meanwhile.
    void (*retain)(void *owner, const char *path) = nullptr;
    void (*release)(void *owner, const char *path) = nullptr;
    void (*space)(void *owner, unsigned long long &total, unsigned long long &available) = nullptr;
    char label[12] = {};
};

// A CD the host reads itself: the disc of a CUE sheet or an NRG image, whose
// tracks lie in files of their own or behind each other in one file. The core
// asks for the tracks once, when it mounts the drive, and then for bytes of
// them: data on the DOS thread, music wherever it mixes its sound. `read` is
// given a place inside the track as the image holds it (sector_bytes a
// sector) and answers false beyond the end of the track.
struct Neo98DbpTrack
{
    bool audio = false;
    bool mode2 = false;            // raw data sectors with a subheader (CD-ROM XA)
    unsigned start = 0, length = 0; // logical block address and sectors
    unsigned sector_bytes = 0;     // 2048, or 2352 with the header and the checksum
};
struct Neo98DbpDisc
{
    void *owner = nullptr;
    unsigned tracks = 0, lead_out = 0;
    bool (*track)(void *owner, unsigned index, Neo98DbpTrack &out) = nullptr;
    bool (*read)(void *owner, unsigned track, unsigned offset, void *buffer, unsigned size) = nullptr;
};

struct Neo98DbpDrive
{
    char letter = 0;               // 'C' to 'Z'
    // The host keeps the files of this drive; `directory` and
    // `overlay_directory` then only say where a file of it lies on the host.
    const Neo98DbpFiles *files = nullptr;
    char directory[1024] = {};     // host directory, with or without a trailing slash
    // The directory is read only and every write lands in a memory overlay
    // that ends with the session. The Win98 tree is mounted this way.
    bool memory_overlay = false;
    bool cdrom = false;            // directory names a CD folder or an ISO file
    const Neo98DbpDisc *disc = nullptr; // the host reads this CD; `directory` only names it
    // A host directory over the read-only one that takes the writes and
    // keeps them: the same directory the Windows side writes its C: to, so
    // DOS and Windows programs see each other's files.
    char overlay_directory[1024] = {};
    // The volume's label and serial number as the Windows side has them, for
    // INT 21h AX=440Dh CX=0866h (empty and 0 without a volume).
    char label[12] = {};
    unsigned serial = 0;
};

struct Neo98DbpState
{
    static constexpr unsigned DriveCapacity = 26;
    // DOS-thread reader of the host's copied microphone ring. rate=0 reads
    // the current ADC level; otherwise unsigned 8-bit mono at rate Hz.
    void *microphone_owner = nullptr;
    void (*microphone)(void *, unsigned char *, unsigned count, unsigned rate) = nullptr;
    // Set by the host before retro_load_game. While it is clear the core
    // behaves as upstream.
    bool active = false;
    Neo98DbpDrive drives[DriveCapacity];
    unsigned drive_count = 0;
    // Set by the host at a frame boundary when it has written another list
    // of drives into `drives` (a folder the Mac's Finder mounted as D: while
    // the window was open): the core mounts what it does not have yet
    // before the next frame, as a DOS box of Windows 98 sees a drive that
    // came after it, and clears the flag.
    volatile bool drives_changed = false;
    // The guest directory the program starts in, "D:\GAMES\OMF". Empty means
    // the root of C:.
    char working_directory[260] = {};
    // The program with its parameters, as a DOS command line. Empty starts
    // the interactive shell alone, which is the MS-DOS prompt.
    char command[1024] = {};
    // Lines the autoexec runs before the program, each ending in a newline:
    // the batch file of the PIF (Program page), the AUTOEXEC.BAT section of a
    // program set to MS-DOS mode.
    char prelude[2048] = {};
    // The environment the shell starts with, each string ending in a
    // newline, written as it is into the shell's block (as much as fits
    // there, 1088 bytes): the session of the Windows side, as Windows gives
    // it to a DOS box. Empty keeps the variables of tools/build_dosbox_pure.py.
    char environment[1100] = {};
    // The country of DOS (COUNTRY= of CONFIG.SYS, src/win98_dos_country.h):
    // its number and code page, the information INT 21h 6501h gives, the
    // capitals of the characters from 80h and their order. 0 keeps the
    // core's own, country 001 with the page of the keyboard layout.
    unsigned country = 0, country_page = 0;
    unsigned char country_info[0x26] = {}, country_upper[128] = {}, country_order[256] = {};
    // The text rows the PIF's Screen page asks for: 0 or 25 keep the mode
    // of the machine, 43 and 50 load the 8x8 font through the video BIOS
    // before the program starts (Z:NEO98LIN.COM).
    unsigned lines = 0;
    // MS-DOS mode: DOS asked to run WIN.COM ends the machine
    // (DBP_Neo98WindowsAgain), for Windows to come back.
    bool dos_mode = false;
    // The PIF's "Prevent MS-DOS-based programs from detecting Windows": INT
    // 2Fh AX=1600h and 160Ah go unanswered, as in MS-DOS mode.
    bool hide_windows = false;
    // Paste (tools/dosbox_pure_paste.inc): with the PIF's "Allow fast
    // pasting" the characters go into the BIOS keyboard buffer whenever the
    // program asks INT 16h for a key; without it they are typed as keyboard
    // events, `paste_rate` characters a frame.
    bool paste_fast = true;
    unsigned paste_rate = 1;
    // The memory the PIF grants: extended memory (XMS) and expanded memory
    // (EMS). Both go to the [dos] section before the machine is built; the
    // size of the extended memory is the core option dosbox_pure_memory_size.
    bool xms = true, ems = true;
    // As Windows 95 and 98 grant it in a DOS box (docs/DOS-WINDOW-MEMORY.md):
    // the top of conventional memory, a paragraph (0 for 640 KB), which
    // INT 12h and the last free block of DOS end at; the free extended
    // memory the XMS driver reports and gives, in KB (~0 for all there is,
    // 0 for none, the driver still there); the DPMI host of
    // tools/dosbox_pure_dpmi.inc and the memory its blocks may take, in KB
    // (0 for all there is).
    unsigned conventional_top = 0;
    // With such a top, the paragraph of the first free block: Windows'
    // MS-DOS and the COMMAND.COM it may run a program by lie below it.
    unsigned conventional_start = 0;
    unsigned xms_kb = ~0u;
    // The expanded memory the PIF grants, in KB (~0 for Auto: at most 16 MB
    // free, as Windows 98 gave with EMM386).
    unsigned ems_kb = ~0u;
    bool dpmi = true;
    unsigned dpmi_kb = 0;
    // Written by the core whenever DOS starts or ends a program: the name of
    // the running program as DOS knows it, eight characters, "DOSBOX" while
    // the shell itself runs. The host reads it for the window title.
    char running_program[9] = {};
    // Written by the core. `program_finished` is set by Z:NEO98END.COM, the
    // last line of the autoexec, with the DOS return code of the program.
    // `finished` is set when the machine has stopped, also after `exit` at the
    // prompt and after a crash of the DOS side.
    bool program_finished = false;
    bool finished = false;
    // Set by the core in MS-DOS mode when DOS was asked to run WIN.COM: the
    // host ends the machine as when it has stopped.
    bool windows_again = false;
    bool crashed = false;
    unsigned exit_code = 0;
    char crash_message[256] = {};
    // Written by the core with a crash: a program Windows ends with WINOLDAP's
    // "This program has performed an illegal operation" (the DPMI host,
    // tools/dosbox_pure_dpmi.inc): its reason as a string of WINOA386.MOD
    // (306 an invalid instruction, 307 an invalid page, 308 a general
    // protection fault, 309 another), 0 for any other crash, and the place
    // the box names, "0097:2821".
    unsigned illegal = 0;
    char illegal_at[24] = {};
    // Written by the core when DOS is asked to run a program with a PE or NE
    // image behind its stub. Win98 hands such a program to WINOLDAP and runs
    // it as a Windows process while the DOS side carries on. The host reads
    // the request when `windows_request` differs from what it saw last.
    unsigned windows_request = 0;
    volatile unsigned windows_seen = 0; // written by the host: the request it has taken
    char windows_program[260] = {};   // the DOS path, "C:\\WINDOWS\\NOTEPAD.EXE"
    char windows_arguments[128] = {}; // the command tail
    char windows_directory[260] = {}; // the DOS current directory, "D:\\GAMES\\SPONGEB"
    // A console program (PE subsystem 3) runs inside the DOS box under Win98,
    // through CONAGENT, and the DOS side waits for it; START.EXE of
    // WINDOWS\\COMMAND is one, which is how START /W waits. The core sets
    // `windows_wait` with the request and spins in CALLBACK_Idle until the
    // host answers with `windows_done` and the exit code.
    bool windows_wait = false;
    volatile bool windows_done = false;
    volatile unsigned windows_exit_code = 0;
    volatile bool windows_interrupted = false; // it ended by Ctrl+C or Break
    // The standard handles DOS has for the program it waits for: input,
    // output, errors. Where COMMAND.COM (or another program) led one into a
    // file, the program gets that file, and its place in it goes back to DOS
    // in `position` before `windows_done`.
    struct Standard
    {
        enum : unsigned { Closed, Console, File };
        unsigned kind = Closed;
        unsigned same = 0;       // the first of the three with the same open file
        unsigned position = 0;
        bool read = false, write = false;
        char path[270] = {};     // "C:\\OUT.TXT", or the name of a device ("NUL")
    } windows_standard[3];
    // The screen of the console while DOS waits: the host writes it between
    // two calls of retro_run and counts `console_serial`; the core puts it
    // on the text screen. The rows of `console_cells` are `console_columns`
    // long; a cursor that starts at 20h is hidden, one at ~0 stays as it is.
    unsigned console_serial = 0;
    unsigned console_columns = 0, console_rows = 0, console_column = 0, console_row = 0;
    unsigned console_start = 0, console_end = 0;
    unsigned short console_cells[80 * 50] = {};
    // Paste: OEM text with carriage returns for the line ends. The host
    // writes the characters and then `paste_tail`, the core reads them and
    // then `paste_head`, both with release and acquire; a longer text waits
    // in the host until there is room.
    char paste_text[4096] = {};
    volatile unsigned paste_head = 0, paste_tail = 0;
    // The Close of the window (INT 2Fh AX=168Fh): the core sets
    // `close_aware` when the program enables it and counts its answers; the
    // host sets `close_requested` when the window is closed.
    volatile bool close_aware = false, close_requested = false;
    volatile unsigned close_acknowledged = 0, close_cancelled = 0;
    // Written by the core: a program waits for a line in INT 21h AH=0Ah.
    // COMMAND.COM asks about Close only before and after its line, so a
    // Close at its prompt ends the line, empty (dosbox_pure_paste.inc).
    volatile bool line_input = false;
    // Written by the core: the running program reads the mouse's motion
    // counters (INT 33h function 0Bh) and moves a pointer of its own by
    // them, as Arachne does, instead of taking the driver's place (function
    // 3). Cleared when a program starts or ends.
    volatile bool mouse_steps = false;
    // Written by the core: pasted keys wait in the BIOS buffer or the
    // keyboard controller for the program to read them. The paste lasts
    // until it has ("Paste - " in the title, as in WINOLDAP).
    volatile bool paste_waiting = false;
    // Written by the core: a paste has put its last key into the BIOS buffer
    // (fast pasting) or the keyboard controller, and the program has not
    // asked INT 16h for a key since it read that one. WINOLDAP ends a paste
    // only at that question; a program that ends at the last key of a paste
    // leaves it unended.
    volatile bool paste_unended = false;
    // WINOLDAP's clipboard for DOS programs, INT 2Fh AX=1701h to 170Ah
    // (tools/dosbox_pure_clipboard.inc): each call goes to the Windows side,
    // which makes it with the clipboard functions of USER as WINOLDAP does,
    // and the program waits for the answer. The core writes the call, its
    // data into `clip_buffer` for 1703h, and then raises `clip_request`; the
    // host reads it at the next frame, answers with `clip_ax`, `clip_dx`,
    // the data for 1705h and `clip_answered`. The buffer is the host's, set
    // before retro_load_game.
    unsigned clip_request = 0;
    volatile unsigned clip_answered = 0;
    unsigned clip_function = 0, clip_format = 0, clip_size = 0;
    volatile unsigned clip_ax = 0, clip_dx = 0, clip_length = 0;
    char *clip_buffer = nullptr;
    unsigned clip_capacity = 0;
    // The text screen after each frame, when the machine is in a text mode:
    // columns, rows and the character/attribute words of page 0, for Mark
    // and Copy of the toolbar. Zero columns in a graphics mode.
    unsigned text_columns = 0, text_rows = 0;
    unsigned short text_cells[80 * 50];
    // The cursor of the text screen: its cell, its first and last scan line
    // (bit 5 of the start hides it) and the scan lines of a character cell.
    unsigned cursor_column = 0, cursor_row = 0, cursor_start = 0, cursor_end = 0, cursor_height = 0;
    // The 3dfx Voodoo. Set by the host before retro_load_game: with a sink
    // the card's pixels are the host's to draw. The core calls it once a
    // frame, on the thread of retro_run while the DOS thread stands still,
    // with what the card drew since the last call, and on the DOS thread
    // when the program reads through the linear frame buffer what it has
    // drawn since (DosVoodooFrame::read_mask; retro_run waits for the DOS
    // thread then, so the two calls never overlap). The pointers of the
    // frame are valid during the call only. Without a sink the core draws
    // the card in software, as upstream does without an OpenGL context.
    void (*voodoo_frame)(void *owner, const DosVoodooFrame &) = nullptr;
    void *voodoo_owner = nullptr;
    // The buffers the host fills for reads through the linear frame buffer.
    DosVoodooReadback voodoo_readback;
    // The serial ports (port 0 is COM1 at 3F8h). Set by the host before
    // retro_load_game. A port the host is attached to gets a 16550 whose
    // line is the host's (tools/dosbox_pure_serial.inc); the others stay as
    // the core has them. claim takes the port for this machine and fails
    // while a Windows program holds it; all are called on the DOS thread.
    // The numbers of configure are those of src/comm_host.h.
    bool (*serial_attached)(void *owner, unsigned port) = nullptr;
    bool (*serial_claim)(void *owner, unsigned port) = nullptr;
    void (*serial_release)(void *owner, unsigned port) = nullptr;
    unsigned (*serial_read)(void *owner, unsigned port, unsigned char *out, unsigned capacity) = nullptr;
    void (*serial_write)(void *owner, unsigned port, const unsigned char *data, unsigned count) = nullptr;
    unsigned (*serial_lines)(void *owner, unsigned port) = nullptr;
    void (*serial_control)(void *owner, unsigned port, bool dtr, bool rts, bool line_break) = nullptr;
    void (*serial_configure)(void *owner, unsigned port, unsigned baud, unsigned data_bits, unsigned parity,
                             unsigned stop_bits) = nullptr;
    void *serial_owner = nullptr;
    // The packet driver of a network card (tools/dosbox_pure_packet.inc).
    // Set by the host before retro_load_game: with a vector of 60h to 80h
    // the machine has a driver of class 1 (Ethernet) there, with the card
    // address `packet_mac`. send hands the host a frame the program sends;
    // receive answers the next frame for the machine and its length, zero
    // when none waits, and never waits. Both are called on the DOS thread,
    // receive once a millisecond while a program has a handle.
    unsigned packet_vector = 0;
    unsigned char packet_mac[6] = {};
    void (*packet_send)(void *owner, const unsigned char *frame, unsigned length) = nullptr;
    unsigned (*packet_receive)(void *owner, unsigned char *out, unsigned capacity) = nullptr;
    void *packet_owner = nullptr;
    // Saved states. Written by the core after every
    // retro_serialize and retro_unserialize: the error of its archive
    // (DBPArchive::EError, zero for none), the number that goes with it
    // (the machine type or the megabytes of the state) and its warnings.
    unsigned state_error = 0, state_error_info = 0, state_warnings = 0;
    // A state was asked for while the machine stood inside a call of its own
    // DOS or BIOS that had to let the program run in between (a page fault
    // of a DOS extender in the middle of a read, an interrupt the BIOS
    // called): the frame of that call on the DOS thread's stack is no part
    // of a state, and a state taken there crashes when it is loaded. The core refuses it and says so here; the host asks again
    // at the next frame.
    unsigned state_busy = 0;
};
// Called by the patched retro_run before every frame, while the thread of the machine stands.
void DBP_Neo98FrameHook();
// Defined in the patched src/ints/int10.cpp: the text screen of page 0.
bool DBP_Neo98TextScreen(unsigned *columns, unsigned *rows, unsigned short *cells, unsigned capacity);
bool DBP_Neo98TextCursor(unsigned *column, unsigned *row, unsigned *start, unsigned *end, unsigned *height);

// The one state of the core. Defined in the patched dosbox_pure_libretro.cpp.
Neo98DbpState *DBP_Neo98State();
bool DBP_Neo98Active();
// Called by the patched DOS_Execute on the DOS thread.
void DBP_Neo98LaunchWindows(const char *program, const char *arguments, bool wait);
