// SPDX-License-Identifier: GPL-2.0-or-later
// The DOS program as a process of its own loader: the third entry side
// beside the PE and NE loaders. CreateProcess, WinExec and ShellExecute
// arrive here through Application::Start with an MZ file that carries no PE
// or NE header, a.COM, a.BAT or a.PIF. The process has a process
// identity, an exit code and a waitable handle like any other; its one thread
// runs no x86 code but a native loop that owns the window of the class `tty`,
// the way WINOLDAP's task owns the MS-DOS window under Win98. The process has
// guest memory but no processor until it loads an x86 module
// (AttachProcessor). The machine behind the window is the provider of
// src/dos_vm.h; without one the loader refuses the program.
// What Win98 does (WINOA386.MOD of the local tree, strings "tty", "Finished",
// "%s - %s"): the window title is the PIF title while the program runs, the
// program's own name is appended when the prompt starts another program,
// "Finished - " is put in front when the program has ended and the PIF asks
// to keep the window. Closing the window ends the machine; while a program
// still runs it asks first, as WINOLDAP does.
#include "x86_app.h"
#include "x86_address_space.h"
#include "jit_memory.h"
#include "dos_vm.h"
#include "x86_state_dos_ui.h"
#include "win98_pifmgr.h"
#include "win98_ne_image.h"
#include "dos_vm_truetype.h"
#include "sound.h"
#include "dos_vm_sound.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
// The 3dfx Voodoo of the machine is drawn by the GPU backend, which only a
// hosted build has (src/dos_voodoo.h); the kernel build knows no card.
#if __has_include(<vector>)
#include "dos_voodoo.h"
#include "user.h"
#define NEO98_DOS_VOODOO 1
#endif
#include "user_settings.h"
#include "registry.h"

namespace X86
{
namespace
{
// The native window procedure token of the `tty` class, dispatched by
// Application::CallWindow like the other native tokens.
constexpr unsigned TtyProcedure = 0x71000040;
// The text area, WINOLDAP's child "ttyGrab": src/x86_app.cpp dispatches it.
constexpr unsigned GrabProcedure = 0x7100004e;
// WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, as WINOLDAP creates its window
// (measured in Windows 95 and 98 with tools/dos_resize_fixture.c: 16CF0000h
// once visible); its frame sizes like any other.
constexpr unsigned WindowStyle = 0x02cf0000;
// The child: WS_CHILD | WS_VISIBLE, WS_EX_CLIENTEDGE.
constexpr unsigned GrabStyle = 0x50000000, GrabExStyle = 0x200;
constexpr unsigned TextWidth = 640, TextHeight = 400;
constexpr unsigned long long FrameWait = 15000, IdleWait = 100000;
// A program that reads the linear frame buffer of its 3dfx Voodoo stands
// still in every such read until this loop has drawn what it drew: the loop
// looks for the card's frames this often while such reads keep coming.
constexpr unsigned long long VoodooReadWait = 1000, VoodooReadSpan = 1000000;
// The toolbar of the MS-DOS window: WINOLDAP shows it when the WIN group of
// the PIF says so, a strip above the DOS screen with the font size box and
// seven flat buttons. The button images are bitmap 4 of WINOA386.MOD,
// 128x16 in 16 colours, eight pictures of 16x16: Mark, Copy, Paste, Font,
// Properties, Full screen, Background, and one for the exclusive mode. The
// strip is 28 pixels high, the buttons 23x22 like a flat toolbar button of
// COMCTL32. Where WINOLDAP's toolbar has them, measured in Windows 95 and 98
// (tools/dos_mark_fixture.c): the box at the left edge, 92 wide and 19 high
// from y 5, the buttons from x 100 at y 4, a gap of 8 before Full screen,
// before Properties and before Font.
constexpr int ToolbarHeight = 28, ButtonWidth = 23, ButtonHeight = 22, ComboLeft = 0, ComboWidth = 92, ComboTop = 5,
              ButtonTop = 4, ButtonsLeft = ComboLeft + ComboWidth + 8, GroupGap = 8;
// A gap before these buttons.
constexpr bool GapBefore(unsigned i) { return i == 3 || i == 4 || i == 6; }
// The left edge of button i in the strip.
constexpr int ButtonLeft(unsigned i)
{
    int left = ButtonsLeft;
    for (unsigned k = 0; k <= i; ++k) left += (GapBefore(k) ? GroupGap : 0) + (k < i ? ButtonWidth : 0);
    return left;
}
struct ToolbarButton { const char *name; unsigned image; };
// The text of a window: WINOLDAP's text area (its child "ttyGrab") is four
// pixels wider and higher than the cells, which lie at the top left of its
// client area: the sunken edge of WS_EX_CLIENTEDGE, two pixels on every
// side. Measured with tools/dos_title_fixture.c: 80 x 25 cells of 6 x 8 in
// an area of 484 x 204 (Windows 95), of 6 x 10 in 484 x 254 and of 5 x 12 in
// 404 x 304 (Windows 98); tools/dos_resize_fixture.c found the edge.
constexpr int TextMargin = 4;
// The memory the MS-DOS of a DOS box keeps below a program: Windows 98
// counts the PIF's conventional memory from paragraph B00h on (INT 12h
// answered 300 KB for 256 KB).
constexpr unsigned DosVmConventionalBase = 0x0b00;
constexpr ToolbarButton ToolbarButtons[7] = {{"Mark", 0}, {"Copy", 1}, {"Paste", 2}, {"Full screen", 5},
                                             {"Properties", 4}, {"Background", 6}, {"Font", 3}};
constexpr unsigned ToolbarImageWidth = 128, ToolbarImageHeight = 16;

const char *Leaf(const char *path)
{
    const char *leaf = path;
    for (const char *p = path; *p; ++p)
        if (*p == '\\' || *p == '/' || *p == ':') leaf = p + 1;
    return leaf;
}
// Case-insensitive comparisons of DOS names.
unsigned Fold(unsigned c) { return c >= 'a' && c <= 'z' ? c - 32 : c; }
bool SameText(const char *a, const char *b)
{
    for (; *a || *b; ++a, ++b)
        if (Fold((unsigned char)*a) != Fold((unsigned char)*b)) return false;
    return true;
}
bool SamePrefix(const char *a, const char *b, unsigned n)
{
    for (unsigned i = 0; i < n; ++i)
    {
        if (Fold((unsigned char)a[i]) != Fold((unsigned char)b[i])) return false;
        if (!a[i]) return true;
    }
    return true;
}
bool EndsWith(const char *text, const char *suffix)
{
    const unsigned n = strlen(text), m = strlen(suffix);
    return n >= m && SameText(text + n - m, suffix);
}
void Directory(const char *path, char (&out)[260])
{
    snprintf(out, sizeof out, "%s", path);
    char *slash = strrchr(out, '\\');
    if (!slash) { out[0] = 0; return; }
    // Keep the root's backslash: "D:\" stays "D:\".
    if (slash == out + 2 && out[1] == ':') slash[1] = 0;
    else *slash = 0;
}
// Whether a name is a plain 8.3 name DOS takes as it is.
bool ShortName(const char *name)
{
    unsigned base = 0, ext = 0;
    bool dot = false;
    for (const char *p = name; *p; ++p)
    {
        const unsigned char c = (unsigned char)*p;
        if (c == '.') { if (dot) return false; dot = true; continue; }
        if (c <= ' ' || c > 126 || strchr("\"*+,/:;<=>?[\\]|", c)) return false;
        if (dot) ++ext; else ++base;
    }
    return base && base <= 8 && ext <= 3;
}
} // namespace
bool DosVmEndsWith(const char *text, const char *suffix) { return EndsWith(text, suffix); }

// What the loop keeps for one DOS process.
struct Application::DosVmState
{
    DosVm::Launch launch;
    DosVm::Session *session = nullptr;
    unsigned window = 0;
    char title[80] = {};          // the PIF title, or the program's name
    // MS-DOS mode without PRGINIT_REALMODESILENT (flPrgInit 100h, "Warn
    // before entering MS-DOS mode" of Advanced): WINOLDAP asks first.
    bool dos_mode_warn = false;
    char shown_title[120] = {};   // what the caption says right now
    char running[9] = {};         // the program DOS runs, as the provider reports it
    // The program's own PIF sets the size of the environment: Windows runs
    // it through COMMAND.COM, so the title names it after the PIF's title
    // while it runs ("TENV - TENV") and its environment has CMDLINE.
    bool via_shell = false;
    // A batch file runs in Windows' COMMAND.COM (/C): its prompt-less
    // COMMAND is the shell, not a program of its own, for the title.
    bool batch = false;
    bool finished = false, closed = false;
    unsigned exit_code = 0;
    // The picture of the machine as the window shows it: in a window the
    // frame scaled by a whole factor, on the full screen stretched to the
    // screen. `raw` keeps the machine's own pixels so a mode switch of the
    // window can scale them again.
    unsigned *pixels = nullptr, *raw = nullptr;
    unsigned width = 0, height = 0, scale = 1, seen = 0;
    unsigned raw_width = 0, raw_height = 0;
    // A picture the host wants shown until the machine draws its next: the
    // one a saved state was made with. Taken by the
    // next turn of the service.
    unsigned *shown = nullptr;
    unsigned shown_width = 0, shown_height = 0;
    // The full screen the host wants for the window, as the state had it:
    // -1 none, 0 a window, 1 the full screen.
    int wanted_fullscreen = -1;
    // The picture the window was last fitted to; none at first, so the
    // first picture fits the window also when it is 640 x 400 (50 lines of
    // 8 x 8: Windows 98 made that window 652 x 459).
    unsigned client_width = 0, client_height = 0;
    // The text area, the child "ttyGrab" below the toolbar: its scroll bars
    // show where the window is smaller than the picture, and the view starts
    // at scroll_x, scroll_y of the picture.
    unsigned grab = 0;
    int scroll_x = 0, scroll_y = 0;
    // The size the window was asked to take, outer pixels (DosVmFit): it
    // has that size or that of its picture, whichever is smaller in each
    // direction. First the window USER makes for CW_USEDEFAULT with the
    // toolbar; then every size a person or a program gives it.
    int asked_width = 0, asked_height = 0;
    bool resized = false;     // asked by somebody, not by the opening
    bool sizing_self = false; // the window sizes itself to its picture
    // Full screen, Alt+Enter: the window loses its frame and covers the
    // screen; the rectangle and the style of the window come back with it.
    bool fullscreen = false;
    Gdi::RECT windowed_rect = {};
    unsigned windowed_style = WindowStyle;
    // The keys the machine holds down, by scancode and extended bit, so the
    // window can release them when it loses the keyboard.
    unsigned char keys_down[2][128] = {};
    unsigned keys_down_vk[2][128] = {};
    // The mouse: the DOS mouse counts steps, the window sees positions.
    bool mouse_seen = false;
    int mouse_x = 0, mouse_y = 0;
    // The pointer's place on the DOS picture, 0 to 65535 of its width and
    // height; with the exclusive mouse it moves by the steps.
    unsigned place_x = 32768, place_y = 32768;
    // The icon file and index of the PIF; PIFMGR.DLL 0 is the MS-DOS icon.
    char icon_file[81] = {};
    unsigned icon_index = 0;
    unsigned pif_flags = 0; // flPrgInit of PROPPRG: NOPIF, DEFAULTPIF
    // A console program DOS waits for: its process handle until it ends.
    unsigned waiting_process = 0;
    // The toolbar: shown per the WIN group of the PIF, its images from
    // WINOA386.MOD, 128x16 XRGB composed on the button face colour.
    bool toolbar = false;
    unsigned *toolbar_images = nullptr;
    int Strip() const { return toolbar && !fullscreen && toolbar_images ? ToolbarHeight : 0; }
    // Mark: the pointer selects a block of text cells, drawn inverted;
    // Copy puts the block on the clipboard. Background: the machine runs
    // while the window is behind another (TSK_BACKGROUND of the PIF).
    bool marking = false, selecting = false, selected = false, background = true, paused = false;
    // Paste: text of it is still to be typed; the title says "Paste - "
    // and the strip's Paste button is down meanwhile, as in WINOLDAP.
    bool pasting = false;
    // Close of a program that asked for it (INT 2Fh AX=168Fh): the window
    // asked it ("Closing - " in the title) and waits for its answer; once it
    // acknowledged, the window goes when the program has ended.
    bool closing = false, close_acknowledged = false;
    // WINOLDAP's clipboard of the DOS program (INT 2Fh AX=1701h): the window
    // has the clipboard open for it until 1708h.
    bool clip_open = false;
    // The program ended at the last key of a paste without asking for
    // another: WINOLDAP never learns that the paste ended, and the window
    // stays as it is, with its title, until it is closed.
    bool paste_unended = false;
    // The cell Auto chose last, as it is and maximized (DosVmAutoChoice).
    unsigned auto_kept[2][3] = {};
    // The rows of the PIF's Screen page (43, 50) the window opens for: Auto
    // is chosen for them until a size is asked of the window, whatever rows
    // the screen then has (DosVmAutoChoice).
    unsigned auto_rows = 0;
    // The rows of the text picture last built (DosVmTextPicture).
    unsigned picture_rows = 0;
    // The text area and picture the scroll bars were last decided for
    // (DosVmLayout): WINOLDAP decides them again only for a new size.
    int bars_for[5] = {};
    // WINOLDAP's box for a program Windows ends (DosVmIllegalBox): its texts.
    char illegal_title[64] = {}, illegal_text[256] = {}, illegal_why[128] = {}, illegal_at[24] = {};
    // Something has been on the screen: text other than blanks, or a
    // graphics mode. A program that ends without ever having shown anything
    // closes its window also without "Close on exit", as in Windows 95 and
    // 98; one that has shown something leaves "Finished - " then.
    bool screen_written = false;
    // Scroll of the system menu: the keys move the view, not the program,
    // until Escape or Enter.
    bool scrolling = false;
    int sel_x0 = 0, sel_y0 = 0, sel_x1 = 0, sel_y1 = 0; // cells
    // Mark by the keys: the block cursor, which the arrows move from the
    // top left cell; with Shift they mark from where it was. A block marked
    // by the mouse makes the title "Select - " (WINOLDAP's string E006h).
    int mark_x = 0, mark_y = 0;
    // The mouse message the window handles now came from its text area.
    bool from_grab = false;
    bool mouse_selection = false;
    unsigned text_columns = 0, text_rows = 0;
    unsigned sound = 0; // the mixer source of the machine's sound: a generator
    DosVm::SoundPacer sound_pacer; // what it plays (src/dos_vm_sound.h)
    unsigned sound_underruns = 0, sound_cuts = 0; // the pacer's, last logged
    // The file the property sheet of the window opens: the PIF or the program.
    char props_path[260] = {};
    // The program has a PIF file of its own: WINOLDAP keeps the window's
    // place there when the window goes (the WIN group), and with "Restore
    // settings on startup" (flWinInit bit 0 clear) the window opens where
    // the group's rcNormalPosition says (`placed`, `place`).
    bool own_pif = false, placed = false, place_zoomed = false;
    int place[4] = {};
    // The Misc page, applied by the window while the program runs: the
    // question on close (TSK_NOWARNTERMINATE clear), Alt+Enter kept by
    // Windows (KBD_NOALTENTER clear), QuickEdit (MSE_WINDOWENABLE clear:
    // the mouse marks text instead of reaching DOS) and the exclusive mouse
    // (MSE_EXCLUSIVE: the window captures the pointer on a click).
    bool warn_close = true, alt_enter = true, quickedit = false, exclusive = false, captured = false;
    // Alt+Space opens the system menu unless the Misc page leaves it to the
    // program (KBD_NOALTSPACE).
    bool alt_space = true;
    // The text mode in a window, the way WINOLDAP draws it: the character
    // cells in a raster size of the WOAFont (FNT 2.0 resources), the size of
    // the Font page (FNT group: flags, cx at +8, cy at +0xa) or, for Auto,
    // the largest one whose window fits the screen.
    unsigned char *font = nullptr;
    unsigned font_bytes = 0;
    bool font_tried = false;
    struct Face { unsigned width, height, offset, first, last; } faces[16] = {};
    unsigned face_count = 0;
    unsigned fnt_flags = 0x1c, fnt_width = 0, fnt_height = 0;
    bool text_picture = false; // the window shows the cells, not the machine's pixels
    bool zoomed = false;       // the window is maximized (WM_SIZE)
    // A TrueType size of the Font page: Lucida Console of the tree.
    DosVmTrueType::Face *truetype = nullptr;
    bool truetype_tried = false;
    // The shortcut key of the Program page, in the form WM_SETHOTKEY takes.
    unsigned hotkey = 0;
    // The size box of the toolbar: a COMBOBOX child of the window, owner
    // drawn like the size list of the Font page, shown with the strip.
    unsigned font_box = 0;
    bool font_box_shown = false;
    // The window's property sheet is open (its modal loop runs).
    bool sheet_open = false;
    unsigned cursor_phase = 0;
    // On the full screen the display is the VM's, as on Win98: no Windows
    // pointer, only the one the program or the DOS mouse driver draws. In a
    // window the Windows pointer stays, except over a Voodoo picture.
    bool OwnPointer() const
    {
#ifdef NEO98_DOS_VOODOO
        if (voodoo_shown) return !finished;
#endif
        return fullscreen && !finished;
    }
#ifdef NEO98_DOS_VOODOO
    // The 3dfx Voodoo of the machine, once the program has switched it on;
    // while its output is on, the picture of the window is the card's.
    DosVoodoo::Renderer *voodoo = nullptr;
    bool voodoo_shown = false, voodoo_overlay = false;
    unsigned long long voodoo_time = 0;   // microseconds spent drawing, for the log
    unsigned long long voodoo_read = 0;   // when the program last read the linear frame buffer
    ~DosVmState()
    {
        if (voodoo_overlay) User::ClearOverlay();
        delete voodoo;
        delete[] pixels; delete[] raw; delete[] toolbar_images; delete[] font; delete truetype;
    }
#else
    ~DosVmState() { delete[] pixels; delete[] raw; delete[] toolbar_images; delete[] font; delete truetype; }
#endif
};
// The display as it is now: a program before the DOS box may have left
// another mode than the 800x600 of the start (the reference system's launcher runs on
// a larger desktop), and a full screen box has to cover that one.
struct ScreenExtent
{
    bool wide;
    operator unsigned() const
    {
        int width = 800, height = 600, depth = 0;
        User::ScreenMode(width, height, depth);
        return (unsigned)(wide ? (width > 0 ? width : 800) : (height > 0 ? height : 600));
    }
};
constexpr ScreenExtent ScreenWidth{true}, ScreenHeight{false};

bool Application::DosVmProcess() const { return dos_vm != nullptr; }

// The Windows folder in its DOS spelling, "C:\WINDOWS": windir of the
// session (docs/ENVIRONMENT.md).
void Application::DosVmWindowsFolder(char (&out)[260])
{
    snprintf(out, sizeof out, "C:\\WINDOWS");
    unsigned size = 0;
    const char *block = SessionEnvironment(size);
    for (unsigned at = 0; block && at + 1 < size && block[at];)
    {
        const char *entry = block + at;
        at += (unsigned)strlen(entry) + 1;
        if (SamePrefix(entry, "windir=", 7) && entry[7] && entry[8] == ':') snprintf(out, sizeof out, "%s", entry + 7);
    }
}

// The DOS spelling of a guest path: every component that is not a plain 8.3
// name is replaced by the alias the file store keeps for it, which is the
// name the DOS side of the same directory shows as well.
bool Application::DosVmPath(const char *guest, char (&out)[260])
{
    char full[260];
    if (files.FullPath(guest, full)) return false;
    unsigned n = 0;
    out[0] = 0;
    char prefix[260] = {};
    const char *p = full;
    // Drive letter and colon.
    if (!(p[0] && p[1] == ':')) return false;
    prefix[0] = out[0] = (char)(p[0] & 0x5f);
    prefix[1] = out[1] = ':';
    n = 2;
    p += 2;
    while (*p)
    {
        while (*p == '\\') ++p;
        if (!*p) break;
        const char *end = p;
        while (*end && *end != '\\') ++end;
        char component[256];
        const unsigned length = (unsigned)(end - p) < sizeof component - 1 ? (unsigned)(end - p) : sizeof component - 1;
        memcpy(component, p, length);
        component[length] = 0;
        snprintf(prefix + strlen(prefix), sizeof prefix - strlen(prefix), "\\%s", component);
        const char *spelling = component;
        if (!ShortName(component))
        {
            unsigned node = 0;
            if (files.store.Lookup(prefix, node) || !files.store.Get(node)->alias[0]) return false;
            spelling = files.store.Get(node)->alias;
        }
        if (n + strlen(spelling) + 2 >= sizeof out) return false;
        out[n++] = '\\';
        strcpy(out + n, spelling);
        n += strlen(spelling);
        p = end;
    }
    if (n == 2) { out[2] = '\\'; out[3] = 0; }
    return true;
}

const char *Application::DosSettingsPath(unsigned window)
{
    auto *app = static_cast<Application *>(User::ProcessContextOf(User::WindowProcess(window)));
    return app && app->dos_vm ? app->dos_vm->props_path : nullptr;
}

bool Application::dos_mode_boot = false;
char Application::dos_mode_program[260] = {}, Application::dos_mode_command[1024] = {};
void Application::SetDosModeBoot(bool on) { dos_mode_boot = on; }
bool Application::DosModeBoot() { return dos_mode_boot; }
const char *Application::DosModeProgram() { return dos_mode_program; }
const char *Application::DosModeCommand() { return dos_mode_command; }

// A console program started with CREATE_NEW_CONSOLE, as SHELL32 starts what
// the user runs (Start > Run, a double click, a shortcut) and START.EXE does,
// gets a console window, as WINOLDAP gives it one: the DOS machine of an
// MS-DOS window runs its file and hands it back as a program of the MS-DOS
// Prompt (DosVmRunWindowsProgram), with the command line it was given. The
// process its creator knows is then the window's, which ends with the exit
// code of the program. The program gets the STARTUPINFO its creator gave and
// the console Windows 98 gives it, 80 columns and 24 rows (measured in
// Windows 98 SE, tools/startup_flags_fixture.c); the window has 25 lines, the
// last one stays empty.
// A program without a console that starts one without the flag, a Setup its
// helper, gets the process it asked for and no window: a window too many.
namespace
{
struct DosConsoleStart
{
    const Application *app = nullptr;
    char *line = nullptr; // the command line, and behind its zero lpTitle
};
DosConsoleStart dos_console_starts[64];
char *TakeDosConsoleStart(const Application *app)
{
    for (auto &s : dos_console_starts)
        if (s.app == app)
        {
            char *line = s.line;
            s = DosConsoleStart();
            return line;
        }
    return nullptr;
}
}
unsigned Application::child_creation_flags = 0;
bool Application::StartsConsoleWindow(const void *image_bytes, unsigned length) const
{
    const auto *data = static_cast<const unsigned char *>(image_bytes);
    const auto *provider = DosVm::Current();
    if (!parent_process || !(child_creation_flags & 0x10) || (startup_info[11] & 0x100) || !data || length < 0x40 || !provider ||
        !provider->WindowsProgram || !provider->ConsoleOutput) return false;
    const unsigned header = data[0x3c] | (unsigned)data[0x3d] << 8 | (unsigned)data[0x3e] << 16 | (unsigned)data[0x3f] << 24;
    return header < length && length - header > 0x5e && !memcmp(data + header, "PE\0\0", 4) && data[header + 0x5c] == 3 && !data[header + 0x5d];
}
bool Application::StartDosVm(const unsigned char *font, unsigned font_length, const char *name, const char *command, bool windows_console)
{
    const auto *provider = DosVm::Current();
    if (!provider)
    {
        Fail("No DOS machine provider is installed");
        return false;
    }
    snprintf(program_name, sizeof program_name, "%s", name);
    state = Running;
    font_bytes = font;
    font_size = font_length;
    if (unsigned registry_error = Registry::SystemInitializationError())
    {
        last_error = registry_error;
        Fail("Installed registry configuration could not be loaded");
        return false;
    }
    Files::SetClock(&Application::FileClock);
    char path[260];
    if (strchr(name, '\\') || strchr(name, '/') || strchr(name, ':'))
    {
        if (files.FullPath(name, path)) { Fail("Invalid executable path"); return false; }
    }
    else snprintf(path, sizeof path, "C:\\WINDOWS\\%s", name);
    dos_vm = new DosVmState;
    if (!dos_vm) { Fail("DOS process state allocation failed"); return false; }
    auto &d = *dos_vm;
    // The settings come from PIFMGR, the way WINOLDAP reads them before it
    // builds the MS-DOS window: the PIF itself, the PIF beside the program,
    // WINDOWS\PIF, _DEFAULT.PIF, or the defaults of the module. PROPPRG
    // carries title, command line, working directory, close on exit and the
    // icon; VID the full screen bit, MEM the memory, TSK the idle sensitivity.
    char program[260], directory[260], parameters[300] = {};
    char pif_directory[260];
    snprintf(d.props_path, sizeof d.props_path, "%s", path);
    Directory(path, pif_directory);
    {
        auto *record = new Win98PifMgr::Record;
        // Started by its name alone ("COMMAND.COM", found on PATH): the PIF
        // is looked for in other places (src/win98_pifmgr.h).
        bool name_alone = command && *command;
        if (name_alone)
        {
            const char *p = command, *end = command;
            if (*p == '"') { ++p; end = p; while (*end && *end != '"') ++end; }
            else while (*end && *end != ' ' && *end != '\t') ++end;
            for (const char *q = p; q < end; ++q)
                if (*q == '\\' || *q == '/' || *q == ':') name_alone = false;
        }
        if (!record || !PifMgrOpenPath(path, *record, name_alone))
        {
            delete record;
            last_error = 2;
            Fail("PIFMGR refused the program");
            return false;
        }
        unsigned char prg[Win98PifMgr::PrgBytes], mem[16], vid[12], tsk[14], win[38];
        if (!Win98PifMgr::GetPrg(*record, prg, sizeof prg, 0)) { delete record; Fail("PIFMGR answered no program group"); return false; }
        Win98PifMgr::GetMem(*record, mem, sizeof mem);
        Win98PifMgr::Get(*record, Win98PifMgr::GroupVid, vid, sizeof vid, 0);
        Win98PifMgr::Get(*record, Win98PifMgr::GroupTsk, tsk, sizeof tsk, 0);
        Win98PifMgr::Get(*record, Win98PifMgr::GroupWin, win, sizeof win, 0);
        d.toolbar = (Win98PifMgr::Detail::Word(win) & 2) != 0; // WIN_TOOLBAR
        d.own_pif = (record->flags & Win98PifMgr::RecordFileNamed) != 0;
        {
            // rcNormalPosition of the WIN group, words 15 to 18.
            const int left = (short)Win98PifMgr::Detail::Word(win + 30), top = (short)Win98PifMgr::Detail::Word(win + 32),
                      right = (short)Win98PifMgr::Detail::Word(win + 34), bottom = (short)Win98PifMgr::Detail::Word(win + 36);
            d.placed = !(Win98PifMgr::Detail::Word(win + 2) & 1) && right > left && bottom > top;
            d.place[0] = left, d.place[1] = top, d.place[2] = right, d.place[3] = bottom;
            // A window closed maximized opens maximized (showCmd, word 10).
            d.place_zoomed = d.placed && Win98PifMgr::Detail::Word(win + 20) == 3;
        }
        d.pif_flags = Win98PifMgr::Detail::Word(prg + Win98PifMgr::PrgFlagsInit);
        d.hotkey = Win98PifMgr::Detail::Word(prg + Win98PifMgr::PrgHotKey);
        DosVmLiveSettings(*record, true);
        snprintf(d.title, sizeof d.title, "%s", reinterpret_cast<const char *>(prg + Win98PifMgr::PrgTitle));
        snprintf(d.icon_file, sizeof d.icon_file, "%s", reinterpret_cast<const char *>(prg + Win98PifMgr::PrgIconFile));
        d.icon_index = Win98PifMgr::Detail::Word(prg + Win98PifMgr::PrgIconIndex);
        d.launch.close_on_exit = (Win98PifMgr::Detail::Word(prg + Win98PifMgr::PrgFlags) & Win98PifMgr::PrgCloseOnExit) != 0;
        // In a machine that ends with its program the window goes with the
        // program, unless the program has a PIF of its own that says
        // otherwise: _DEFAULT.PIF and the defaults of PIFMGR are nobody's
        // choice for this program (src/dos_vm.h).
        if ((windows_console || DosVm::EndsWithProgram()) && !(record->flags & Win98PifMgr::RecordFileNamed)) d.launch.close_on_exit = true;
        d.launch.fullscreen = (Win98PifMgr::Detail::Word(vid) & 0x0100) != 0;
        const unsigned xms_maximum = Win98PifMgr::Detail::Word(mem + 0xe), ems_maximum = Win98PifMgr::Detail::Word(mem + 0xa);
        // XMS "None" leaves the driver with nothing to give, as in Windows.
        d.launch.xms = true;
        d.launch.ems = d.launch.ems && ems_maximum != 0;
        // The memory of a DOS box as Windows gives it (measured with
        // tools/dos_memory_fixture.c, docs/DOS-WINDOW-MEMORY.md): XMS as
        // much as the PIF says, the DPMI host's blocks as much as its DPMI
        // size (0 is Auto: all there is). The machine has room for both, the
        // first megabyte and the host's own tables. Auto is the most the
        // machine has, 64 MB, as Windows 98 offered 65535 KB of XMS for Auto
        // and its DPMI host what the computer had: a DOS extender that wants
        // 32 MB gets them without a PIF.
        unsigned char env_group[0x58] = {};
        Win98PifMgr::Get(*record, Win98PifMgr::GroupEnv, env_group, sizeof env_group, 0);
        const unsigned dpmi_maximum = Win98PifMgr::Detail::Word(env_group + 0x56);
        d.launch.xms_kb = xms_maximum != 0xffff ? xms_maximum : ~0u;
        d.launch.dpmi_kb = dpmi_maximum != 0xffff ? dpmi_maximum : 0;
        // EMS as much as the PIF says; Auto at most 16 MB free.
        d.launch.ems_kb = ems_maximum != 0xffff ? ems_maximum : ~0u;
        {
            const unsigned most = 64;
            const unsigned xms_mb = d.launch.xms_kb != ~0u ? (d.launch.xms_kb + 1023) / 1024 : most;
            const unsigned ems_mb = d.launch.ems && d.launch.ems_kb != ~0u ? (d.launch.ems_kb + 1023) / 1024 : 0;
            const unsigned mb = 2 + xms_mb + ems_mb + (d.launch.dpmi_kb ? (d.launch.dpmi_kb + 1023) / 1024 : most);
            d.launch.memory_mb = mb < 4 ? 4 : mb > most ? most : mb;
        }
        DosVmMachineSettings(*record, prg, mem, vid);
        delete record;
        // What the start in MS-DOS mode runs, should this program end the
        // session for it (RunDosVm): the file it was started by, with the
        // command line it was given.
        if (d.launch.dos_mode && !dos_mode_boot)
        {
            snprintf(dos_mode_program, sizeof dos_mode_program, "%s", path);
            snprintf(dos_mode_command, sizeof dos_mode_command, "%s", command ? command : "");
        }
        // The command line: the program, then the parameters, the program
        // quoted when its path has a space (PIFMGR ).
        const char *line = reinterpret_cast<const char *>(prg + Win98PifMgr::PrgCmdLine);
        unsigned i = 0, n = 0;
        if (line[0] == '"') { for (i = 1; line[i] && line[i] != '"'; ++i) if (n + 1 < sizeof program) program[n++] = line[i]; if (line[i] == '"') ++i; }
        else for (; line[i] && line[i] != ' '; ++i) if (n + 1 < sizeof program) program[n++] = line[i];
        program[n] = 0;
        while (line[i] == ' ') ++i;
        snprintf(parameters, sizeof parameters, "%s", line + i);
        snprintf(directory, sizeof directory, "%s", reinterpret_cast<const char *>(prg + Win98PifMgr::PrgWorkDir));
        if (directory[0] == '"') { unsigned k = 0; for (const char *q = directory + 1; *q && *q != '"'; ++q) directory[k++] = *q; directory[k] = 0; }
        if (!program[0]) { last_error = 2; Fail("The PIF names no program"); return false; }
        // A relative program is relative to the PIF. A path that does not
        // exist is reported missing, as Win98 does; a PIF that still names
        // the drive of another machine has to be corrected.
        char full[260];
        unsigned node = 0;
        char relative[260];
        if (!(strchr(program, ':') || program[0] == '\\')) snprintf(relative, sizeof relative, "%s\\%s", pif_directory, program);
        else snprintf(relative, sizeof relative, "%s", program);
        // A program started by its own name runs itself; the PIF beside it
        // lends only its settings, the way WINOLDAP runs the file
        // CreateProcess named. Only a started PIF names the program (
        // LOEWE.EXE did not start because LOEWE.PIF names C:\GAMES\LOEWE of
        // the old machine).
        const bool started_pif = EndsWith(path, ".PIF");
        // Without a working folder in the PIF the program starts in the
        // current folder of its process, the one CreateProcess gave it: a
        // program started by WinExec or ShellExecute in that of its caller,
        // as in Windows 95 and 98 (tools/dos_title_fixture.c). A program the
        // host starts itself has no caller and starts in its own folder.
        char started_folder[260] = {};
        if (parent_process) snprintf(started_folder, sizeof started_folder, "%s", files.current);
        else if (!started_pif) snprintf(started_folder, sizeof started_folder, "%s", pif_directory);
        bool pif_program_found = !(files.FullPath(relative, full) || files.store.Lookup(full, node));
        if (!started_pif && !(pif_program_found && SameText(full, path)))
        {
            snprintf(full, sizeof full, "%s", path);
            pif_program_found = true;
            parameters[0] = 0;
            if (command && *command)
            {
                const char *p = command;
                if (*p == '"') { ++p; while (*p && *p != '"') ++p; if (*p) ++p; }
                else while (*p && *p != ' ' && *p != '\t') ++p;
                while (*p == ' ' || *p == '\t') ++p;
                snprintf(parameters, sizeof parameters, "%s", p);
            }
            if (!directory[0]) snprintf(directory, sizeof directory, "%s", started_folder);
        }
        if (!pif_program_found)
        {
            last_error = 2;
            char text[400];
            snprintf(text, sizeof text, "The PIF's program %s was not found", program);
            Fail(text);
            return false;
        }
        snprintf(program, sizeof program, "%s", full);
        if (!directory[0] && started_folder[0]) snprintf(directory, sizeof directory, "%s", started_folder);
        else if (!directory[0]) Directory(program, directory);
        else if (!strcmp(directory, ".\\") || !strcmp(directory, ".")) snprintf(directory, sizeof directory, "%s", pif_directory);
        // A program started by its own name keeps the parameters of its
        // command line: without a PIF, with the line of APPS.INF, and with a
        // PIF beside it that names the program itself (the PIF's parameters
        // stay for a start without any).
        const char *tail = command;
        if (tail && *tail == '"') { ++tail; while (*tail && *tail != '"') ++tail; if (*tail) ++tail; }
        else if (tail) while (*tail && *tail != ' ' && *tail != '\t') ++tail;
        while (tail && (*tail == ' ' || *tail == '\t')) ++tail;
        if (((d.pif_flags & (Win98PifMgr::PrgInitNoPif | Win98PifMgr::PrgInitInfSettings)) || (!started_pif && tail && *tail)) &&
            command && *command)
        {
            const char *p = command;
            if (*p == '"') { ++p; while (*p && *p != '"') ++p; if (*p) ++p; }
            else while (*p && *p != ' ' && *p != '\t') ++p;
            while (*p == ' ' || *p == '\t') ++p;
            snprintf(parameters, sizeof parameters, "%s", p);
        }
    }
    {
        char length_check[260];
        if (files.FullPath(directory, length_check) == 0) snprintf(directory, sizeof directory, "%s", length_check);
        else Directory(program, directory);
    }
    // The machine only runs the file: the parameters are for Windows.
    if (windows_console)
    {
        parameters[0] = 0;
        const char *title = initial_title ? initial_title : "";
        const size_t size = strlen(command ? command : "") + 1, title_size = strlen(title) + 1;
        for (auto &s : dos_console_starts)
            if (!s.app)
            {
                s.app = this;
                s.line = new char[size + title_size];
                memcpy(s.line, command ? command : "", size);
                memcpy(s.line + size, title, title_size);
                break;
            }
    }
    // The DOS spellings. The working directory is the PIF's when it exists,
    // otherwise the program's own.
    char dos_program[260], dos_directory[260], program_directory[260];
    if (!DosVmPath(program, dos_program)) { last_error = 2; Fail("The DOS program's path has no DOS spelling"); return false; }
    if (!DosVmPath(directory, dos_directory)) Directory(dos_program, dos_directory);
    Directory(dos_program, program_directory);
    snprintf(d.launch.directory, sizeof d.launch.directory, "%s", dos_directory);
    const char *invoke = SameText(program_directory, dos_directory) ? Leaf(dos_program) : dos_program;
    if (parameters[0]) snprintf(d.launch.command, sizeof d.launch.command, "%s %s", invoke, parameters);
    else snprintf(d.launch.command, sizeof d.launch.command, "%s", invoke);
    // A batch file runs in Windows' COMMAND.COM, as Windows 98 starts one
    // (COMMAND.COM /C): its lines are answered in Windows' words ("Bad
    // command or file name", "Invalid drive specification", and PAUSE's
    // "Press any key to continue . . ."), and the machine's shell, whose commands
    // and answers are DOSBox's ("Illegal command", "Drive L does not
    // exist! You must mount it first", MOUNT), is never seen. COMMAND.COM
    // sets CMDLINE itself. Without the file the machine's shell runs it, and
    // so it does in a game machine, whose states start the batch file over
    // through that shell (the startup keys up to the game, PAUSE included,
    // tools/host_dos_vm.cpp); what it says there is in Windows' words too.
    d.batch = false;
    if (DosVmEndsWith(dos_program, ".BAT") && !DosVm::EndsWithProgram())
    {
        char windows[260], shell[300], full[260];
        DosVmWindowsFolder(windows);
        snprintf(shell, sizeof shell, "%s\\COMMAND.COM", windows);
        unsigned handle = 0, status = 0;
        if (files.FullPath(shell, full) == 0 && !files.Open(full, 1, 3, 3, 0x80, handle, status))
        {
            files.Close(handle);
            d.batch = true;
            snprintf(d.launch.command, sizeof d.launch.command, "%s /C %s%s%s", shell, invoke, parameters[0] ? " " : "",
                     parameters);
        }
    }
    // COMMAND.COM sets CMDLINE for the program it runs: its path and its
    // parameters (Windows 98: CMDLINE=C:\MEMLOW.COM D).
    if (d.via_shell && !d.batch)
    {
        char line[400];
        snprintf(line, sizeof line, "SET CMDLINE=%s%s%s\n", dos_program, parameters[0] ? " " : "", parameters);
        const size_t used = strlen(d.launch.prelude), length = strlen(line);
        if (used + length < sizeof d.launch.prelude) memcpy(d.launch.prelude + used, line, length + 1);
    }
    // MS-DOS mode of COMMAND.COM (Restart in MS-DOS mode runs "Exit To
    // Dos.pif"): Windows has gone, and WIN.COM runs DOSSTART.BAT of the
    // Windows folder, when there is one, in C:\ on a cleared screen, then
    // Windows' own COMMAND.COM in the Windows folder, which shows its banner
    // and the prompt (measured in Windows 98 SE with tools/dos_mode_fixture.c:
    // DOSSTART.BAT found the screen empty, the cursor at the top and the
    // current folder C:\; what it wrote stayed above the banner, and the
    // prompt was C:\WINDOWS>). `exit` ends it, and `win`
    // (DBP_Neo98WindowsAgain); Windows comes back either way, as the host
    // starts it again (RunDosVm, Application::SessionExitToDos). The machine
    // runs the drive's COMMAND.COM, so its answers (`ver`: "Windows 98
    // [Version 4.10.2222]") are Windows' own.
    if (d.launch.dos_mode && SameText(Leaf(dos_program), "COMMAND.COM"))
    {
        char windows[260], batch[300], full[260];
        DosVmWindowsFolder(windows);
        snprintf(batch, sizeof batch, "%s\\DOSSTART.BAT", windows);
        unsigned handle = 0, status = 0;
        const bool start = files.FullPath(batch, full) == 0 && !files.Open(full, 1, 3, 3, 0x80, handle, status);
        if (start) files.Close(handle);
        char lines[700];
        snprintf(lines, sizeof lines, "%s%s%s%scd %s\n", start ? windows : "", start ? "\\COMMAND.COM /C " : "",
                 start ? batch : "", start ? "\n" : "", windows + 2);
        const size_t used = strlen(d.launch.prelude), length = strlen(lines);
        if (used + length < sizeof d.launch.prelude) memcpy(d.launch.prelude + used, lines, length + 1);
        snprintf(d.launch.command, sizeof d.launch.command, "%s\\COMMAND.COM", windows);
        snprintf(d.launch.directory, sizeof d.launch.directory, "%.2s\\", windows);
    }
    // COMMAND.COM is Windows' own, the file the PIF names (the MS-DOS
    // Prompt's C:\WINDOWS\COMMAND.COM), as in MS-DOS mode: its prompt, its
    // commands and its answers are Windows 98's ("Bad command or file
    // name", "Invalid drive specification", DIR's lines), not the DOS
    // machine's shell's ("Illegal command", "Drive D does not exist! You
    // must mount it first"). It runs by its full path: by its name alone
    // the shell would take its own COMMAND of drive Z:.
    //
    // DOSKEY in the MS-DOS Prompt: the up and down arrows bring back the
    // lines typed before, F7 lists them. Windows 98 has it only where
    // AUTOEXEC.BAT loads it, and a DOS window of Neo98 runs no AUTOEXEC.BAT
    // of the session; a prompt without it is the first thing missed. It is
    // loaded quietly before COMMAND.COM, as AUTOEXEC.BAT would, for a
    // COMMAND.COM that stays (not /C, which runs a line and ends), not in
    // MS-DOS mode, whose AUTOEXEC.BAT and DOSSTART.BAT are the user's.
    else if (SameText(Leaf(dos_program), "COMMAND.COM"))
    {
        if (parameters[0]) snprintf(d.launch.command, sizeof d.launch.command, "%s %s", dos_program, parameters);
        else snprintf(d.launch.command, sizeof d.launch.command, "%s", dos_program);
        bool once = false;
        for (const char *p = parameters; *p; ++p)
            if (*p == '/' && (p[1] == 'c' || p[1] == 'C') && (!p[2] || p[2] == ' ' || p[2] == '\t')) once = true;
        char windows[260], doskey[300], full[260];
        DosVmWindowsFolder(windows);
        snprintf(doskey, sizeof doskey, "%s\\COMMAND\\DOSKEY.COM", windows);
        unsigned handle = 0, status = 0;
        if (!once && files.FullPath(doskey, full) == 0 && !files.Open(full, 1, 3, 3, 0x80, handle, status))
        {
            files.Close(handle);
            char line[320];
            snprintf(line, sizeof line, "%s >NUL\n", doskey);
            const size_t used = strlen(d.launch.prelude), length = strlen(line);
            if (used + length < sizeof d.launch.prelude) memcpy(d.launch.prelude + used, line, length + 1);
        }
    }
    // The DOS keyboard layout follows the layout of the session, by the
    // language of its layout handle; DOSBox's names for them.
    {
        static const struct { unsigned language; const char *layout; } layouts[] = {
            {0x407, "gr"}, {0x409, "us"}, {0x809, "uk"}, {0x40c, "fr"}, {0x80c, "be"}, {0x410, "it"}, {0x40a, "sp"}, {0x80a, "la"},
            {0x413, "nl"}, {0x807, "sg"}, {0x41d, "sv"}, {0x414, "no"}, {0x406, "dk"}, {0x40b, "su"}, {0x816, "po"},
            {0x416, "br"}, {0x405, "cz"}, {0x415, "pl"}, {0x40e, "hu"}, {0x419, "ru"}};
        unsigned language = keyboard_layout_state.entries[0].layout & 0xffff;
        // The Russian one has the Latin letters too and its own keys to change
        // between them, as KEYB.COM's.
        for (unsigned i = 0; i < keyboard_layout_state.count; ++i)
            if ((keyboard_layout_state.entries[i].layout & 0xffff) == 0x419) language = 0x419;
        for (const auto &entry : layouts)
            if (entry.language == language) snprintf(d.launch.keyboard_layout, sizeof d.launch.keyboard_layout, "%s", entry.layout);
    }
    if (!ConfigureMemory()) return false;
    // The process runs no x86 code: its thread is the native loop of
    // RunDosVm, the DOS program runs in the machine. It still needs guest
    // memory, because USER, GDI and the kernel of the port keep the records
    // of a process there, so it gets an address space without a processor
    // (CpuBackend::None, src/x86_address_space.h). The fixed stack, the gate
    // region, the LDT and the page of GDT, TEB and PEB are reserved as
    // Application::Start reserves them, so the heap search cannot take them
    // and a processor finds them free when the process gets one
    // (AttachProcessor below).
    if (!Check(CreateCpu(CpuBackend::None, cpu, "dos-process"))) return false;
    if (!Map(0x0fe00000, 0x200000, 3) || !Map(GateBase, GateRegionBytes, 3) || !Map(Win16LdtBase, Win16LdtBytes, 3) ||
        !Map(SystemPageBase, SystemPageBytes, 3) || !MapProcessHeap())
        return false;
    JoinSession();
    // The TEB and the process records are memory the native kernel reads
    // for this process as for any other.
    const unsigned teb = MainTeb;
    Write32(teb, 0xffffffff);
    Write32(teb + 4, 0x10000000);
    Write32(teb + 8, 0x0fe00000);
    Write32(teb + 0x18, teb);
    Write32(teb + 0x1c, 0xffff0001);
    Write32(teb + 0x2c, teb + 0x88);
    threads[0].id = AllocateThreadIdentity();
    if (!threads[0].id) { Fail("Global thread identity capacity exhausted"); return false; }
    Write32(teb + 0x20, process_id);
    Write32(teb + 0x24, threads[0].id);
    threads[0].app = this;
    threads[0].keyboard_layout = keyboard_layout_state.entries[0].layout;
    User::SetKeyboardLanguage(keyboard_layout_state.entries[0].layout);
    InitializeThreadControl(0);
    if (!InitializeProcessDatabase()) { Fail("Process database allocation failed"); return false; }
    Write32(teb + 0x30, process_database);
    modules[0].kind = 5;
    modules[0].handle = 0;
    modules[0].bound = true;
    snprintf(modules[0].path, sizeof modules[0].path, "%s", path);
    command_line = String(command ? command : path);
    crt_data = Allocate(64);
    if (crt_data) Write32(crt_data, command_line);
    if (!InitializeProcessEnvironment()) { Fail("Process environment allocation failed"); return false; }
    if (!InitializeArguments() || !InitializeNls() || !InitializeThreadCrt()) return false;
#ifdef NEO98_RUNTIME_CONTENT
    // USER creates its first MS Sans Serif font before the stock objects.
    // Release hosts must have read the installed catalogue by then.
    LoadInstalledFonts();
#endif
    if (!User::Initialize()) { Fail("Native USER initialization failed"); return false; }
    if (!User::AttachProcess(process_id, this)) { Fail("Desktop process capacity exhausted"); return false; }
    user_initialized = true;
    User::BindTask(process_id, threads[0].id);
    if (!InitializeUserProviders(0x400)) return false; // WINOLDAP is a 4.0 module
    if (!InstallStockFonts()) return false;
    const unsigned colors[] = {0xffffff, 0xc0c0c0, 0x808080, 0x404040, 0};
    for (unsigned i = 0; i < 5; ++i) stock[i] = Gdi::CreateSolidBrush(colors[i]);
    stock[15] = Gdi::DefaultPalette();
    stock[5] = Gdi::CreateNullBrush();
    stock[6] = Gdi::CreatePen(0, 0, 0xffffff);
    stock[7] = Gdi::CreatePen(0, 0, 0);
    stock[8] = Gdi::CreatePen(5, 0, 0);
    LoadDesktopWallpaper();
    // The scheduler saves and restores the context of every thread; the
    // address space answers with an empty one.
    auto &thread = threads[0];
    thread.fiber = NewThreadFiber();
    if (!thread.fiber || !Check(cpu->NewContext(thread.context)) || !Check(cpu->Save(thread.context)) ||
        !thread.fiber->Start([](void *p) { static_cast<Application *>(p)->RunDosVm(); }, this))
    {
        Fail("Execution fiber allocation failed");
        return false;
    }
    if (log)
    {
        char text[700];
        snprintf(text, sizeof text, "DOSVM program %s command=\"%s\" directory=\"%s\" title=\"%s\" close=%u fullscreen=%u xms=%u ems=%u memory=%u",
                 path, d.launch.command, d.launch.directory, d.title, d.launch.close_on_exit ? 1u : 0u,
                 d.launch.fullscreen ? 1u : 0u, d.launch.xms ? 1u : 0u, d.launch.ems ? 1u : 0u, d.launch.memory_mb);
        log(text);
    }
    return true;
}

// The processor of the DOS process. The MS-DOS window is a Windows task
// under Win98 (WINOLDAP), and the property sheet its Properties and Font
// buttons open is COMCTL32's (PifPropertySheet, src/x86_pif_pages.cpp):
// loading COMCTL32 runs its DllMain, and its tab control and trackbars run
// as x86 code. The first x86 module the process loads therefore brings the
// processor and the x86 surroundings of a PE process without an image, the
// ones Application::Start builds: the gate region with its trap bytes and
// hooks, GDT, LDT, segment registers and the fixed stack. The engine is
// Unicorn, as for Win16: the pages of the address space go over by copy and
// the caller bytes (session blocks, DIB bits) by MapHost at any host
// address, which FEXCore can share only at the offset of its own 16-KiB
// pages, one source per host page; reservations of
// the shared arena, where DIB bits lie, are exact to 4 KiB. A process of another kind without a processor does
// not exist; asking for one there is a fault of the port.
bool Application::AttachProcessor()
{
    if (HasProcessor()) return true;
    if (!dos_vm || !cpu) { Fail("x86 module in a process without a processor"); return false; }
#if !defined(__APPLE__) && !defined(__linux__)
    // Unicorn aborts when its code-cache allocation fails, so refuse early.
    if (!neo98_jit_free_slots()) { Fail("No free translation cache slot for another x86 engine"); return false; }
#endif
    Cpu *space = cpu, *processor = nullptr;
    const auto backend = ProcessCpuBackend() == CpuBackend::Native ? CpuBackend::Native : CpuBackend::Unicorn;
    if (!Check(CreateCpu(backend, processor, "dos-process-x86-module"))) return false;
    // The CPUID answer comes from a page of its own before the pages of the
    // process arrive, as in Application::Start.
    cpu = processor;
    if (!InitializeCpuDescription() || !InitializeFpu() || !Check(CopyAddressSpace(*space, *processor)))
    {
        cpu = space;
        delete processor;
        return false;
    }
    for (auto &t : threads)
        if (t.context) { space->FreeContext(t.context); t.context = nullptr; }
    delete space;
    constexpr unsigned Gates = GateBase, Exit = 0x7000ffe0; // the gate region and exit gate of x86_app.cpp
    {
        static unsigned char trap[65536];
        memset(trap, 0xf4, sizeof trap);
        for (unsigned offset = 0; offset < GateRegionBytes; offset += sizeof trap) Store(Gates + offset, trap, sizeof trap);
        Protect(Gates, GateRegionBytes, 5);
    }
    const unsigned long long teb = MainTeb;
    const unsigned long long descriptors[] = {
        0, 0x00cf9a000000ffffull, 0x00cf92000000ffffull,
        0xfffull | ((teb & 0xffffff) << 16) | (0x93ull << 40) | (0x40ull << 48) | ((teb >> 24) << 56),
        (unsigned long long)(Win16LdtBytes - 1) | ((unsigned long long)(Win16LdtBase & 0xffffff) << 16) |
            (0x82ull << 40) | ((unsigned long long)(Win16LdtBase >> 24) << 56)};
    Store(SystemPageBase, descriptors, sizeof descriptors);
    DescriptorTable gdt;
    gdt.base = SystemPageBase;
    gdt.limit = (3 + ThreadCapacity) * 8 - 1;
    Check(cpu->SetWide(Reg::Gdtr, &gdt));
    DescriptorTable ldt;
    ldt.base = Win16LdtBase;
    ldt.limit = Win16LdtBytes - 1;
    Check(cpu->SetWide(Reg::Ldtr, &ldt));
    Register(Reg::Cr0, 1);
    Register(Reg::Cs, 8);
    const int segments[] = {Reg::Ds, Reg::Es, Reg::Ss, Reg::Gs};
    for (int reg : segments) Register(reg, 16);
    Register(Reg::Fs, 24);
    Check(cpu->SetGateHook(Gates, Gates + GateRegionBytes - 1, Gate, this));
    Check(cpu->SetFaultHook(MemoryFaultHook, this));
    AddSliceHook();
    Check(cpu->SetInterruptHook(GuestInterrupt, this));
    Check(cpu->SetPortHooks(GuestPortInput, GuestPortOutput, this));
    Register(Reg::Esp, 0x0fffe000);
    Write32(0x0fffe000, Exit);
    Register(Reg::Eflags, 2);
    // Every thread starts from this state; the DOS process has one.
    for (auto &t : threads)
        if (t.fiber && (!Check(cpu->NewContext(t.context)) || !Check(cpu->Save(t.context)))) return false;
    if (log)
    {
        char text[120];
        snprintf(text, sizeof text, "DOSVM processor attached process=%u", process_id);
        log(text);
    }
    return state != Failed;
}

// The caption: "<title>", "<title> - <PROGRAM>" while the prompt runs a
// program of its own, "Finished - <title>" after the end.
void Application::DosVmTitle()
{
    auto &d = *dos_vm;
    if (d.paste_unended) return;
    char text[120];
    if (d.finished) snprintf(text, sizeof text, "Finished - %s", d.title);
    else if (d.closing) snprintf(text, sizeof text, "Closing - %s", d.title);
    else if (d.running[0] && strcmp(d.running, "DOSBOX") && strcmp(d.running, "NEO98END") &&
             !(d.batch && !strcmp(d.running, "COMMAND")) &&
             (d.via_shell || !d.launch.command[0] || !SamePrefix(d.running, Leaf(d.launch.command), strlen(d.running))))
        snprintf(text, sizeof text, "%s - %s", d.title, d.running);
    else snprintf(text, sizeof text, "%s", d.title);
    // Mark and Scroll of the system menu put their name in front, as
    // WINOLDAP does ("Mark - MS-DOS Prompt", "Scroll - MS-DOS Prompt"), and
    // so does a paste while it types ("Paste - MS-DOS Prompt").
    const bool selecting = (d.marking || d.quickedit) && d.mouse_selection && (d.selected || d.selecting);
    if (!d.finished && (d.marking || d.scrolling || d.pasting || selecting))
    {
        char mode[sizeof text];
        snprintf(mode, sizeof mode, "%s - %s",
                 d.scrolling ? "Scroll" : selecting ? "Select" : d.marking ? "Mark" : "Paste", text);
        memcpy(text, mode, sizeof text);
    }
    if (!strcmp(text, d.shown_title) || !d.window) return;
    snprintf(d.shown_title, sizeof d.shown_title, "%s", text);
    // WINOLDAP sets it with SetWindowText: WM_SETTEXT goes through the
    // window's procedure, so a program that subclassed the window (a shell
    // that draws the caption itself) sees the new title.
    const unsigned title = String(text);
    if (!title) { User::SetWindowText(d.window, text); return; }
    const unsigned arguments[] = {d.window, title};
    Api("SetWindowTextA", arguments);
    Free(title);
}

// The button images: bitmap 4 of WINOA386.MOD, RLE4 with a 16 colour
// palette, composed on the button face colour into 128x16 XRGB pixels.
// Without the module, or without the bitmap, the window has no toolbar.
unsigned char *Application::DosVmWoaModule(unsigned &size)
{
    unsigned handle = 0, status = 0, done = 0;
    size = 0;
    if (files.Open("C:\\WINDOWS\\SYSTEM\\WINOA386.MOD", 1, 3, 3, 0x80, handle, status)) return nullptr;
    unsigned char *module = nullptr;
    bool ok = !files.Size(handle, size) && size >= 64 && size <= (1u << 20);
    if (ok) { module = new unsigned char[size]; ok = module && !files.Read(handle, module, size, done) && done == size; }
    files.Close(handle);
    if (!ok) { delete[] module; return nullptr; }
    return module;
}
bool Application::DosVmLoadToolbar()
{
    auto &d = *dos_vm;
    if (!d.toolbar || d.toolbar_images) return d.toolbar_images != nullptr;
    unsigned size = 0;
    unsigned char *module = DosVmWoaModule(size);
    bool ok = module != nullptr;
    unsigned offset = 0, bytes = 0, error = 0;
    Win98Ne::Image image;
    if (ok) ok = image.Parse(module, size, error) && image.ResourceAt(0x8002, 0x8004, nullptr, offset, bytes) && bytes >= 40 + 64;
    if (ok)
    {
        const unsigned char *b = module + offset;
        const unsigned header = b[0] | b[1] << 8, width = b[4] | b[5] << 8, height = b[8] | b[9] << 8,
                       bits = b[14] | b[15] << 8, compression = b[16] | b[17] << 8;
        ok = header == 40 && width == ToolbarImageWidth && height == ToolbarImageHeight && bits == 4 && compression == 2;
        if (ok)
        {
            unsigned palette[16];
            for (unsigned i = 0; i < 16; ++i) palette[i] = b[40 + 4 * i] | b[41 + 4 * i] << 8 | b[42 + 4 * i] << 16;
            d.toolbar_images = new unsigned[ToolbarImageWidth * ToolbarImageHeight];
            for (unsigned i = 0; i < ToolbarImageWidth * ToolbarImageHeight; ++i) d.toolbar_images[i] = 0xc0c0c0;
            const unsigned char *p = b + 40 + 64, *end = module + offset + bytes;
            unsigned x = 0, y = 0;
            auto put = [&](unsigned v) {
                if (x < width && y < height && v != 8) d.toolbar_images[(height - 1 - y) * width + x] = palette[v];
                ++x;
            };
            while (p + 1 < end && y < height)
            {
                const unsigned n = p[0], c = p[1];
                p += 2;
                if (n)
                    for (unsigned k = 0; k < n; ++k) put(k & 1 ? c & 15 : c >> 4);
                else if (c == 0) { x = 0; ++y; }
                else if (c == 1) break;
                else if (c == 2) { if (p + 1 < end) { x += p[0]; y += p[1]; } p += 2; }
                else
                {
                    for (unsigned k = 0; k < c && p + k / 2 < end; ++k) put(k & 1 ? p[k / 2] & 15 : p[k / 2] >> 4);
                    p += (c + 1) / 2;
                    if ((c + 1) / 2 & 1) ++p;
                }
            }
        }
    }
    if (log)
    {
        char text[160];
        snprintf(text, sizeof text, "DOSVM toolbar images=%u module=%u resource=%u bytes=%u", d.toolbar_images ? 1u : 0u, size, offset, bytes);
        log(text);
    }
    delete[] module;
    return d.toolbar_images != nullptr;
}

// A string of WINOA386.MOD (the string tables of the module).
static bool WoaString(const Win98Ne::Image &image, const unsigned char *module, unsigned id, char *out, unsigned capacity)
{
    unsigned offset = 0, bytes = 0;
    out[0] = 0;
    if (!image.ResourceAt(0x8006, 0x8000 | ((id >> 4) + 1), nullptr, offset, bytes)) return false;
    const unsigned char *p = module + offset, *end = p + bytes;
    for (unsigned i = 0; i < (id & 15) && p < end; ++i) p += 1 + *p;
    if (p >= end || !*p || p + 1 + *p > end || *p >= capacity) return false;
    memcpy(out, p + 1, *p);
    out[*p] = 0;
    return true;
}

// The question of Close while a program runs: string 260 of WINOA386.MOD,
// its help text 1284 (0x400 + 260) and the question 2308 (0x800 + 260), a
// "+" before a string marking that more follows. Windows 95 and 98 show the
// three (tools/dos_title_fixture.c); without the module, the same English.
void Application::DosVmCloseQuestion(char *out, unsigned capacity)
{
    static const char fallback[] =
        "Windows cannot shut down this program automatically.  It is recommended that you exit the program with its "
        "quit or exit command.\n\nIf the program consistently encounters problems, click the Start button, then select "
        "Help, Troubleshooting, and 'If you have trouble running MS-DOS programs'.\n\nDo you wish to terminate this "
        "program now and lose any unsaved information in the program?";
    snprintf(out, capacity, "%s", fallback);
    unsigned size = 0, error = 0;
    unsigned char *module = DosVmWoaModule(size);
    Win98Ne::Image image;
    if (module && image.Parse(module, size, error))
    {
        char part[3][256];
        if (WoaString(image, module, 260, part[0], sizeof part[0]) && WoaString(image, module, 1284, part[1], sizeof part[1]) &&
            WoaString(image, module, 2308, part[2], sizeof part[2]))
            snprintf(out, capacity, "%s%s%s", part[0] + (part[0][0] == '+'), part[1] + (part[1][0] == '+'),
                     part[2] + (part[2][0] == '+'));
    }
    delete[] module;
}

// A string of WINOA386.MOD by its number; without the module, `fallback`.
void Application::DosVmWoaText(unsigned id, const char *fallback, char *out, unsigned capacity)
{
    snprintf(out, capacity, "%s", fallback);
    unsigned size = 0, error = 0;
    unsigned char *module = DosVmWoaModule(size);
    Win98Ne::Image image;
    char text[512];
    if (module && image.Parse(module, size, error) && WoaString(image, module, id, text, sizeof text))
        snprintf(out, capacity, "%s", text + (text[0] == '+'));
    delete[] module;
}

// WINOLDAP's box for a program Windows ends: "This program has performed an
// illegal operation and will be terminated." with "  Quit all programs, and
// then restart your computer." (strings 299 and 300 of WINOA386.MOD), the
// help text of its dialog 5, OK and Details>>; the details name the reason
// (306 an invalid instruction, 307 an invalid page, 308 a general
// protection fault, 309 another), the place and "None" for the interrupts
// in service. Measured in Windows 98 SE with tools/dos_dpmi_api_fixture.c
// (endZ, endT, endF): a DPMI client that ends by INT 21h AH=00h or INT 20h
// in protected mode or faults without a handler.
void Application::DosVmIllegalBox(unsigned reason, const char *place)
{
    auto &d = *dos_vm;
    unsigned size = 0, error = 0, offset = 0, bytes = 0;
    unsigned char *module = DosVmWoaModule(size);
    Win98Ne::Image image;
    if (!module || !image.Parse(module, size, error) || !image.ResourceAt(0x8005, 0x8005, nullptr, offset, bytes) ||
        offset + bytes > size)
    {
        delete[] module;
        return;
    }
    char first[160] = {}, second[128] = {};
    WoaString(image, module, 299, first, sizeof first);
    WoaString(image, module, 300, second, sizeof second);
    snprintf(d.illegal_text, sizeof d.illegal_text, "%s%s", first, second);
    if (!WoaString(image, module, reason >= 306 && reason <= 309 ? reason : 309, d.illegal_why, sizeof d.illegal_why))
        d.illegal_why[0] = 0;
    snprintf(d.illegal_at, sizeof d.illegal_at, "%s", place ? place : "");
    // The title is the program's, as the window names it after "Finished - "
    // or the PIF's title.
    snprintf(d.illegal_title, sizeof d.illegal_title, "%s", d.title);
    auto *converted = new (std::nothrow) unsigned char[4 * bytes + 64];
    unsigned length = 0;
    const bool ok = converted && ConvertDialogTemplate(module + offset, bytes, converted, 4 * bytes + 64, length);
    delete[] module;
    if (!ok) { delete[] converted; return; }
    if (log)
    {
        char text[200];
        snprintf(text, sizeof text, "DOSVM illegal operation box reason=%u at %s", reason, d.illegal_at);
        log(text);
    }
    const unsigned hwnd = CreateDialogTemplate(converted, length, d.window, DosIllegalBoxToken, 0, true);
    delete[] converted;
    if (hwnd) RunModal(hwnd);
}
unsigned Application::DosVmIllegalBoxMessage(unsigned hwnd, unsigned message, unsigned wp, unsigned lp)
{
    (void)lp;
    if (!dos_vm) return 0;
    auto &d = *dos_vm;
    const auto set = [&](unsigned window, const char *text) {
        const unsigned guest = String(text);
        if (!guest) return;
        Send(window, 0xc, 0, guest);
        Free(guest);
    };
    if (message == 0x110) // WM_INITDIALOG
    {
        set(hwnd, d.illegal_title);
        set(User::GetDlgItem(hwnd, 3), d.illegal_text);
        set(User::GetDlgItem(hwnd, 6), d.illegal_why);
        set(User::GetDlgItem(hwnd, 7), d.illegal_at);
        // No faulting component: the line stays, without its text.
        set(User::GetDlgItem(hwnd, 9), "");
        set(User::GetDlgItem(hwnd, 8), "");
        return 1;
    }
    if (message != 0x111) return 0; // WM_COMMAND
    const unsigned id = wp & 0xffff;
    if (id == 1 || id == 2)
    {
        unsigned arguments[] = {hwnd, 1};
        Api("EndDialog", arguments);
        return 1;
    }
    if (id == 5) // Details>>: the box grows down to the mark below the lines.
    {
        DosVmIllegalBoxDetails(hwnd);
        return 1;
    }
    return 0;
}

// Details>>: the box grows down to its mark (control 11), the top of the mark
// its new bottom edge (171 to 256 pixels high in Windows 98 SE); the button
// stays as it is.
void Application::DosVmIllegalBoxDetails(unsigned hwnd)
{
    const unsigned memory = Allocate(32);
    if (!memory) return;
    const unsigned mark = User::GetDlgItem(hwnd, 11);
    unsigned window_arguments[] = {hwnd, memory}, mark_arguments[] = {mark, memory + 16};
    Api("GetWindowRect", window_arguments);
    Api("GetWindowRect", mark_arguments);
    const unsigned left = Read32(memory), top = Read32(memory + 4), right = Read32(memory + 8);
    const unsigned bottom = Read32(memory + 20);
    if (mark && bottom > top)
    {
        unsigned position[] = {hwnd, 0, 0, 0, right - left, bottom - top, 6}; // SWP_NOMOVE | SWP_NOZORDER
        Api("SetWindowPos", position);
    }
    Free(memory);
}

// The system menu WINOLDAP gives the window when it makes it: "&Close" of
// its own strings in place of USER's (without Alt+F4, which goes to the DOS
// program), then the Edit popup of its menu 500 (Mark E002h, Copy E000h,
// Paste E001h, Scroll E004h), "&Toolbar" (E00Eh, checked while the strip
// shows), a separator and "&Properties" (E005h), every text from
// WINOA386.MOD. Measured in Windows 95 OSR2 and Windows 98 SE.
void Application::DosVmSystemMenu()
{
    auto &d = *dos_vm;
    unsigned size = 0, error = 0;
    unsigned char *module = DosVmWoaModule(size);
    Win98Ne::Image image;
    if (!module || !image.Parse(module, size, error)) { delete[] module; return; }
    const unsigned get[] = {d.window, 0};
    const unsigned menu = Api("GetSystemMenu", get);
    char text[256];
    auto string = [&](const char *value) { return String(value); };
    if (menu && WoaString(image, module, 0xf060, text, sizeof text))
    {
        const unsigned label = string(text);
        const unsigned modify[] = {menu, 0xf060, 0, 0xf060, label};
        if (label) Api("ModifyMenuA", modify);
        Free(label);
    }
    unsigned offset = 0, bytes = 0;
    const unsigned popup = Api("CreatePopupMenu", get);
    if (menu && popup && image.ResourceAt(0x8004, 0x81f4, nullptr, offset, bytes) && bytes > 4)
    {
        // A menu template of Windows 3: a header of two words, then per
        // item its flags, its id and its text; MF_END (80h) ends it.
        const unsigned char *p = module + offset + 4, *end = module + offset + bytes;
        while (p + 4 <= end)
        {
            const unsigned flags = p[0] | p[1] << 8, id = p[2] | p[3] << 8;
            p += 4;
            const unsigned char *zero = p;
            while (zero < end && *zero) ++zero;
            if (zero >= end) break;
            const unsigned label = string(reinterpret_cast<const char *>(p));
            const unsigned append[] = {popup, flags & ~0x80u, id, label};
            if (label) Api("AppendMenuA", append);
            Free(label);
            p = zero + 1;
            if (flags & 0x80) break;
        }
        if (WoaString(image, module, 0xe009, text, sizeof text))
        {
            const unsigned label = string(text);
            const unsigned append[] = {menu, 0x10, popup, label}; // MF_POPUP
            if (label) Api("AppendMenuA", append);
            Free(label);
        }
    }
    if (menu && WoaString(image, module, 0xe00e, text, sizeof text))
    {
        const unsigned label = string(text);
        const unsigned append[] = {menu, d.Strip() ? 8u : 0u, 0xe00e, label}; // MF_CHECKED
        if (label) Api("AppendMenuA", append);
        Free(label);
    }
    if (menu && WoaString(image, module, 0xe005, text, sizeof text))
    {
        const unsigned separator[] = {menu, 0x800, 0, 0};
        Api("AppendMenuA", separator);
        const unsigned label = string(text);
        const unsigned append[] = {menu, 0, 0xe005, label};
        if (label) Api("AppendMenuA", append);
        Free(label);
    }
    delete[] module;
}

// Before the system menu opens, WINOLDAP sets its items: Copy only with a
// marked block, Paste only with text on the clipboard and the window in a
// text mode, Mark only in a text mode, Scroll only while the window shows
// less than the screen (here it always shows the whole of it), Toolbar
// checked while the strip shows.
void Application::DosVmMenuStates()
{
    auto &d = *dos_vm;
    const unsigned get[] = {d.window, 0};
    const unsigned menu = Api("GetSystemMenu", get);
    if (!menu) return;
    const bool text = d.text_columns && d.text_rows;
    const unsigned format[] = {1};
    const bool clipboard = Api("IsClipboardFormatAvailable", format) != 0;
    auto enable = [&](unsigned id, bool on) { const unsigned a[] = {menu, id, on ? 0u : 1u}; Api("EnableMenuItem", a); };
    enable(0xe000, d.selected);
    enable(0xe001, clipboard && text);
    enable(0xe002, text);
    enable(0xe004, false);
    const unsigned check[] = {menu, 0xe00e, d.Strip() ? 8u : 0u};
    Api("CheckMenuItem", check);
}

// The toolbar on and off from the system menu: the strip shows or goes and
// the window keeps its client area for the picture (WINOLDAP flips
// the WIN_TOOLBAR bit of its settings in memory; the PIF stays as it is).
void Application::DosVmToggleToolbar()
{
    auto &d = *dos_vm;
    const int before = d.Strip();
    d.toolbar = !d.Strip();
    if (d.toolbar) DosVmLoadToolbar();
    d.asked_height += d.Strip() - before; // the text keeps its part of the window
    d.client_width = d.client_height = 0; // the frame fits the strip again
    DosVmScale();
    DosVmFontBox();
    DosVmMenuStates();
    DosVmLayout();
    if (d.window) User::InvalidateRect(d.window, nullptr, false);
}

// The window: created through the same path a program's CreateWindowExA
// takes, so USER sees an ordinary top-level window of this thread.
bool Application::DosVmCreateWindow()
{
    auto &d = *dos_vm;
    DosVmLoadToolbar();
    if(!InitializeImageResources()) {Fail("DOS window cursor resources could not be initialized");return false;}
    unsigned fields[12] = {48};
    if (!User::GetNativeClassInfo(0, "tty", fields) && !User::RegisterClass("tty", TtyProcedure, 0, 0, 0))
    {
        Fail("The tty window class could not be registered");
        return false;
    }
    unsigned grab_fields[12] = {48};
    if (!User::GetNativeClassInfo(0, "ttyGrab", grab_fields) && !User::RegisterClass("ttyGrab", GrabProcedure, 0, 0, 0))
    {
        Fail("The ttyGrab window class could not be registered");
        return false;
    }
    // The size the window is asked first: the one USER makes for
    // CW_USEDEFAULT, three quarters of the work area (at least 492 wide,
    // 18 less high), with the toolbar below the caption. The picture makes
    // it smaller (DosVmScale), never larger.
    {
        Gdi::RECT work = {0, 0, (int)ScreenWidth, (int)ScreenHeight};
        User::WorkArea(&work);
        d.asked_width = (work.right - work.left) * 3 / 4;
        if (d.asked_width < 492) d.asked_width = 492;
        d.asked_height = (work.bottom - work.top) * 3 / 4 - 18 + d.Strip();
        d.resized = false;
        d.auto_rows = d.launch.lines;
    }
    Gdi::RECT frame = {0, 0, d.asked_width, d.asked_height};
    const unsigned klass = String("tty"), title = String(d.title);
    if (!klass || !title) { Fail("DOS window strings could not be allocated"); return false; }
    snprintf(d.shown_title, sizeof d.shown_title, "%s", d.title);
    // Every MS-DOS window takes the place USER gives CW_USEDEFAULT, in the
    // one sequence of default places all windows of the top level take
    // (measured in Windows 98 SE with tools/dos_window_fixture.c, "place":
    // windows of a program and MS-DOS windows started between them opened at
    // 0, 22, 44, 66, 88 and from 0 again, a second MS-DOS window too). Before,
    // a second one cascaded from 64,55 by a place of its own. A program
    // whose PIF kept the window's place opens there, at that size, the font
    // Auto chosen for it ("win": 40,30,452,289 kept and taken again).
    unsigned x = 0x80000000u, y = 0x80000000u;
    if (d.placed)
    {
        const auto origin = User::WorkspaceOrigin(); // as GetWindowPlacement counts
        x = (unsigned)(d.place[0] + origin.x);
        y = (unsigned)(d.place[1] + origin.y);
        frame = {0, 0, d.place[2] - d.place[0], d.place[3] - d.place[1]};
        d.asked_width = frame.right;
        d.asked_height = frame.bottom;
        d.resized = true;
    }
    // WS_EX_ACCEPTFILES: WINOLDAP accepts files dropped on its window
    // (DragAcceptFiles) and types the first one's name (WM_DROPFILES).
    const unsigned arguments[] = {0x10, klass, title, WindowStyle, x, y,
                                  (unsigned)(frame.right - frame.left), (unsigned)(frame.bottom - frame.top), 0, 0, 0, 0};
    d.window = CreateWindow(arguments);
    Free(klass);
    Free(title);
    if (!d.window) { Fail("The MS-DOS window could not be created"); return false; }
    // The text area below the toolbar, as WINOLDAP's "ttyGrab".
    {
        Gdi::RECT client = {};
        User::GetClientRect(d.window, &client);
        const int strip = d.Strip();
        const unsigned grab_class = String("ttyGrab"), grab_title = String("");
        if (!grab_class || !grab_title) { Fail("DOS window strings could not be allocated"); return false; }
        const unsigned grab_arguments[] = {GrabExStyle, grab_class, grab_title, GrabStyle, 0, (unsigned)strip,
                                           (unsigned)client.right, (unsigned)(client.bottom > strip ? client.bottom - strip : 0),
                                           d.window, 0, 0, 0};
        d.grab = CreateWindow(grab_arguments);
        Free(grab_class);
        Free(grab_title);
        if (!d.grab) { Fail("The text area of the MS-DOS window could not be created"); return false; }
    }
    DosVmSystemMenu();
    // The icon the shell shows for the PIF: PIFMGR.DLL at the PIF's index,
    // index 0 the MS-DOS icon, through the same extraction the shell uses.
    // ExtractIconEx packs the small size into the high word.
    {
        const char *file = d.icon_file[0] ? d.icon_file : "C:\\WINDOWS\\SYSTEM\\PIFMGR.DLL";
        unsigned large = 0, small = 0;
        ShellExtractIconPair(file, d.icon_index, (16u << 16) | 32u, (16u << 16) | 32u, 0, large, small);
        if (large) User::SetWindowIcon(d.window, true, large);
        if (small) User::SetWindowIcon(d.window, false, small);
    }
    // The shortcut key of the Program page, as the shell sets it on the
    // window of a program started from a PIF or a link.
    if (d.hotkey) Send(d.window, 0x32, d.hotkey, 0); // WM_SETHOTKEY
    // Run of the Program page: flPrgInit 0x1 minimized. Maximized is the
    // largest window, which for the MS-DOS window is the one it has.
    ShowWindow(d.window, (d.pif_flags & 1) && !d.launch.fullscreen ? 7 : d.place_zoomed && !d.launch.fullscreen ? 3 : 5);
    NoteDosWindow(d.window, d.Strip());
    // Under a host that keeps DOS windows the PIF's "full screen" starts in
    // the window; Alt+Enter takes the whole display from there.
    if (d.launch.fullscreen && HostKeepsDosWindows())
    {
        if (log) log("DOSVM fullscreen=0 (the host keeps DOS sessions in their windows)");
    }
    else if (d.launch.fullscreen) DosVmFullscreen(true);
    return true;
}

// The TrueType face of MS-DOS windows, as PIFMGR.DLL of Windows 95 and of
// Windows 98 finds it. The name it carries is "Courier New". When Windows has
// its extension (SystemParametersInfo with SPI_GETWINDOWSEXTENSION: COOL.DLL,
// which Plus! brought to Windows 95 and Windows 98 has from the start),
// PIFMGR calls ordinal 3 of the extension with the name, and that overwrites
// it with the value Font of Software\Microsoft\Windows\CurrentVersion\MS-DOS
// Emulation, of HKEY_LOCAL_MACHINE and then of HKEY_CURRENT_USER (32 bytes at
// most). Windows 98 has "Lucida Console" there. A Windows 95 without Plus!
// has neither the extension nor LUCON.TTF and draws its TrueType sizes with
// Courier New.
void Application::DosVmTrueTypeFace(char *name, unsigned capacity)
{
    snprintf(name, capacity, "%s", "Courier New");
    if (!User::SystemSettings().Word(0x264)) return;
    auto &registry = Registry::System();
    for (unsigned root : {2u, 1u})
    {
        unsigned key = Registry::Missing;
        bool created = false;
        const Registry::Value *value = nullptr;
        if (registry.Open(registry.roots[root], "Software\\Microsoft\\Windows\\CurrentVersion\\MS-DOS Emulation", false,
                          key, created) ||
            registry.Query(key, "Font", value) || !value || !value->data || !value->size || value->size > 32 ||
            !value->data[0])
            continue;
        unsigned length = 0;
        while (length < value->size && length + 1 < capacity && value->data[length]) ++length;
        memcpy(name, value->data, length);
        name[length] = 0;
    }
}

// The TrueType sizes of MS-DOS windows as PIFMGR.DLL lists them: the cell
// heights of TTInitialSizes in [NonWindowsApp] of SYSTEM.INI (the setup of
// Windows 98 writes sixteen, 4 to 22) or, without that line, the eight
// PIFMGR carries (12 13 14 15 16 18 20 22: Windows 95), each with the cell
// Windows measured for it and keeps in [TTFontDimenCache] ("0 15=9 15": the
// height asked for and the cell the face gave; with Courier New "0 15=7 15").
// A height Windows has not measured yet gets the width Lucida Console has.
// Answers the number of cells written, width and height each, and in
// `asked` the height each was asked for.
unsigned Application::DosVmTrueTypeCells(unsigned (*cells)[2], unsigned capacity, unsigned *asked)
{
    auto number = [](const char *&p, unsigned &value) {
        while (*p == ' ' || *p == '\t') ++p;
        if (*p < '0' || *p > '9') return false;
        for (value = 0; *p >= '0' && *p <= '9' && value < 1000; ++p) value = value * 10 + unsigned(*p - '0');
        return true;
    };
    unsigned heights[32], count = 0, written = 0;
    char line[256] = {};
    MciProfile("NonWindowsApp", "TTInitialSizes", line, sizeof line, true);
    const char *p = line;
    for (unsigned height = 0; count < 32 && number(p, height);)
        if (height && height < 128) heights[count++] = height;
    if (!count)
        for (unsigned height : DosVmTrueType::Heights) heights[count++] = height;
    for (unsigned i = 0; i < count && written < capacity; ++i)
    {
        char key[16], cell[64] = {};
        snprintf(key, sizeof key, "0 %u", heights[i]);
        MciProfile("TTFontDimenCache", key, cell, sizeof cell, true);
        unsigned width = 0, height = 0;
        const char *q = cell;
        if (!number(q, width) || !number(q, height) || !width || !height || width > 127 || height > 127)
            width = DosVmTrueType::WidthFor(heights[i]), height = heights[i];
        bool listed = false;
        for (unsigned k = 0; k < written; ++k) listed |= cells[k][0] == width && cells[k][1] == height;
        if (listed) continue;
        cells[written][0] = width;
        cells[written][1] = height;
        if (asked) asked[written] = heights[i];
        ++written;
    }
    return written;
}

// The face of DosVmTrueTypeFace for a TrueType size of the Font page.
bool Application::DosVmLoadTrueType()
{
    auto &d = *dos_vm;
    if (d.truetype_tried) return d.truetype && d.truetype->Ready();
    d.truetype_tried = true;
    char family[40];
    DosVmTrueTypeFace(family, sizeof family);
    d.truetype = new DosVmTrueType::Face;
    const bool ready = d.truetype && d.truetype->OpenFamily(family);
    if (log)
    {
        char text[96];
        snprintf(text, sizeof text, "DOSVM truetype face=\"%s\" ready=%d", family, ready ? 1 : 0);
        log(text);
    }
    return ready;
}

// The raster font of DOS windows: WOAFont in [386Enh] of SYSTEM.INI, as VMM
// and WINOLDAP take it. Setup writes the file of the code page there,
// DOSAPP.FON for 437 (the ISO installation) and APP850.FON for 850 (a German
// installation); a bare name lies in WINDOWS\FONTS. Without the key Win98
// falls back to DOSAPP.FON. The port had APP850.FON written in, so the ISO
// tree offered no raster size at all.
bool Application::DosVmOpenWoaFont(unsigned &handle, char *found, unsigned found_capacity)
{
    char name[128] = {};
    MciProfile("386Enh", "woafont", name, sizeof name, true);
    if (!name[0]) snprintf(name, sizeof name, "%s", "DOSAPP.FON");
    char path[192];
    unsigned status = 0;
    if (strchr(name, '\\') || strchr(name, ':')) snprintf(path, sizeof path, "%s", name);
    else snprintf(path, sizeof path, "C:\\WINDOWS\\FONTS\\%s", name);
    bool opened = !files.Open(path, 1, 3, 3, 0x80, handle, status);
    if (!opened)
    {
        snprintf(path, sizeof path, "C:\\WINDOWS\\SYSTEM\\%s", name);
        opened = !files.Open(path, 1, 3, 3, 0x80, handle, status);
    }
    if (opened && found && found_capacity) snprintf(found, found_capacity, "%s", path);
    return opened;
}

// The WOAFont of the tree: its raster sizes, the FNT 2.0 resources 1 to 16
// (cell width at +0x56, height at +0x58, first and last character at +0x5f
// and +0x60, the glyph table of width and offset words at +0x76).
bool Application::DosVmLoadFont()
{
    auto &d = *dos_vm;
    if (d.font_tried) return d.face_count != 0;
    d.font_tried = true;
    unsigned handle = 0, size = 0, done = 0;
    if (!DosVmOpenWoaFont(handle)) return false;
    if (!files.Size(handle, size) && size > 64 && size < (1u << 20))
    {
        d.font = new unsigned char[size];
        if (d.font && (files.Read(handle, d.font, size, done) || done != size)) { delete[] d.font; d.font = nullptr; }
    }
    files.Close(handle);
    if (!d.font) return false;
    d.font_bytes = size;
    Win98Ne::Image image;
    unsigned error = 0;
    if (!image.Parse(d.font, size, error)) return false;
    for (unsigned id = 1; id <= 16 && d.face_count < 16; ++id)
    {
        unsigned offset = 0, bytes = 0;
        if (!image.ResourceAt(0x8008, 0x8000 | id, nullptr, offset, bytes) || bytes < 0x76 || offset + bytes > size) continue;
        const unsigned char *f = d.font + offset;
        if ((f[0] | f[1] << 8) != 0x200) continue;
        auto &face = d.faces[d.face_count++];
        face = {(unsigned)(f[0x56] | f[0x57] << 8), (unsigned)(f[0x58] | f[0x59] << 8), offset, f[0x5f], f[0x60]};
    }
    return d.face_count != 0;
}

// The window's picture of a text mode: every cell in the face's glyph,
// foreground and background from the attribute in the 16 colours of the
// text mode (bit 7 blinks, so the background has eight), and the cursor as
// its scan lines scaled to the cell, blinking twice a second.
bool Application::DosVmTextPicture()
{
    auto &d = *dos_vm;
    const auto *provider = DosVm::Current();
    if (!provider || !provider->ScreenText || !d.session) return false;
    static unsigned short cells[80 * 60];
    unsigned columns = 0, rows = 0;
    if (!provider->ScreenText(provider->owner, d.session, columns, rows, cells, 80 * 60) || !columns || !rows) return false;
    d.picture_rows = rows;
    // The face: the size of the FNT group, the nearest raster height for a
    // TrueType size, or for Auto PIFMGR's choice (DosVmAutoChoice).
    // A TrueType size (FNT 0x800 without Auto): the cell size of the group,
    // the glyphs of Lucida Console.
    if (!(d.fnt_flags & 0x10) && (d.fnt_flags & 0x800) && d.fnt_width && d.fnt_height && DosVmLoadTrueType())
        return DosVmTextCells(cells, columns, rows, nullptr, d.fnt_width, d.fnt_height);
    // Auto may choose a TrueType size.
    unsigned auto_width = 0, auto_height = 0;
    bool auto_truetype = false;
    if ((d.fnt_flags & 0x10) && DosVmAutoChoice(columns, rows, DosVmZoomed(), auto_width, auto_height, auto_truetype) &&
        auto_truetype && DosVmLoadTrueType())
        return DosVmTextCells(cells, columns, rows, nullptr, auto_width, auto_height);
    if (!DosVmLoadFont()) return false;
    const unsigned face = DosVmFace(columns, rows, DosVmZoomed());
    if (face >= d.face_count) return false;
    return DosVmTextCells(cells, columns, rows, &d.faces[face], d.faces[face].width, d.faces[face].height);
}

// The window is maximized. WINOLDAP's maximized window is not the size of
// the screen: it is as large as the text in its font, in the upper left
// corner of the screen with its frame outside, and the caption shows
// Restore. Only the font "Auto" changes with it, to the largest that fits
// the screen that way.
bool Application::DosVmZoomed() const
{
    return dos_vm && dos_vm->window && !dos_vm->fullscreen && (User::Style(dos_vm->window) & 0x01000000u);
}

// The raster face of the text mode, an index into the faces of the state
// (face_count when there is none): the size of the FNT group or the nearest
// height, or for Auto the largest size whose window fits the work area of
// the screen; a maximized window has its frame outside the screen and only
// the caption and the strip above the text.
unsigned Application::DosVmFace(unsigned columns, unsigned rows, bool zoomed)
{
    auto &d = *dos_vm;
    const DosVmState::Face *face = nullptr;
    if (!(d.fnt_flags & 0x10) && d.fnt_width && d.fnt_height)
    {
        for (unsigned i = 0; i < d.face_count; ++i)
        {
            const auto &candidate = d.faces[i];
            if (candidate.width == d.fnt_width && candidate.height == d.fnt_height) { face = &candidate; break; }
            const int miss = (int)candidate.height - (int)d.fnt_height;
            const int best_miss = face ? (int)face->height - (int)d.fnt_height : 1 << 20;
            if ((miss < 0 ? -miss : miss) < (best_miss < 0 ? -best_miss : best_miss)) face = &candidate;
        }
    }
    else
    {
        // Auto: the raster face of the choice (DosVmAutoChoice).
        unsigned width = 0, height = 0;
        bool truetype = false;
        if (DosVmAutoChoice(columns, rows, zoomed, width, height, truetype) && !truetype)
            for (unsigned i = 0; i < d.face_count && !face; ++i)
                if (d.faces[i].width == width && d.faces[i].height == height) face = &d.faces[i];
    }
    return face ? (unsigned)(face - d.faces) : d.face_count;
}

// The area the text of "Auto" fills, as WINOLDAP hands it to PIFMGR
// (measured in Windows 95 OSR2 and 98 SE with tools/dos_auto_font_fixture.c
// at four screen sizes and a work area 300 pixels high): maximized, the work
// area below the caption and the strip, the window's frame outside the
// screen; otherwise the client area of the window USER makes for
// CW_USEDEFAULT (three quarters of the work area's width, at least 492
// pixels, and three quarters of its height less 18), the strip added below
// the caption, less the strip and the margin of the text area. That client
// area is no higher than the rows of the text in the 12-pixel cell of the
// OEM font, with the margin, a horizontal scroll bar and the strip: 348
// for 25 rows. It is the limit WINOLDAP's WM_WINDOWPOSCHANGING sets the
// window it creates before a font is chosen (measured in Windows 98 SE with
// tools/dos_window_fixture.c at 1024 x 768: PIFs whose FNT group held 4 x 6,
// 10 x 18 or 12 x 16 opened alike, 8 x 12 in 652 x 359; one of 50 lines
// opened 8 x 8 in 652 x 459, past 348).
void Application::DosVmAutoArea(int strip, bool zoomed, int &width, int &height, unsigned rows)
{
    Gdi::RECT frame = {0, 0, 0, 0};
    User::AdjustWindowRect(&frame, 0x00cf0000u, 0, 0x100u); // WS_OVERLAPPEDWINDOW, WS_EX_WINDOWEDGE: WINOLDAP's frame
    const int caption = frame.left - frame.top;
    // A size somebody asked for, by the frame or SetWindowPos: the area of
    // that window, whether the picture then fills it or not.
    if (!zoomed && dos_vm && dos_vm->window && dos_vm->resized)
    {
        width = dos_vm->asked_width - (frame.right - frame.left) - TextMargin;
        height = dos_vm->asked_height - (frame.bottom - frame.top) - strip - TextMargin;
        return;
    }
    Gdi::RECT work = {0, 0, (int)ScreenWidth, (int)ScreenHeight};
    User::WorkArea(&work);
    if (zoomed)
    {
        width = work.right - work.left;
        height = work.bottom - work.top - caption - strip;
        return;
    }
    int window_width = (work.right - work.left) * 3 / 4;
    if (window_width < 492) window_width = 492;
    const int window_height = (work.bottom - work.top) * 3 / 4 - 18;
    width = window_width - (frame.right - frame.left) - TextMargin;
    int client = window_height - (frame.bottom - frame.top) + strip;
    const unsigned horizontal[] = {3}; // SM_CYHSCROLL
    const int most = (int)rows * 12 + TextMargin + (int)Api("GetSystemMetrics", horizontal) + strip;
    if (client > most) client = most;
    height = client - strip - TextMargin;
}

// PIFMGR's choice of a size for "Auto": every size of the list (raster and
// TrueType ones, as the FNT group allows them) is scored by how its text of
// columns x rows fills the area, in each direction 1000 - 1000 * text /
// area where it fits and 6000 - 1000 * area / text where it does not
// (MulDiv, rounded), a TrueType size one more; the least score wins, the
// later of equal ones. Answers the index into `cells`, `count` without one.
unsigned Application::DosVmAutoCell(const unsigned (*cells)[3], unsigned count, unsigned columns, unsigned rows,
                                    int area_width, int area_height)
{
    auto muldiv = [](int a, int b, int c) {
        if (!c) return -1;
        const long long v = (long long)a * b, d = c < 0 ? -c : c;
        long long q = ((v < 0 ? -v : v) + d / 2) / d;
        return (int)(((v < 0) != (c < 0)) ? -q : q);
    };
    auto score = [&](int text, int area) {
        if (text == area) return 0;
        if (text > area) return 6000 - muldiv(1000, area, text);
        return 1000 - muldiv(1000, text, area);
    };
    unsigned best = count;
    int best_score = 0x7fff;
    for (unsigned i = 0; i < count; ++i)
    {
        const int s = (cells[i][2] ? 1 : 0) + score((int)(columns * cells[i][0]), area_width) +
                      score((int)(rows * cells[i][1]), area_height);
        if (s <= best_score) { best_score = s; best = i; }
    }
    return best;
}

// The sizes "Auto" chooses from, raster ones first (the faces of WOAFont)
// and then the TrueType ones (DosVmTrueTypeCells), as the FNT flags allow
// them (4 raster, 8 TrueType): width, height and 1 for TrueType.
unsigned Application::DosVmAutoCells(unsigned (*cells)[3], unsigned capacity, unsigned flags)
{
    auto &d = *dos_vm;
    unsigned count = 0;
    if ((flags & 4) && DosVmLoadFont())
        for (unsigned i = 0; i < d.face_count && count < capacity; ++i)
            cells[count][0] = d.faces[i].width, cells[count][1] = d.faces[i].height, cells[count++][2] = 0;
    if (flags & 8)
    {
        unsigned truetype[32][2];
        const unsigned n = DosVmTrueTypeCells(truetype, 32);
        for (unsigned i = 0; i < n && count < capacity; ++i)
            cells[count][0] = truetype[i][0], cells[count][1] = truetype[i][1], cells[count++][2] = 1;
    }
    return count;
}

// The cell of "Auto" for the window's text of columns x rows, maximized or
// not: its size and whether it is a TrueType one.
bool Application::DosVmAutoChoice(unsigned columns, unsigned rows, bool zoomed, unsigned &width, unsigned &height,
                                  bool &truetype)
{
    auto &d = *dos_vm;
    unsigned cells[48][3];
    const unsigned count = DosVmAutoCells(cells, 48, d.fnt_flags);
    // A window that opened for the PIF's lines keeps the cell Auto chose for
    // them when the screen has other rows: in Windows 98 SE a PIF of 43
    // lines opened 7 x 11 for 43 rows (572 x 532), and when its program had
    // 50 rows (the 8x8 font on 400 scan lines) WINOLDAP made the window as
    // large as 50 rows of that cell, 572 x 609 at 1024 x 768, where a PIF of
    // 50 lines opened 8 x 8 (tools/dos_window_fixture.c, "lines", "rows").
    if (!zoomed && !d.resized && d.auto_rows) rows = d.auto_rows;
    int area_width = 0, area_height = 0;
    DosVmAutoArea(d.Strip(), zoomed, area_width, area_height, rows);
    // An area with nothing in one direction keeps the cell chosen before:
    // Windows 98 kept 2 x 4 for a window whose text area the keys of Size
    // had taken to nothing while its right edge went out (188 wide, with
    // the vertical bar; tools/dos_resize_fixture.c, "key", grow).
    auto &kept = d.auto_kept[zoomed ? 1 : 0];
    if ((area_width <= 0 || area_height <= 0) && kept[0])
    {
        width = kept[0];
        height = kept[1];
        truetype = kept[2] != 0;
        return true;
    }
    const unsigned found = DosVmAutoCell(cells, count, columns, rows, area_width, area_height);
    if (found >= count) return false;
    width = cells[found][0];
    height = cells[found][1];
    truetype = cells[found][2] != 0;
    kept[0] = width;
    kept[1] = height;
    kept[2] = truetype ? 1 : 0;
    return true;
}

// The cell "Auto" stands for on the Font page: in the process of a running
// MS-DOS window the one its text takes now, otherwise the one an 80 x 25
// window with or without the toolbar would take.
bool Application::DosVmAutoFor(const unsigned (*cells)[3], unsigned count, bool toolbar, unsigned &width,
                               unsigned &height, bool &truetype)
{
    unsigned columns = 80, rows = 25;
    int strip = toolbar ? ToolbarHeight : 0;
    bool zoomed = false;
    if (dos_vm && dos_vm->window && User::IsWindow(dos_vm->window))
    {
        if (dos_vm->text_columns && dos_vm->text_rows) columns = dos_vm->text_columns, rows = dos_vm->text_rows;
        strip = dos_vm->Strip();
        zoomed = DosVmZoomed();
    }
    int area_width = 0, area_height = 0;
    DosVmAutoArea(strip, zoomed, area_width, area_height, rows);
    const unsigned found = DosVmAutoCell(cells, count, columns, rows, area_width, area_height);
    if (found >= count) return false;
    width = cells[found][0];
    height = cells[found][1];
    truetype = cells[found][2] != 0;
    return true;
}

// The size of the picture the window shows, as it is or as it would be
// maximized: the cells of the text mode in their font, or the pixels of a
// graphics mode as they are.
bool Application::DosVmPictureSize(bool zoomed, unsigned &width, unsigned &height)
{
    auto &d = *dos_vm;
    if (d.text_columns && d.text_rows)
    {
        if (!(d.fnt_flags & 0x10) && (d.fnt_flags & 0x800) && d.fnt_width && d.fnt_height && DosVmLoadTrueType())
        {
            width = d.text_columns * d.fnt_width;
            height = d.text_rows * d.fnt_height;
            return true;
        }
        unsigned auto_width = 0, auto_height = 0;
        bool auto_truetype = false;
        if ((d.fnt_flags & 0x10) && DosVmAutoChoice(d.text_columns, d.text_rows, zoomed, auto_width, auto_height, auto_truetype) &&
            auto_truetype && DosVmLoadTrueType())
        {
            width = d.text_columns * auto_width;
            height = d.text_rows * auto_height;
            return true;
        }
        if (DosVmLoadFont())
        {
            const unsigned face = DosVmFace(d.text_columns, d.text_rows, zoomed);
            if (face < d.face_count)
            {
                width = d.text_columns * d.faces[face].width;
                height = d.text_rows * d.faces[face].height;
                return true;
            }
        }
    }
    width = d.width;
    height = d.height;
    return width && height;
}

// The cells into the window's picture, in `face` of APP850.FON or, without
// one, in the TrueType face of the state.
bool Application::DosVmTextCells(const unsigned short *cells, unsigned columns, unsigned rows, const void *raster,
                                 unsigned fw, unsigned fh)
{
    auto &d = *dos_vm;
    const auto *provider = DosVm::Current();
    const auto *face = static_cast<const DosVmState::Face *>(raster);
    static const unsigned palette[16] = {0x000000, 0x0000aa, 0x00aa00, 0x00aaaa, 0xaa0000, 0xaa00aa, 0xaa5500, 0xaaaaaa,
                                         0x555555, 0x5555ff, 0x55ff55, 0x55ffff, 0xff5555, 0xff55ff, 0xffff55, 0xffffff};
    const unsigned width = columns * fw, height = rows * fh;
    if (width != d.width || height != d.height || d.scale != 1 || !d.pixels)
    {
        delete[] d.pixels;
        d.pixels = new unsigned[(size_t)width * height];
        d.width = width;
        d.height = height;
        d.scale = 1;
    }
    const unsigned char *f = face ? d.font + face->offset : nullptr;
    const unsigned column_bytes = (fw + 7) / 8;
    for (unsigned row = 0; row < rows; ++row)
        for (unsigned column = 0; column < columns; ++column)
        {
            const unsigned cell = cells[row * columns + column], character = cell & 0xff, attribute = cell >> 8;
            const unsigned fg = palette[attribute & 15], bg = palette[(attribute >> 4) & 7];
            unsigned glyph = 0;
            const unsigned char *ink = face ? nullptr : d.truetype->Glyph(character, fw, fh);
            if (face && character >= face->first && character <= face->last)
            {
                const unsigned at = 0x76 + (character - face->first) * 4;
                if (face->offset + at + 4 <= d.font_bytes) glyph = f[at + 2] | f[at + 3] << 8;
            }
            unsigned *out = d.pixels + (size_t)row * fh * width + column * fw;
            for (unsigned y = 0; y < fh; ++y, out += width)
                for (unsigned x = 0; x < fw; ++x)
                {
                    bool on = ink && ink[y * fw + x];
                    if (face && glyph)
                    {
                        const unsigned byte = face->offset + glyph + (x / 8) * fh + y;
                        on = byte < d.font_bytes && x / 8 < column_bytes && (d.font[byte] >> (7 - x % 8)) & 1;
                    }
                    out[x] = on ? fg : bg;
                }
        }
    unsigned column = 0, row = 0, start = 0, end = 0, lines = 0;
    if (provider->TextCursor && provider->TextCursor(provider->owner, d.session, column, row, start, end, lines) && lines &&
        !(start & 0x20) && start <= end && column < columns && row < rows && !d.cursor_phase)
    {
        const unsigned cell = cells[row * columns + column];
        const unsigned colour = palette[(cell >> 8) & 15];
        unsigned top = (start & 0x1f) * fh / lines, bottom = ((end & 0x1f) + 1) * fh / lines;
        if (bottom > fh) bottom = fh;
        if (top >= bottom) top = bottom ? bottom - 1 : 0;
        for (unsigned y = top; y < bottom; ++y)
            for (unsigned x = 0; x < fw; ++x) d.pixels[(size_t)(row * fh + y) * width + column * fw + x] = colour;
    }
    return true;
}

// The picture for the window from the machine's pixels: a whole factor in a
// window (320x200 twice, 640x400 and 640x480 as they are), the whole screen
// when the window covers it. Win98 switches the display mode for a full
// screen DOS box; here the screen keeps its 800x600 and the picture is
// stretched to it, nearest neighbour, which keeps the 4:3 of every DOS mode.
void Application::DosVmScale()
{
    auto &d = *dos_vm;
    if (!d.raw) return;
    unsigned width, height, scale;
    d.text_picture = !d.fullscreen && DosVmTextPicture();
    if (d.text_picture) { width = d.width; height = d.height; scale = d.scale; }
    else if (d.fullscreen)
    {
        width = ScreenWidth; height = ScreenHeight; scale = 0;
        // The mode changed under a full screen box: its window follows.
        if (d.window && (width != d.width || height != d.height)) User::MoveWindow(d.window, 0, 0, (int)width, (int)height);
    }
    else
    {
        scale = d.raw_width <= 400 && d.raw_height <= 300 ? 2 : 1;
        width = d.raw_width * scale;
        height = d.raw_height * scale;
    }
    if (!d.text_picture && (width != d.width || height != d.height || d.scale != scale))
    {
        delete[] d.pixels;
        d.pixels = new unsigned[(size_t)width * height];
        d.width = width;
        d.height = height;
        d.scale = scale;
    }
    if (d.text_picture) {}
    else if (scale)
        for (unsigned y = 0; y < d.raw_height; ++y)
        {
            const unsigned *row = d.raw + (size_t)y * d.raw_width;
            for (unsigned s = 0; s < scale; ++s)
            {
                unsigned *out = d.pixels + (size_t)(y * scale + s) * width;
                if (scale == 1) memcpy(out, row, (size_t)d.raw_width * 4);
                else for (unsigned x = 0; x < d.raw_width; ++x) out[x * 2] = out[x * 2 + 1] = row[x];
            }
        }
    else
        for (unsigned y = 0; y < height; ++y)
        {
            const unsigned *row = d.raw + (size_t)(y * d.raw_height / height) * d.raw_width;
            unsigned *out = d.pixels + (size_t)y * width;
            for (unsigned x = 0; x < width; ++x) out[x] = row[x * d.raw_width / width];
        }
    if (d.selected && d.text_columns && d.text_rows)
    {
        // The marked block, inverted, in cells of the text mode.
        const int cw = (int)(width / d.text_columns), ch = (int)(height / d.text_rows);
        const int x0 = (d.sel_x0 < d.sel_x1 ? d.sel_x0 : d.sel_x1) * cw, x1 = ((d.sel_x0 < d.sel_x1 ? d.sel_x1 : d.sel_x0) + 1) * cw;
        const int y0 = (d.sel_y0 < d.sel_y1 ? d.sel_y0 : d.sel_y1) * ch, y1 = ((d.sel_y0 < d.sel_y1 ? d.sel_y1 : d.sel_y0) + 1) * ch;
        unsigned inverted = 0;
        for (int y = y0; y < y1 && y < (int)height; ++y)
            for (int x = x0; x < x1 && x < (int)width; ++x) { d.pixels[(size_t)y * width + x] ^= 0xffffff; ++inverted; }
        if (log && trace_calls) { char text[120]; snprintf(text, sizeof text, "DOSVM mark inverted=%u rect=%d,%d,%d,%d", inverted, x0, y0, x1, y1); log(text); }
    }
    else if (d.marking && d.text_columns && d.text_rows)
    {
        // Mark without a block: the block cursor, an inverted cell.
        const int cw = (int)(width / d.text_columns), ch = (int)(height / d.text_rows);
        for (int y = d.mark_y * ch; y < (d.mark_y + 1) * ch && y < (int)height; ++y)
            for (int x = d.mark_x * cw; x < (d.mark_x + 1) * cw && x < (int)width; ++x) d.pixels[(size_t)y * width + x] ^= 0xffffff;
    }
    if (d.window && !d.fullscreen && (width != d.client_width || height != d.client_height))
    {
        d.client_width = width;
        d.client_height = height;
        // The window as large as its picture with the edge of the text area
        // and the toolbar, but no larger than it was asked to be; maximized,
        // as large as the picture (WM_GETMINMAXINFO).
        Gdi::RECT frame_rect = {0, 0, (int)width + TextMargin, (int)height + d.Strip() + TextMargin}, window = {};
        User::AdjustWindowRect(&frame_rect, User::Style(d.window), 0, User::ExtendedStyle(d.window));
        int window_width = frame_rect.right - frame_rect.left, window_height = frame_rect.bottom - frame_rect.top;
        if (!DosVmZoomed())
        {
            window_width = d.asked_width;
            window_height = d.asked_height;
            DosVmFit(window_width, window_height, width, height);
        }
        else DosVmZoomedSize(width, height, window_width, window_height);
        User::GetWindowRect(d.window, &window);
        // A window of Auto that opened for the PIF's lines and finds the
        // screen with other rows: WINOLDAP makes it as large as the text in
        // the cell it holds, no larger than the work area with six pixels
        // more on each side, and moves it into that area (Windows 98 SE, a
        // PIF of 43 lines with 50 rows at 1024 x 768: 572 x 532 became 572 x
        // 609, moved from 176,176 to 176,137; a fixed 8 x 12 kept its size
        // with a scroll bar; tools/dos_window_fixture.c, "rows").
        if (!DosVmZoomed() && !d.resized && d.auto_rows && (d.fnt_flags & 0x10) && d.text_picture &&
            d.picture_rows && d.picture_rows != d.auto_rows)
        {
            Gdi::RECT work = {0, 0, (int)ScreenWidth, (int)ScreenHeight};
            User::WorkArea(&work);
            window_width = frame_rect.right - frame_rect.left;
            window_height = frame_rect.bottom - frame_rect.top;
            if (window_width > work.right - work.left + 12) window_width = work.right - work.left + 12;
            if (window_height > work.bottom - work.top + 12) window_height = work.bottom - work.top + 12;
            if (window.left + window_width > work.right + 6) window.left = work.right + 6 - window_width;
            if (window.top + window_height > work.bottom + 6) window.top = work.bottom + 6 - window_height;
        }
        const bool self = d.sizing_self;
        d.sizing_self = true;
        User::MoveWindow(d.window, window.left, window.top, window_width, window_height);
        d.sizing_self = self;
    }
    DosVmFontBox();
    DosVmLayout();
    DosVmRepaint();
}

// The outer size of a window asked to be width x height that shows a
// picture of picture_width x picture_height: in each direction no larger
// than the picture with the edge of the text area, the toolbar and the
// scroll bars it needs where the window is smaller than the picture; the
// direction that is smaller keeps the size asked, and shows a scroll bar.
// WINOLDAP's rule, measured in Windows 95 and 98 with
// tools/dos_resize_fixture.c (SetWindowPos and the keys of Size).
void Application::DosVmFit(int &width, int &height, unsigned picture_width, unsigned picture_height)
{
    auto &d = *dos_vm;
    Gdi::RECT frame = {0, 0, 0, 0};
    User::AdjustWindowRect(&frame, d.window ? User::Style(d.window) : WindowStyle, 0,
                           d.window ? User::ExtendedStyle(d.window) : 0x100u);
    const int frame_width = frame.right - frame.left, frame_height = frame.bottom - frame.top, strip = d.Strip();
    const unsigned vertical[] = {2}, horizontal[] = {3}; // SM_CXVSCROLL, SM_CYHSCROLL
    const int bar_width = (int)Api("GetSystemMetrics", vertical), bar_height = (int)Api("GetSystemMetrics", horizontal);
    const int area_width = width - frame_width - TextMargin, area_height = height - frame_height - strip - TextMargin;
    bool across = area_width < (int)picture_width, down = area_height < (int)picture_height;
    if (across && !down) down = area_height - bar_height < (int)picture_height;
    if (down && !across) across = area_width - bar_width < (int)picture_width;
    const int most_width = (int)picture_width + TextMargin + (down ? bar_width : 0) + frame_width;
    const int most_height = (int)picture_height + TextMargin + strip + (across ? bar_height : 0) + frame_height;
    if (width > most_width) width = most_width;
    if (height > most_height) height = most_height;
}

// The maximized window of a picture of picture_width x picture_height, in
// each direction: as large as the text where the picture fits the
// maximized area (the work area below the caption and the strip), else
// USER's maximized size, the work area with the frame outside it, with a
// scroll bar (measured in Windows 98 SE at 640 x 480: Auto's 8 x 14 gave a
// client area of 644 x 382, its window 652 wide; 10 x 18 648 x 460 with both
// bars; 4 x 6 332 x 209, tools/dos_auto_font_fixture.c and
// tools/dos_window_fixture.c). `width` and `height` come in as the text's.
void Application::DosVmZoomedSize(unsigned picture_width, unsigned picture_height, int &width, int &height)
{
    auto &d = *dos_vm;
    Gdi::RECT border = {0, 0, 0, 0}, work = {0, 0, (int)ScreenWidth, (int)ScreenHeight};
    User::AdjustWindowRect(&border, d.window ? User::Style(d.window) : WindowStyle, 0,
                           d.window ? User::ExtendedStyle(d.window) : 0x100u);
    User::WorkArea(&work);
    const int caption = border.left - border.top;
    const int area_width = work.right - work.left, area_height = work.bottom - work.top - caption - d.Strip();
    if ((int)picture_width > area_width) width = area_width - 2 * border.left;
    if ((int)picture_height > area_height) height = work.bottom - work.top - 2 * border.left;
}

// A size asked of the window, by its frame or by SetWindowPos: it is
// remembered, the font "Auto" chooses again for its area, and the size
// comes back as the window takes it (DosVmFit).
void Application::DosVmAsk(int &width, int &height)
{
    auto &d = *dos_vm;
    d.asked_width = width;
    d.asked_height = height;
    d.resized = true;
    unsigned picture_width = 0, picture_height = 0;
    if (!DosVmPictureSize(false, picture_width, picture_height)) return;
    // The text of a size not drawn yet: the cells in the cell Auto takes now.
    DosVmFit(width, height, picture_width, picture_height);
}

// The text area in the window: below the toolbar over the rest of the
// client area, its scroll bars where the picture does not fit, the view
// kept inside the picture. On the full screen the window shows the picture
// itself.
void Application::DosVmLayout()
{
    auto &d = *dos_vm;
    if (!d.window || !d.grab || !User::IsWindow(d.grab)) return;
    if (d.fullscreen)
    {
        if (User::IsVisible(d.grab)) ShowWindow(d.grab, 0);
        return;
    }
    Gdi::RECT client = {};
    User::GetClientRect(d.window, &client);
    const int strip = d.Strip(), width = client.right, height = client.bottom > strip ? client.bottom - strip : 0;
    Gdi::RECT now = {};
    User::GetWindowRect(d.grab, &now);
    if (now.right - now.left != width || now.bottom - now.top != height || !User::IsVisible(d.grab))
        User::MoveWindow(d.grab, 0, strip, width, height);
    // WINOLDAP (WINOA386.MOD, its handler of WM_WINDOWPOSCHANGED) takes the
    // text area from the window's size less the frame, the toolbar and the
    // edge, without a floor: a window with no client height has a text area
    // 32 pixels less than nothing. Its bars: the horizontal one where the
    // text is wider than the area (the area 16 lower then), the vertical one
    // where it is higher (16 narrower, and the width asked again). It
    // writes the bars into the style of the text area (SetWindowLong) and
    // gives SetScrollInfo the area as the page of each bar the style has,
    // also a page below nothing: USER takes such a page as the whole range
    // and hides the bar, but only where the bar's record changed. So a text
    // area taken to no height showed the horizontal bar alone in Windows 98
    // SE (the vertical bar's page went from 51 to the range), and the same
    // window made wider the vertical bar alone (its page stayed the range;
    // tools/dos_resize_fixture.c, "key", bottom2 and grow).
    int area_width = width - TextMargin, area_height = height - TextMargin;
    if (!(User::Style(d.window) & 0x20000000u)) // WS_MINIMIZE: the client area USER gives
    {
        Gdi::RECT frame = {0, 0, 0, 0}, outer = {};
        User::AdjustWindowRect(&frame, User::Style(d.window), 0, User::ExtendedStyle(d.window));
        User::GetWindowRect(d.window, &outer);
        area_height = (outer.bottom - outer.top) - (frame.bottom - frame.top) - strip - TextMargin;
    }
    const unsigned vertical[] = {2}, horizontal[] = {3};
    const int bar_width = (int)Api("GetSystemMetrics", vertical), bar_height = (int)Api("GetSystemMetrics", horizontal);
    const int picture_width = (int)d.width, picture_height = (int)d.height;
    bool across = false, down = false;
    for (;;)
    {
        if (!across && area_width < picture_width) across = true, area_height -= bar_height;
        if (!down && area_height < picture_height) { down = true, area_width -= bar_width; continue; }
        break;
    }
    // The view stays inside the picture.
    const int seen_width = area_width > 0 ? area_width : 0, seen_height = area_height > 0 ? area_height : 0;
    if (d.scroll_x > picture_width - seen_width) d.scroll_x = picture_width - seen_width;
    if (d.scroll_y > picture_height - seen_height) d.scroll_y = picture_height - seen_height;
    if (d.scroll_x < 0 || !across) d.scroll_x = 0;
    if (d.scroll_y < 0 || !down) d.scroll_y = 0;
    // A layout for the same size (a scroll, a repaint) only moves the thumbs.
    const int key[5] = {1, width - TextMargin, area_height + (across ? bar_height : 0), picture_width, picture_height};
    const bool again = !memcmp(key, d.bars_for, sizeof key);
    memcpy(d.bars_for, key, sizeof key);
    const unsigned style = User::Style(d.grab), bars = (across ? 0x100000u : 0) | (down ? 0x200000u : 0);
    if (!again && (style & 0x300000u) != bars)
    {
        const unsigned a[] = {d.grab, (unsigned)-16, (style & ~0x300000u) | bars};
        Api("SetWindowLongA", a);
        const unsigned frame_changed[] = {d.grab, 0, 0, 0, 0, 0, 0x37}; // SWP_FRAMECHANGED, no move, size, z-order, activation
        Api("SetWindowPos", frame_changed);
    }
    const unsigned block = Allocate(28);
    if (block)
    {
        auto bar = [&](unsigned which, int extent, int page, int position) {
            const unsigned info[7] = {28, again ? 4u : 7u, 0, (unsigned)(extent > 0 ? extent - 1 : 0), (unsigned)page,
                                      (unsigned)position, 0};
            Store(block, info, sizeof info);
            const unsigned a[] = {d.grab, which, block, 1};
            Api("SetScrollInfo", a);
        };
        const unsigned now_bars = User::Style(d.grab);
        if (again ? (now_bars & 0x100000u) != 0 : across) bar(0, picture_width, area_width, d.scroll_x);
        if (again ? (now_bars & 0x200000u) != 0 : down) bar(1, picture_height, area_height, d.scroll_y);
        Free(block);
    }
    if (!User::IsVisible(d.grab)) ShowWindow(d.grab, 5);
}

// The picture changed: the text area shows it again, or on the full screen
// the window itself.
void Application::DosVmRepaint()
{
    auto &d = *dos_vm;
    if (d.grab && User::IsWindow(d.grab) && User::IsVisible(d.grab)) User::InvalidateRect(d.grab, nullptr, false);
    else if (d.window) User::InvalidateRect(d.window, nullptr, false);
}

// The Misc page as the window applies it, at the start and after every
// Apply: always suspend (TSK_BACKGROUND 0x2 clear), the question on close
// (TSK_NOWARNTERMINATE 0x10), QuickEdit (MSE_WINDOWENABLE 0x1 clear), the
// exclusive mouse (MSE_EXCLUSIVE 0x2) and fast pasting (KBD 0x1); Alt+Enter
// and Alt+Space left to the program (KBD_NOALTENTER 0x100, KBD_NOALTSPACE
// 0x80) only at the start: Windows 95 and 98 keep the shortcut keys a
// program started with (tools/dos_settings_effect_fixture.c, Alt+Enter left
// to the program in the sheet of the running window still switched it to
// the full screen). The other shortcut keys of the page, Alt+Tab, Ctrl+Esc
// and the rest, are the desktop's to take; the window never sees them
// either way.
void Application::DosVmLiveSettings(Win98PifMgr::Record &record, bool starting)
{
    auto &d = *dos_vm;
    unsigned char tsk[14] = {}, kbd[18] = {}, mse[4] = {};
    Win98PifMgr::Get(record, Win98PifMgr::GroupTsk, tsk, sizeof tsk, 0);
    Win98PifMgr::Get(record, Win98PifMgr::GroupKbd, kbd, sizeof kbd, 0);
    Win98PifMgr::Get(record, Win98PifMgr::GroupMse, mse, sizeof mse, 0);
    const unsigned task = Win98PifMgr::Detail::Word(tsk), keys = Win98PifMgr::Detail::Word(kbd),
                   mouse = Win98PifMgr::Detail::Word(mse);
    d.background = (task & 0x2) != 0;
    d.warn_close = !(task & 0x10);
    if (starting)
    {
        d.alt_enter = !(keys & 0x100);
        d.alt_space = !(keys & 0x80);
    }
    d.quickedit = !(mouse & 0x1);
    d.exclusive = (mouse & 0x2) != 0;
    d.launch.fast_paste = (keys & 0x1) != 0;
    d.launch.idle_sensitivity = Win98PifMgr::Detail::Word(tsk + 12);
    unsigned char fnt[78] = {};
    if (Win98PifMgr::Get(record, Win98PifMgr::GroupFnt, fnt, sizeof fnt, 0))
    {
        d.fnt_flags = Win98PifMgr::Detail::Word(fnt);
        d.fnt_width = Win98PifMgr::Detail::Word(fnt + 8);
        d.fnt_height = Win98PifMgr::Detail::Word(fnt + 0xa);
    }
    if (d.captured && !d.exclusive) DosVmReleaseMouse();
    if (log)
    {
        char text[200];
        snprintf(text, sizeof text, "DOSVM misc tsk=%04x kbd=%04x mse=%04x background=%u warn=%u altenter=%u quickedit=%u exclusive=%u font=%04x,%ux%u",
                 task, keys, mouse, d.background ? 1u : 0u, d.warn_close ? 1u : 0u, d.alt_enter ? 1u : 0u,
                 d.quickedit ? 1u : 0u, d.exclusive ? 1u : 0u, d.fnt_flags, d.fnt_width, d.fnt_height);
        log(text);
    }
}

namespace
{
// The lines of a section of text, CR LF or LF, without empty lines and
// REM lines; each goes to `line`.
template <class F> void SectionLines(const unsigned char *bytes, unsigned length, F line)
{
    unsigned at = 0;
    while (at < length && bytes[at])
    {
        unsigned end = at;
        while (end < length && bytes[end] && bytes[end] != '\r' && bytes[end] != '\n') ++end;
        char text[260];
        const unsigned n = end - at < sizeof text - 1 ? end - at : sizeof text - 1;
        memcpy(text, bytes + at, n);
        text[n] = 0;
        const char *p = text;
        while (*p == ' ' || *p == '\t') ++p;
        if (*p && !(SamePrefix(p, "REM", 3) && (p[3] == ' ' || !p[3])) && *p != ';') line(p);
        at = end;
        while (at < length && (bytes[at] == '\r' || bytes[at] == '\n')) ++at;
    }
}
} // namespace

// What the machine gets from the PIF at its start, beside title, program,
// directory, close on exit, full screen, icon and XMS/EMS: the batch file
// (ENV+4), conventional memory (MEM+6), the initial size in rows (VID+0xa),
// MS-DOS mode (flPrgInit 0x8) with its CONFIG.SYS and AUTOEXEC.BAT
// sections, and NEO98's own section with the options of the machine.
void Application::DosVmMachineSettings(Win98PifMgr::Record &record, const unsigned char *prg, const unsigned char *mem,
                                       const unsigned char *vid)
{
    auto &d = *dos_vm;
    auto &l = d.launch;
    unsigned char env[0x58] = {};
    Win98PifMgr::Get(record, Win98PifMgr::GroupEnv, env, sizeof env, 0);
    unsigned used = 0;
    auto add = [&](const char *line) {
        const unsigned n = (unsigned)strlen(line);
        if (used + n + 2 >= sizeof l.prelude) return;
        memcpy(l.prelude + used, line, n);
        used += n;
        l.prelude[used++] = '\n';
        l.prelude[used] = 0;
    };
    // The environment: an MS-DOS window of Windows 98 gets the session's,
    // not the one of the program that starts it, also when CreateProcess
    // names a block of its own, in the order and the spelling of the
    // session (docs/ENVIRONMENT.md: "winbootdir" and "windir" in small
    // letters, values as written). The machine's shell starts with it as
    // its own environment, not by SET lines: SET would write the names in
    // capitals and put every variable it sets at the end. COMSPEC and PATH
    // stay the session's: a program that runs COMMAND.COM (a "DOS shell"
    // of its menu, system()) gets Windows' own, and the machine's shell and
    // its drive Z: are on neither. MS-DOS mode leaves Windows, whose session is not
    // there: Windows 98 SE gave DOSSTART.BAT the variables of its MS-DOS
    // (IO.SYS, with an empty AUTOEXEC.BAT): TMP, TEMP, PROMPT, winbootdir,
    // PATH and COMSPEC, no windir (tools/dos_mode_fixture.c).
    l.environment[0] = 0;
    if (Win98PifMgr::Detail::Word(prg + Win98PifMgr::PrgFlagsInit) & 0x8)
    {
        char windows[260];
        DosVmWindowsFolder(windows);
        snprintf(l.environment, sizeof l.environment,
                 "TMP=%s\\TEMP\nTEMP=%s\\TEMP\nPROMPT=$p$g\nwinbootdir=%s\nPATH=%s;%s\\COMMAND\nCOMSPEC=%s\\COMMAND.COM\n",
                 windows, windows, windows, windows, windows, windows);
    }
    else
    {
        unsigned size = 0, length = 0;
        const char *block = SessionEnvironment(size);
        for (unsigned at = 0; at + 1 < size && block[at];)
        {
            const char *entry = block + at;
            at += (unsigned)strlen(entry) + 1;
            char line[1100];
            snprintf(line, sizeof line, "%s", entry);
            const unsigned n = (unsigned)strlen(line);
            // A string that no longer fits is left out, as are those after it.
            if (length + n + 2 > sizeof l.environment) break;
            memcpy(l.environment + length, line, n);
            length += n;
            l.environment[length++] = '\n';
            l.environment[length] = 0;
        }
    }
    // An environment of the PIF's own size: Windows starts the program by
    // COMMAND.COM then (measured with tools/dos_resize_fixture.c: the title
    // "TENV - TENV" with parameters and without, the variable CMDLINE in the
    // program's environment); without one, or with the size of a PIF
    // nobody made for it, the program runs by itself.
    d.via_shell = Win98PifMgr::Detail::Word(env + 0x54) != 0 && (record.flags & Win98PifMgr::RecordFileNamed) &&
                  !DosVmEndsWith(d.props_path, "COMMAND.COM");
    // Conventional memory below 640 KB (Memory page): Windows ends the
    // memory of the DOS box there, counted from the 44 KB below that its
    // MS-DOS keeps for itself: 256 KB answered INT 12h with 300 KB and the
    // program's block ended at 4B00h (Windows 95: 320 KB, 5000h), and the
    // program's environment began at B01h, or at CF6h when Windows ran it by
    // COMMAND.COM for an environment of 1024 bytes. The machine ends its
    // last free block and INT 12h at the same place and keeps what lies
    // below Windows' first free block, so the program gets the block of
    // Windows (2DFBh paragraphs for 256 KB).
    // A number on the page is written as minimum and maximum alike; Auto is 0 and 640, and the default of the module, 128 and
    // 512, is no limit either.
    const unsigned low = Win98PifMgr::Detail::Word(mem + 6), low_minimum = Win98PifMgr::Detail::Word(mem + 4);
    l.conventional_top = l.conventional_start = 0;
    if (low == low_minimum && low && low < 640)
    {
        const unsigned top = DosVmConventionalBase + low * 64;
        // COMMAND.COM of an environment of the PIF's size: 1B5h paragraphs
        // and the environment (1F5h with 1024 bytes, 1D5h with 512).
        const unsigned environment = Win98PifMgr::Detail::Word(env + 0x54);
        const unsigned start = DosVmConventionalBase + (d.via_shell ? 0x1b5 + (environment + 15) / 16 : 0);
        if (top < 0xa000 && start + 0x100 < top) l.conventional_top = top, l.conventional_start = start;
    }
    // The batch file of the Program page runs before the program.
    char batch[0x51] = {};
    memcpy(batch, env + 4, 0x50);
    char *b = batch;
    while (*b == ' ') ++b;
    if (*b)
    {
        char line[0x60];
        snprintf(line, sizeof line, "call %s", b);
        add(line);
    }
    const unsigned rows = Win98PifMgr::Detail::Word(vid + 0xa);
    l.lines = rows == 43 || rows == 50 ? rows : 0;
    // Windows for a program that asks (INT 2Fh AX=1600h): not in MS-DOS
    // mode, not with "Prevent MS-DOS-based programs from detecting Windows".
    const unsigned init = Win98PifMgr::Detail::Word(prg + Win98PifMgr::PrgFlagsInit);
    l.dos_mode = (init & 0x8) != 0;
    l.hide_windows = (init & 0x4) != 0;
    d.dos_mode_warn = l.dos_mode && !(init & 0x100);
    // MS-DOS mode: Win98 leaves Windows and boots DOS with the sections as
    // CONFIG.SYS and AUTOEXEC.BAT. The machine is DOS already; it takes the
    // AUTOEXEC.BAT lines before the program, EMM386's NOEMS from CONFIG.SYS,
    // runs full screen and closes at the end, when Win98 would come back.
    if (Win98PifMgr::Detail::Word(prg + Win98PifMgr::PrgFlagsInit) & 0x8)
    {
        l.fullscreen = true;
        l.close_on_exit = true;
        unsigned char text[4096];
        unsigned length = Win98PifMgr::GetNamed(record, Win98PifMgr::ConfigSection, text, sizeof text - 1);
        text[length < sizeof text ? length : sizeof text - 1] = 0;
        SectionLines(text, length, [&](const char *line) {
            char upper[260];
            unsigned i = 0;
            for (; line[i] && i + 1 < sizeof upper; ++i) upper[i] = line[i] >= 'a' && line[i] <= 'z' ? (char)(line[i] - 32) : line[i];
            upper[i] = 0;
            if (strstr(upper, "EMM386") && strstr(upper, "NOEMS")) l.ems = false;
        });
        length = Win98PifMgr::GetNamed(record, Win98PifMgr::AutoexecSection, text, sizeof text - 1);
        text[length < sizeof text ? length : sizeof text - 1] = 0;
        SectionLines(text, length, [&](const char *line) {
            // Windows itself and the drivers the machine has built in stay out.
            if (SamePrefix(line, "WIN", 3) && (line[3] == ' ' || !line[3])) return;
            add(line);
        });
    }
    // The options of the machine: "name=value" lines, CR LF in the file.
    unsigned char options[sizeof l.options];
    const unsigned length = Win98PifMgr::GetNamed(record, Win98PifMgr::OptionSection, options, sizeof options - 1);
    unsigned n = 0;
    for (unsigned i = 0; i < length && options[i] && n + 1 < sizeof l.options; ++i)
        if (options[i] != '\r') l.options[n++] = (char)options[i];
    l.options[n] = 0;
}

// After a page of the property sheet applied its groups: the toolbar (WIN),
// the font (FNT), "Close on exit" (PRG), Full-screen or Window (VID) and
// the Misc page take effect in the running window, as they do under
// WINOLDAP; memory, the machine and the sound options wait for the next
// start of the program.
void Application::DosVmReloadSettings()
{
    auto &d = *dos_vm;
    auto *record = new Win98PifMgr::Record;
    if (!record) return;
    if (d.props_path[0] && PifMgrOpenPath(d.props_path, *record))
    {
        unsigned char win[38];
        Win98PifMgr::Get(*record, Win98PifMgr::GroupWin, win, sizeof win, 0);
        const bool toolbar = (Win98PifMgr::Detail::Word(win) & 2) != 0;
        const unsigned font_before = d.fnt_flags | d.fnt_width << 16 | d.fnt_height << 24;
        const bool fast_before = d.launch.fast_paste;
        DosVmLiveSettings(*record, false);
        // "Fast pasting" takes effect at the next paste (Windows 98: a paste
        // after it was switched off came through the keyboard interrupt).
        if (d.launch.fast_paste != fast_before && d.session)
            if (const auto *provider = DosVm::Current())
                if (provider->PasteMode) provider->PasteMode(provider->owner, d.session, d.launch.fast_paste);
        // The Font page chose another size: the window draws with it now,
        // and the size box shows it.
        if ((d.fnt_flags | d.fnt_width << 16 | d.fnt_height << 24) != font_before)
        {
            DosVmFillFontBox();
            d.client_width = d.client_height = 0;
            DosVmScale();
        }
        unsigned char prg[Win98PifMgr::PrgBytes];
        if (Win98PifMgr::GetPrg(*record, prg, sizeof prg, 0))
        {
            const unsigned hotkey = Win98PifMgr::Detail::Word(prg + Win98PifMgr::PrgHotKey);
            if (hotkey != d.hotkey && d.window) Send(d.window, 0x32, hotkey, 0);
            d.hotkey = hotkey;
            // "Close on exit" of the Program page decides at the end of the
            // program, also when the sheet of the running window changed it
            // (Windows 95 and 98: the window goes with the program then).
            d.launch.close_on_exit = (Win98PifMgr::Detail::Word(prg + Win98PifMgr::PrgFlags) & Win98PifMgr::PrgCloseOnExit) != 0;
            if (DosVm::EndsWithProgram() && !(record->flags & Win98PifMgr::RecordFileNamed)) d.launch.close_on_exit = true;
        }
        // Full-screen or Window of the Screen page: the window changes at
        // once, as WINOLDAP's does. Only a change of the setting does it;
        // Alt+Enter in between leaves it as it is.
        unsigned char vid[12] = {};
        if (Win98PifMgr::Get(*record, Win98PifMgr::GroupVid, vid, sizeof vid, 0))
        {
            const bool fullscreen = (Win98PifMgr::Detail::Word(vid) & 0x0100) != 0;
            if (fullscreen != d.launch.fullscreen)
            {
                d.launch.fullscreen = fullscreen;
                if (d.window && !d.finished) DosVmFullscreen(fullscreen);
            }
        }
        if (toolbar != d.toolbar)
        {
            d.toolbar = toolbar;
            if (toolbar) DosVmLoadToolbar();
            d.client_width = d.client_height = 0; // the frame fits the strip again
            DosVmScale();
        }
        if (log)
        {
            char text[120];
            snprintf(text, sizeof text, "DOSVM settings reloaded toolbar=%u background=%u warn=%u altenter=%u quickedit=%u exclusive=%u",
                     d.toolbar ? 1u : 0u, d.background ? 1u : 0u, d.warn_close ? 1u : 0u, d.alt_enter ? 1u : 0u,
                     d.quickedit ? 1u : 0u, d.exclusive ? 1u : 0u);
            log(text);
        }
    }
    delete record;
}

// Alt+Enter, and the PIF's "full screen": the window drops its frame and
// covers the screen, and back. Win98 asks the display driver for the DOS
// mode instead; the desktop is not visible either way.
void Application::DosVmFullscreen(bool on)
{
    auto &d = *dos_vm;
    if (!d.window || d.fullscreen == on) return;
    if (on && HostKeepsDosWindows())
    {
        // The window stays a window; the host shows its picture alone over
        // the display, and the same keys bring the window back.
        AskHostDosFullscreen(d.window, d.Strip());
        if (log) log("DOSVM full screen asked of the host");
        return;
    }
    d.fullscreen = on;
    if (on)
    {
        User::GetWindowRect(d.window, &d.windowed_rect);
        d.windowed_style = User::Style(d.window);
        User::SetStyle(d.window, (d.windowed_style & ~0x00cf0000u) | 0x80000000u); // WS_POPUP without frame
        User::MoveWindow(d.window, 0, 0, (int)ScreenWidth, (int)ScreenHeight);
        // Win98 gives the whole display to the VM; nothing of the desktop,
        // not even the taskbar that is always on top, shows. The
        // window goes above the topmost windows while it has the screen.
        User::OrderWindow(d.window, ~0u); // HWND_TOPMOST
    }
    else
    {
        User::OrderWindow(d.window, ~1u); // HWND_NOTOPMOST
        User::SetStyle(d.window, d.windowed_style);
        User::MoveWindow(d.window, d.windowed_rect.left, d.windowed_rect.top,
                         d.windowed_rect.right - d.windowed_rect.left, d.windowed_rect.bottom - d.windowed_rect.top);
        d.client_width = d.client_height = 0; // the next picture fits the window again
    }
    DosVmLayout();
    DosVmScale();
    // The pointer goes with the display and comes back with the window.
    if (on) { const unsigned cursor[1] = {0}; Api("SetCursor", cursor); }
    else DosVmRestoreCursor();
    if (log)
    {
        char text[80];
        snprintf(text, sizeof text, "DOSVM fullscreen=%u", on ? 1u : 0u);
        log(text);
    }
}

// The console program DOS waits for, and what connects it to the DOS machine:
// ping, ipconfig or a compiler at the MS-DOS Prompt. Its console is the text
// screen as DOS left it, its keys are those of the window, and a standard
// handle DOS has led into a file (`>`, `>>`, `<`, `|`) is that file. No state
// can be saved meanwhile (DosUiStateReady), so none of it is in DosVmState.
namespace
{
struct DosConsole
{
    const Application *app = nullptr;
    unsigned files[3] = {}, same[3] = {}; // the handles of redirected files
    DosVm::ConsoleScreen shown;           // what the machine was given last
    char title[1024] = {};
    unsigned start = 0, end = 0;          // the cursor as the console opened
    bool cursor = false;                  // the program has changed its shape
    char *paste = nullptr;                // text still to be typed into the console
    unsigned paste_at = 0;
    unsigned long long control = 0;       // when it was given Ctrl+C or Break last
};
DosConsole dos_consoles[64];
DosConsole *FindDosConsole(const Application *app)
{
    for (auto &c : dos_consoles) if (c.app == app) return &c;
    return nullptr;
}
}
bool Application::DosConsoleOpen(const DosVm::WindowsLaunch &launch, unsigned rows, unsigned (&handles)[3])
{
    auto &d = *dos_vm;
    const auto *provider = DosVm::Current();
    DosConsole *link = FindDosConsole(this) ? nullptr : FindDosConsole(nullptr);
    if (!link || !provider || !provider->ScreenText || !provider->ConsoleOutput) return false;
    DosVm::ConsoleScreen screen;
    unsigned start = 0, end = 0, height = 0;
    if (!provider->ScreenText(provider->owner, d.session, screen.columns, screen.rows, screen.cells, 80 * 50)) screen.columns = 80, screen.rows = 25;
    if (screen.rows > rows) screen.rows = rows;
    if (provider->TextCursor) provider->TextCursor(provider->owner, d.session, screen.column, screen.row, start, end, height);
    if (!OpenConsoleScreen(screen, d.shown_title)) return false;
    *link = DosConsole();
    link->app = this;
    ConsoleScreenNow(link->shown, link->title, sizeof link->title);
    link->start = link->shown.start;
    link->end = link->shown.end;
    link->shown.start = ~0u;
    link->shown.end = 0;
    const unsigned security = Allocate(12);
    for (unsigned i = 0; i < 3; ++i)
    {
        const auto &from = launch.standard[i];
        handles[i] = from.kind == DosVm::StandardHandle::Closed ? 0 : standard_handles[i];
        link->same[i] = from.same < i ? from.same : i;
        if (from.kind != DosVm::StandardHandle::File) continue;
        if (link->same[i] != i) { handles[i] = handles[link->same[i]]; continue; }
        char path[260];
        const bool device = from.path[1] != ':';
        if (device || !DosVmWindowsPath(from.path, path)) snprintf(path, sizeof path, "%.259s", from.path);
        const unsigned name = String(path);
        if (!name || !security) continue;
        Write32(security, 12);
        Write32(security + 4, 0);
        Write32(security + 8, 1);
        const unsigned create[] = {name, (from.read ? 0x80000000u : 0) | (from.write ? 0x40000000u : 0), 3, security, 3, 0, 0};
        const unsigned file = Api("CreateFileA", create);
        Free(name);
        if (log)
        {
            char text[400];
            snprintf(text, sizeof text, "DOSVM standard handle %u file=\"%s\" position=%u handle=%08x error=%u", i, path, from.position,
                     file, file == ~0u ? last_error : 0);
            log(text);
        }
        if (file == ~0u) continue;
        const unsigned seek[] = {file, from.position, 0, 0};
        if (!device) Api("SetFilePointer", seek);
        handles[i] = link->files[i] = file;
    }
    if (security) Free(security);
    return true;
}
// Each turn of the window: the screen of the console to the machine, its
// title to the window, and the text of a paste into the console.
void Application::DosConsoleShow()
{
    auto &d = *dos_vm;
    const auto *provider = DosVm::Current();
    DosConsole *link = FindDosConsole(this);
    if (!link || !provider || !d.session) return;
    while (link->paste && ConsoleKeyRoom() >= 2)
    {
        const unsigned char c = (unsigned char)link->paste[link->paste_at++];
        if (!c) { delete[] link->paste; link->paste = nullptr; break; }
        // CR LF, LF and CR end a line alike.
        if (c == 10 && link->paste_at > 1 && link->paste[link->paste_at - 2] == 13) continue;
        const unsigned key = c == 10 ? 13 : c;
        ConsoleKey(key == 13 ? 13 : 0, key, true, 0, false);
        ConsoleKey(key == 13 ? 13 : 0, key, false, 0, false);
    }
    static DosVm::ConsoleScreen now;
    char title[sizeof link->title] = {};
    ConsoleScreenNow(now, title, sizeof title);
    if (!now.columns) return;
    if (now.start != link->start || now.end != link->end) link->cursor = true;
    if (!link->cursor) now.start = ~0u, now.end = 0;
    if (memcmp(&now, &link->shown, sizeof now))
    {
        link->shown = now;
        provider->ConsoleOutput(provider->owner, d.session, now);
    }
    if (strcmp(title, link->title))
    {
        snprintf(link->title, sizeof link->title, "%s", title);
        snprintf(d.shown_title, sizeof d.shown_title, "%s", title);
        User::SetWindowText(d.window, title);
    }
}
// A key of the window. The machine still gets the release of a key that went
// down for it, the Enter that started the program first of all.
bool Application::DosConsoleKey(unsigned vk, unsigned lp, bool down)
{
    auto &d = *dos_vm;
    const unsigned scan = (lp >> 16) & 0xff;
    const bool extended = (lp >> 24) & 1;
    if (!FindDosConsole(this) || (!down && scan < 128 && d.keys_down[extended][scan])) return false;
    const auto held = [&](unsigned key) { const unsigned a[] = {key}; return (Api("GetKeyState", a) & 0x8000) != 0; };
    // Ctrl+C is a character for a program that reads without
    // ENABLE_PROCESSED_INPUT; Break never is.
    if (down && (vk == 3 || (vk == 'C' && held(0x11) && !held(0x12) && ConsoleProcessesInput())))
    {
        if (!((lp >> 30) & 1))
        {
            FindDosConsole(this)->control = Now();
            ConsoleControlAll(vk == 3 ? 1 : 0, false);
        }
        return true;
    }
    unsigned char characters[2] = {};
    int count = User::TranslateKey(vk, lp, characters);
    if (count < 0) count = 0; // a dead key waits for the next one
    if (count && (characters[0] >= 0x80 || characters[1] >= 0x80))
        if (const unsigned text = Allocate(4))
        {
            Store(text, characters, 2);
            const unsigned convert[] = {text, text, 2};
            Api("CharToOemBuffA", convert);
            Read(text, characters, 2);
            Free(text);
        }
    if (count == 2) ConsoleKey(vk, characters[0], down, scan, extended);
    ConsoleKey(vk, count ? characters[count - 1] : 0, down, scan, extended);
    return true;
}
bool Application::DosConsolePaste(const char *text)
{
    DosConsole *link = FindDosConsole(this);
    if (!link) return false;
    const unsigned old = link->paste ? (unsigned)strlen(link->paste + link->paste_at) : 0;
    char *joined = new char[old + strlen(text) + 1];
    if (old) memcpy(joined, link->paste + link->paste_at, old);
    strcpy(joined + old, text);
    delete[] link->paste;
    link->paste = joined;
    link->paste_at = 0;
    return true;
}
// The program has ended: its last screen, the places in the files, and the
// keys it has not read go to DOS (the next command, typed while it ran).
void Application::DosConsoleEnd(unsigned code)
{
    auto &d = *dos_vm;
    const auto *provider = DosVm::Current();
    unsigned positions[3] = {};
    bool interrupted = false;
    if (DosConsole *link = FindDosConsole(this))
    {
        // A program that ends right after Ctrl+C ends by it, also one that
        // has a word to say first (the statistics of PING).
        interrupted = code == 0xc000013a || (link->control && Now() - link->control < 2000000);
        DosConsoleShow();
        for (unsigned i = 0; i < 3; ++i)
            if (link->files[i])
            {
                const unsigned at[] = {link->files[i], 0, 0, 1}, close[] = {link->files[i]};
                positions[i] = Api("SetFilePointer", at);
                if (positions[i] == ~0u) positions[i] = 0;
                Api("CloseHandle", close);
                link->files[i] = 0;
            }
    }
    if (provider && provider->WindowsProgramDone && d.session)
        provider->WindowsProgramDone(provider->owner, d.session, code, interrupted, positions);
    if (!FindDosConsole(this)) return;
    unsigned vk = 0, scan = 0;
    bool extended = false, down = false;
    while (provider && d.session && TakeConsoleKey(vk, scan, extended, down))
        if (scan && scan < 128 && (down || d.keys_down[extended][scan]))
        {
            provider->Key(provider->owner, d.session, vk, scan, extended, down);
            d.keys_down[extended][scan] = down;
            d.keys_down_vk[extended][scan] = vk;
        }
    DosConsoleDrop(false);
    d.shown_title[0] = 0;
    DosVmTitle();
}
void Application::DosConsoleDrop(bool terminate)
{
    DosConsole *link = FindDosConsole(this);
    if (!link) return;
    if (terminate) ConsoleControlAll(2, true);
    delete[] link->paste;
    *link = DosConsole();
    FreeConsoleState();
    memset(standard_handles, 0, sizeof standard_handles);
}

// A Windows program DOS was asked to run: the child of this process, started
// the way WINOLDAP starts it, with the DOS current directory. For one with
// windows the DOS side has already gone on; Win98's prompt does not wait
// either.
void Application::DosVmRunWindowsProgram(const DosVm::WindowsLaunch &launch)
{
    const char *program = launch.program, *arguments = launch.arguments, *directory = launch.directory;
    const bool wait = launch.wait;
    unsigned handles[3] = {};
    char *given = TakeDosConsoleStart(this); // the line of StartDosVm for a console program
    const char *title = given ? given + strlen(given) + 1 : "";
    const bool in_box = wait && DosConsoleOpen(launch, given ? 24 : 50, handles);
    char windows_program[260], windows_directory[260], line[600];
    if (!DosVmWindowsPath(program, windows_program)) snprintf(windows_program, sizeof windows_program, "%s", program);
    if (!directory[0] || !DosVmWindowsPath(directory, windows_directory)) snprintf(windows_directory, sizeof windows_directory, "%s", directory);
    if (given) snprintf(windows_directory, sizeof windows_directory, "%s", files.current);
    if (arguments[0]) snprintf(line, sizeof line, "\"%s\" %s", windows_program, arguments);
    else snprintf(line, sizeof line, "\"%s\"", windows_program);
    const unsigned text = String(given && *given ? given : line), dir = windows_directory[0] ? String(windows_directory) : 0;
    const unsigned file = given ? String(program_name) : 0, name = *title ? String(title) : 0;
    const unsigned startup = Allocate(68), information = Allocate(16);
    unsigned result = 0;
    if (text && startup && information)
    {
        unsigned char zero[68] = {};
        Store(startup, zero, sizeof zero);
        Write32(startup, 68);
        // Without STARTF_USESTDHANDLES the program has the standard handles
        // of the console.
        if (given)
        {
            for (unsigned i = 2; i < 17; ++i) Write32(startup + i * 4, startup_info[i]);
            Write32(startup + 12, name);
        }
        else if (in_box)
        {
            Write32(startup + 44, 0x100); // STARTF_USESTDHANDLES
            for (unsigned i = 0; i < 3; ++i) Write32(startup + 56 + i * 4, handles[i]);
        }
        Store(information, zero, 16);
        const unsigned a[] = {file, text, 0, 0, in_box ? 1u : 0u, 0, 0, dir, startup, information};
        result = ProcessApi("CreateProcessA", a);
        if (result)
        {
            const unsigned process[] = {Read32(information)}, thread[] = {Read32(information + 4)};
            ThreadApi("CloseHandle", thread);
            // A console program is waited for: the loop watches the handle.
            if (wait && dos_vm && !dos_vm->waiting_process) dos_vm->waiting_process = process[0];
            else ThreadApi("CloseHandle", process);
        }
    }
    if (log)
    {
        char message[800];
        snprintf(message, sizeof message, "DOSVM windows program %s result=%u error=%u", line, result, last_error);
        log(message);
    }
    // Win98 reports a program it cannot run; the DOS side gets an error level.
    if (wait && !result && dos_vm && dos_vm->session) DosConsoleEnd(1);
    if (text) Free(text);
    delete[] given;
    if (file) Free(file);
    if (name) Free(name);
    if (dir) Free(dir);
    if (startup) Free(startup);
    if (information) Free(information);
}

// A new picture of the machine: keep its pixels and show them.
void Application::DosVmFrame(const DosVm::Frame &frame)
{
    auto &d = *dos_vm;
    if (frame.width != d.raw_width || frame.height != d.raw_height || !d.raw)
    {
        delete[] d.raw;
        d.raw = new unsigned[(size_t)frame.width * frame.height];
        d.raw_width = frame.width;
        d.raw_height = frame.height;
    }
    memcpy(d.raw, frame.pixels, (size_t)frame.width * frame.height * 4);
    d.seen = frame.serial;
    DosVmScale();
}

#ifdef NEO98_DOS_VOODOO
// The 3dfx Voodoo of the machine: every frame the card drew since the last
// turn goes through the GPU backend, and while the card's output is on, its
// picture is the window's. In a window the card is drawn at the resolution
// of the program. When the window has the whole display (the full screen of
// Win98, or the host shows it alone), the card is drawn at the largest whole
// multiple that fits the host's output, and that picture goes to the host as
// it is (User::SetOverlay), the way the Glide driver of the Windows side
// shows its front buffer; NEO98_VOODOO_SCALE names the multiple instead.
void Application::DosVmVoodoo()
{
    auto &d = *dos_vm;
    const auto *provider = DosVm::Current();
    if (!d.launch.voodoo_host || !provider->VoodooFrame || !gpu_backend) return;
    const bool whole_display = d.fullscreen || (d.window && HostZoomedWindow() == d.window);
    DosVoodooFrame frame;
    bool changed = false;
    bool inactive_status = false;
    // A machine far ahead is caught up over the next turns; the window's
    // messages are served in between.
    for (unsigned n = 0; n < 4 && provider->VoodooFrame(provider->owner, d.session, frame); ++n)
    {
        // A frame the program cut with a read of the linear frame buffer:
        // its thread goes on when the frame is done with, drawn or not.
        struct Drawn
        {
            const DosVm::Provider *provider;
            DosVm::Session *session;
            bool wanted;
            ~Drawn() { if (wanted && provider->VoodooDrawn) provider->VoodooDrawn(provider->owner, session); }
        } drawn = {provider, d.session, frame.read_mask != 0};
        if (frame.read_mask) d.voodoo_read = Now();
        if (!d.voodoo)
        {
            if (!frame.active) { inactive_status = true; continue; }
            d.voodoo = new DosVoodoo::Renderer(*gpu_backend, process_id | 0x20000000u);
        }
        unsigned scale = 1;
        if (const char *text = getenv("NEO98_VOODOO_SCALE")) scale = unsigned(atoi(text));
        else if (whole_display && frame.width && frame.height)
        {
            int host_width = 0, host_height = 0;
            User::HostOutput(host_width, host_height);
            const unsigned fit_x = unsigned(host_width > 0 ? host_width : 0) / frame.width;
            const unsigned fit_y = unsigned(host_height > 0 ? host_height : 0) / frame.height;
            scale = fit_x < fit_y ? fit_x : fit_y;
        }
        DosVoodooReadback *readback = provider->VoodooReadback ? provider->VoodooReadback(provider->owner, d.session) : nullptr;
        const bool was_active = d.voodoo->Active();
        const unsigned long long before = Now();
        if (d.voodoo->Draw(frame, scale, readback)) changed = true;
        d.voodoo_time += Now() - before;
        if (log && was_active != d.voodoo->Active())
        {
            // The card's output goes on and off: the size it was set to, and
            // at the end what was drawn and what a frame cost the host.
            char text[200];
            const unsigned long long frames = d.voodoo->Frames();
            snprintf(text, sizeof text, "DOSVM voodoo output=%u size=%ux%u scale=%u frames=%llu triangles=%llu draw_us=%llu reads=%llu",
                     d.voodoo->Active() ? 1u : 0u, frame.width, frame.height, scale < 1 ? 1u : scale > 8 ? 8u : scale, frames,
                     d.voodoo->Triangles(), frames ? d.voodoo_time / frames : 0, d.voodoo->Reads());
            log(text);
        }
    }
    if (!d.voodoo)
    {
        // A restored UI may still show its saved card picture while the
        // restored core already gives the monitor to VGA. Its first status
        // is authoritative even though no GPU renderer needed rebuilding.
        if (inactive_status && d.voodoo_shown)
        {
            d.voodoo_shown = false;
            d.seen = ~d.seen;
            DosVmRestoreCursor();
        }
        return;
    }
    // The picture as it was drawn is the host's only while the window has
    // the display; it goes the moment the window is a window again, whether
    // the card drew since or not, or the host would keep showing it.
    const bool overlay = d.voodoo->Active() && whole_display && d.voodoo->FullWidth() != d.voodoo->Width();
    if (d.voodoo_overlay && !overlay) User::ClearOverlay();
    if (changed && d.voodoo->Active())
    {
        DosVm::Frame picture;
        picture.pixels = d.voodoo->Picture();
        picture.width = d.voodoo->Width();
        picture.height = d.voodoo->Height();
        picture.serial = d.seen;
        d.voodoo_shown = true;
        DosVmFrame(picture);
    }
    else if (!d.voodoo->Active() && d.voodoo_shown)
    {
        // The VGA has the monitor again: its newest picture, whatever its
        // number.
        d.voodoo_shown = false;
        d.seen = ~d.seen;
        DosVmRestoreCursor();
    }
    if (overlay && (changed || !d.voodoo_overlay))
        User::SetOverlay(d.voodoo->Full(), int(d.voodoo->FullWidth()), int(d.voodoo->FullHeight()));
    d.voodoo_overlay = overlay;
}
#endif

// The output can return to VGA without another WM_SETCURSOR: USER caches
// the client hit. Only restore a pointer this process left hidden.
void Application::DosVmRestoreCursor()
{
    if (!dos_vm || User::PointerOwner() != this || User::PointerShape()) return;
    Gdi::POINT point = {};
    User::CursorPosition(&point);
    const unsigned hwnd = dos_vm->window;
    DefaultSetCursor(hwnd, hwnd, User::FrameHitTest(hwnd, point.x, point.y) | (0x0200u << 16));
}

// The end of the machine, from the program's end or from the window.
// The window goes, because its program ended and it closes or because it
// is closed (not when the host ends the session, to load a state or to
// quit): WINOLDAP keeps its place in the program's own PIF, the
// WIN group's cells, the text area, the window's size and its placement
// (measured in Windows 98 SE with tools/dos_window_fixture.c: a window moved
// to 40,30 and sized 412 x 259 whose program ended with "Close on exit"
// left 80, 25, 400, 200, 412, 259, the length 22, flags 0, SW_SHOWNORMAL,
// -1,-1, -1,-1 and 40,30,452,289; a program without a PIF of its own
// got none).
void Application::DosVmKeepPlace()
{
    auto &d = *dos_vm;
    if (!d.own_pif || !d.props_path[0] || !d.window || !User::IsWindow(d.window) || d.fullscreen) return;
    Gdi::RECT text = {};
    if (d.grab && User::IsWindow(d.grab)) User::GetClientRect(d.grab, &text);
    // The window's placement, as GetWindowPlacement answers it: a window
    // closed maximized keeps its normal place with flags 2
    // (WPF_RESTORETOMAXIMIZED), SW_SHOWMAXIMIZED and the place it took
    // maximized (measured in Windows 98 SE with tools/dos_window_fixture.c,
    // "maxplace": 80 25 640 350 412 259 22 2 3 -1 -1 -4 -4 40 30 452 289;
    // the text area the maximized one, the window's size the normal one).
    const unsigned placement = Allocate(44);
    if (!placement) return;
    Write32(placement, 44);
    const unsigned get[] = {d.window, placement};
    int place[11] = {0, 1, -1, -1, -1, -1, 0, 0, 0, 0};
    if (Api("GetWindowPlacement", get))
        for (unsigned i = 0; i < 10; ++i) place[i] = (int)Read32(placement + 4 + i * 4);
    Free(placement);
    // Maximized, the group says WPF_RESTORETOMAXIMIZED as WINOLDAP wrote it.
    if (place[1] == 3) place[0] |= 2;
    const unsigned props = PifMgrOpenHandle(d.props_path);
    if (!props) return;
    unsigned char win[38] = {};
    if (PifMgrGroup(props, Win98PifMgr::GroupWin, win, sizeof win))
    {
        const int words[17] = {(int)(d.text_columns ? d.text_columns : 80), (int)(d.text_rows ? d.text_rows : 25),
                               text.right, text.bottom, place[8] - place[6], place[9] - place[7],
                               22, place[0], place[1], place[2], place[3], place[4], place[5],
                               place[6], place[7], place[8], place[9]};
        for (unsigned i = 0; i < 17; ++i)
        {
            win[4 + i * 2] = (unsigned char)words[i];
            win[5 + i * 2] = (unsigned char)(words[i] >> 8);
        }
        if (PifMgrSetGroup(props, Win98PifMgr::GroupWin, win, sizeof win)) PifMgrFlushHandle(props);
    }
    PifMgrCloseHandle(props);
}

void Application::DosVmExit(unsigned code)
{
    if (!dos_vm) { threads[0].done = true; return; }
    auto &d = *dos_vm;
#ifdef NEO98_DOS_VOODOO
    if (log && d.voodoo && d.voodoo->Frames() && d.voodoo_time)
    {
        char text[160];
        snprintf(text, sizeof text, "DOSVM voodoo end frames=%llu triangles=%llu draw_us=%llu reads=%llu", d.voodoo->Frames(),
                 d.voodoo->Triangles(), d.voodoo_time / d.voodoo->Frames(), d.voodoo->Reads());
        log(text);
        d.voodoo_time = 0;   // said once
    }
#endif
    DosConsoleDrop(true);
    if (d.session)
    {
        const auto *provider = DosVm::Current();
        if (provider) provider->Stop(provider->owner, d.session);
        d.session = nullptr;
    }
    if (d.sound) { Sound::Shared().Close(d.sound); d.sound = 0; }
    if (d.window && User::IsWindow(d.window)) CbtDestroyWindow(d.window, false);
    d.window = 0;
    if (state != Failed && state != Exited)
    {
        exit_code = code;
        state = Exited;
        FreePipes();
    }
    threads[0].result = code;
    threads[0].done = true;
}

// The picture the DOS window shows, in the pixels of the machine (the VGA's,
// or the 3dfx Voodoo's while it has the monitor), for the picture of a saved
// state; and a picture for the window to show until the machine draws again.
bool Application::DosVmPicture(const unsigned *&pixels, unsigned &width, unsigned &height) const
{
    if (!dos_vm || !dos_vm->raw || !dos_vm->raw_width || !dos_vm->raw_height) return false;
    pixels = dos_vm->raw;
    width = dos_vm->raw_width;
    height = dos_vm->raw_height;
    return true;
}
bool Application::DosVmFullscreenNow() const { return dos_vm && dos_vm->fullscreen; }
void Application::DosVmWantFullscreen(bool on)
{
    if (dos_vm && dos_vm->fullscreen != on) dos_vm->wanted_fullscreen = on ? 1 : 0;
}
void Application::DosVmShowPicture(const unsigned *pixels, unsigned width, unsigned height)
{
    if (!dos_vm || !pixels || !width || !height) return;
    delete[] dos_vm->shown;
    dos_vm->shown = new unsigned[(size_t)width * height];
    memcpy(dos_vm->shown, pixels, (size_t)width * height * 4);
    dos_vm->shown_width = width;
    dos_vm->shown_height = height;
}

void Application::FreeDosVm()
{
    if (!dos_vm) return;
    DosConsoleDrop(false);
    delete[] TakeDosConsoleStart(this);
    delete[] dos_vm->shown;
    dos_vm->shown = nullptr;
    if (dos_vm->session)
    {
        const auto *provider = DosVm::Current();
        if (provider) provider->Stop(provider->owner, dos_vm->session);
        dos_vm->session = nullptr;
    }
    if (dos_vm->sound) { Sound::Shared().Close(dos_vm->sound); dos_vm->sound = 0; }
    delete dos_vm;
    dos_vm = nullptr;
}

// The machine's side of one turn of the loop: the newest picture, the
// program's name for the title, the text geometry and the cursor, the
// background rule, the Windows programs DOS asked for, the sound into the
// mixer and the end. The loop calls it every turn; while the window's
// property sheet runs its own modal loop, the window's timer calls it with
// `modal` set, which leaves the end to the loop. False when the
// process has ended.
bool Application::DosVmService(bool modal)
{
    auto &d = *dos_vm;
    const auto *provider = DosVm::Current();
    if (!d.session || !provider) return true;
    if (provider->Microphone) provider->Microphone(provider->owner, d.session, Now());
    DosVm::Frame frame;
#ifdef NEO98_DOS_VOODOO
    DosVmVoodoo();
    if (!d.voodoo_shown)
#endif
    if (provider->NewFrame(provider->owner, d.session, d.seen, frame)) DosVmFrame(frame);
    if (d.wanted_fullscreen >= 0)
    {
        const bool on = d.wanted_fullscreen != 0;
        d.wanted_fullscreen = -1;
        DosVmFullscreen(on);
    }
    if (d.shown)
    {
        // The picture of a state that was just put in: the window shows it
        // while the machine stands.
        frame.pixels = d.shown;
        frame.width = d.shown_width;
        frame.height = d.shown_height;
        frame.serial = d.seen;
        DosVmFrame(frame);
        delete[] d.shown;
        d.shown = nullptr;
    }
    char running[9];
    provider->Program(provider->owner, d.session, running, sizeof running);
    if (strcmp(running, d.running)) { snprintf(d.running, sizeof d.running, "%s", running); DosVmTitle(); }
    if (provider->Pasting) DosVmPasteState();
    // The answer of a program asked to close: cancelled, the title goes back;
    // acknowledged, the window goes with the program, also where only the
    // shell is left.
    if (d.closing && provider->CloseAnswer)
    {
        const unsigned answer = provider->CloseAnswer(provider->owner, d.session);
        if (answer == 3)
        {
            d.closing = d.close_acknowledged = false;
            if (provider->RequestClose) provider->RequestClose(provider->owner, d.session, false);
            DosVmTitle();
        }
        else if (answer == 2)
        {
            d.close_acknowledged = true;
            if (log)
            {
                char text[80];
                snprintf(text, sizeof text, "DOSVM close acknowledged by %s", d.running[0] ? d.running : "(none)");
                log(text);
            }
        }
    }
    if (d.close_acknowledged && (!d.running[0] || !strcmp(d.running, "DOSBOX")))
    {
        if (log) log("DOSVM closed after the program acknowledged Close");
        DosVmExit(0);
        return false;
    }
    if (provider->ScreenText)
    {
        static unsigned short cells[80 * 50];
        unsigned columns = 0, rows = 0;
        // Only the geometry is wanted here; a graphics mode answers false.
        if (!provider->ScreenText(provider->owner, d.session, columns, rows, cells, 80 * 50)) columns = rows = 0;
        if (!d.screen_written)
        {
            if (columns && rows)
            {
                for (unsigned i = 0; i < columns * rows && !d.screen_written; ++i)
                {
                    const unsigned c = cells[i] & 0xff;
                    d.screen_written = c != 0 && c != ' ' && c != 0xff;
                }
            }
            // A graphics mode: a picture that is not the 640 or 720 x 400 of
            // a text mode (the first pictures may come before the cells).
            else if (d.raw && d.raw_height && d.raw_height != 400) d.screen_written = true;
        }
        if (columns != d.text_columns || rows != d.text_rows)
        {
            // A new text geometry, also the first one: the picture may have
            // come before the machine reported its cells, and a screen that
            // does not change brings no new picture, so it is built again here.
            d.text_columns = columns;
            d.text_rows = rows;
            if (d.raw) DosVmScale();
        }
        // The cursor of the text picture blinks on its own clock.
        if (d.text_picture)
        {
            const unsigned phase = (unsigned)((Now() / 266000) & 1);
            if (phase != d.cursor_phase) { d.cursor_phase = phase; DosVmScale(); }
        }
    }
    if (provider->Pause)
    {
        const bool pause = !d.background && !d.finished && User::GetForegroundWindow() != d.window;
        if (pause != d.paused) { d.paused = pause; provider->Pause(provider->owner, d.session, pause); }
    }
    DosVm::WindowsLaunch windows_launch;
    while (provider->WindowsProgram && d.session && provider->WindowsProgram(provider->owner, d.session, windows_launch))
        DosVmRunWindowsProgram(windows_launch);
    if (d.waiting_process) DosConsoleShow();
    DosVm::ClipboardCall clipboard_call;
    if (provider->TakeClipboardCall && provider->AnswerClipboardCall && d.session &&
        provider->TakeClipboardCall(provider->owner, d.session, clipboard_call))
    {
        DosVmClipboardCall(clipboard_call);
        if (d.session) provider->AnswerClipboardCall(provider->owner, d.session, clipboard_call);
    }
    if (d.waiting_process && d.session)
    {
        const unsigned out = Allocate(4);
        unsigned code = 259;
        if (out)
        {
            const unsigned arguments2[] = {d.waiting_process, out};
            if (ProcessApi("GetExitCodeProcess", arguments2)) code = Read32(out);
            Free(out);
        }
        if (code != 259)
        {
            const unsigned close[] = {d.waiting_process};
            ThreadApi("CloseHandle", close);
            d.waiting_process = 0;
            DosConsoleEnd(code);
            if (log)
            {
                char text[120];
                snprintf(text, sizeof text, "DOSVM windows program done code=%u", code);
                log(text);
            }
        }
    }
    if (d.sound)
    {
        // The machine's sound goes to the pacer the mixer plays it from, at
        // the pace of the sound card (src/dos_vm_sound.h).
        short samples[2048 * 2];
        unsigned got;
        while ((got = provider->Audio(provider->owner, d.session, samples, 2048)) != 0)
        {
            Sound::Lock();
            d.sound_pacer.Push(samples, got);
            Sound::Unlock();
        }
        if (log && getenv("NEO98_TRACE_AUDIO"))
        {
            Sound::Lock();
            const unsigned underruns = d.sound_pacer.Underruns(), cuts = d.sound_pacer.Cuts();
            const unsigned queued = d.sound_pacer.Queued(), target = d.sound_pacer.Target();
            const double speed = d.sound_pacer.Speed();
            Sound::Unlock();
            if (underruns != d.sound_underruns || cuts != d.sound_cuts)
            {
                char text[160];
                snprintf(text, sizeof text, "DOSVM audio %s queued=%u target=%u speed=%.4f underruns=%u cuts=%u",
                         cuts != d.sound_cuts ? "catch-up" : "underrun", queued, target, speed, underruns, cuts);
                log(text);
                d.sound_underruns = underruns;
                d.sound_cuts = cuts;
            }
        }
    }
    unsigned code = 0;
    bool crashed = false;
    char message[256] = {};
    if (!modal && !d.finished && provider->Finished(provider->owner, d.session, code, crashed, message, sizeof message))
    {
        d.finished = true;
        d.exit_code = code;
        // The mouse a program held by its steps is Windows' again.
        if (d.captured && !d.exclusive) DosVmReleaseMouse();
        if (log)
        {
            char text[400];
            snprintf(text, sizeof text, "DOSVM finished code=%u crashed=%u close=%u %s", code, crashed ? 1u : 0u,
                     d.launch.close_on_exit ? 1u : 0u, message);
            log(text);
        }
        if (crashed || code)
        {
            char error[320];
            snprintf(error, sizeof error, "%s (DOS exit code %u)", message[0] ? message : "DOS program failed", code);
            ReportDosFailure(d.props_path, error);
        }
        // Without "Close on exit" the window stays as "Finished - " when the
        // program has shown something; one that never did closes it all the
        // same, as WINOLDAP does (tools/dos_title_fixture.c: a program of a
        // PIF of its own with "Close on exit" off that prints a line, or its
        // batch file that echoes one, stays; one that prints nothing goes).
        // The clipboard a program left open is closed with its end.
        if (d.clip_open)
        {
            const unsigned none[1] = {0};
            Api("CloseClipboard", none);
            d.clip_open = false;
        }
        // A program that ended at the last key of a paste, without asking
        // for another: Windows 95 and 98 never end that paste, and
        // the window stays as it is, neither closed nor "Finished - ",
        // whatever the PIF says; keys do nothing, Close closes it without a
        // question (tools/dos_clipboard_fixture.c).
        if (!crashed && !d.closing && provider->PasteUnended && provider->PasteUnended(provider->owner, d.session))
        {
            d.paste_unended = true;
            if (d.fullscreen) DosVmFullscreen(false);
            DosVmRestoreCursor();
            provider->Stop(provider->owner, d.session);
            d.session = nullptr;
            return true;
        }
        // A program Windows would have ended with an illegal operation:
        // WINOLDAP's box first, then the window goes.
        if (crashed && provider->Illegal)
        {
            unsigned reason = 0;
            char place[24] = {};
            if (provider->Illegal(provider->owner, d.session, reason, place, sizeof place)) DosVmIllegalBox(reason, place);
        }
        if (d.launch.close_on_exit || crashed || d.closing || !d.screen_written)
        {
            DosVmKeepPlace();
            DosVmExit(code);
            return false;
        }
        // Win98 keeps the window with the last screen and "Finished -";
        // a program that ended in the full screen gives the display back to
        // the desktop, where its window waits.
        if (d.fullscreen) DosVmFullscreen(false);
        // The last screen stays in the window; the pointer over it is Windows' again.
        DosVmRestoreCursor();
        provider->Stop(provider->owner, d.session);
        d.session = nullptr;
        DosVmTitle();
    }
    return true;
}

// Frames of sound of the DOS machines that lie in the mixer and are not
// played yet: with what the machines still hold themselves, the delay of
// their sound. The line of a pause prints it.
unsigned Application::DosVmSoundQueued()
{
    unsigned long long frames = 0;
    for (auto *process : session_processes)
        if (process && process->dos_vm && process->dos_vm->sound)
        {
            Sound::Lock();
            frames += process->dos_vm->sound_pacer.Queued();
            Sound::Unlock();
        }
    return (unsigned)frames;
}

// The one thread of the DOS process: the window's message loop, the pictures
// of the machine into the window, its sound into the mixer, and the end.
void Application::RunDosVm()
{
    auto &d = *dos_vm;
    const auto *provider = DosVm::Current();
    // MS-DOS mode leaves Windows: the program ends the session as
    // ExitWindowsExec does (WM_QUERYENDSESSION and WM_ENDSESSION with no
    // flags, "SystemExit", ExitKernel with EW_EXITANDEXECAPP), and the host
    // starts the machine again with this program alone, in DOS, and Windows
    // after it (Application::SessionExitToDos). A program that refuses the
    // end of the session keeps Windows, and nothing runs. Without a host
    // that can start again the program runs in the session, full screen.
    if (d.launch.dos_mode && !dos_mode_boot && HasSessionEndHook())
    {
        // "Warn before entering MS-DOS mode": WINOLDAP's question, string
        // 318 of WINOA386.MOD, Yes and No; No leaves Windows as it is. The
        // box's title and icon are those of WINOLDAP's other questions (the
        // program's title, the exclamation mark; not measured).
        if (d.dos_mode_warn)
        {
            char question[512];
            DosVmWoaText(318, "This program is set to run in MS-DOS mode and cannot run while other programs are running. "
                              "All other programs will close if you choose to continue. \r\n\r\nDo you want to continue?",
                         question, sizeof question);
            const unsigned answer = MessageBox(0, question, d.title, 0x34); // MB_YESNO | MB_ICONEXCLAMATION
            if (log)
            {
                char text[400];
                snprintf(text, sizeof text, "DOSVM MS-DOS mode: asked for %s, answer %u", dos_mode_program, answer);
                log(text);
            }
            if (answer != 6) { DosVmExit(0); return; }
        }
        if (log)
        {
            char text[400];
            snprintf(text, sizeof text, "DOSVM MS-DOS mode: Windows ends for %s", dos_mode_program);
            log(text);
        }
        // A program that did not close keeps Windows: string 319, "One or
        // more programs did not close. Quit your other programs, and then
        // try again."
        if (!EndSession(0, SessionExitToDos))
        {
            char text[256];
            DosVmWoaText(319, "One or more programs did not close. Quit your other programs, and then try again.", text,
                         sizeof text);
            MessageBox(0, text, d.title, 0x30); // MB_OK | MB_ICONEXCLAMATION
        }
        DosVmExit(0);
        return;
    }
    if (!DosVmCreateWindow()) { ReportDosFailure(d.props_path, Error()); DosVmExit(0xc0000142u); return; }
    char error[256] = {};
#ifdef NEO98_DOS_VOODOO
    // With a GPU backend that draws the pixel pipeline of the card, the
    // machine hands over what its 3dfx Voodoo draws; without one it draws
    // the card itself, in software. NEO98_VOODOO_SOFTWARE asks for that too.
    d.launch.voodoo_host = gpu_backend && gpu_backend->Glide() && provider->VoodooFrame && !getenv("NEO98_VOODOO_SOFTWARE");
#endif
    DosCountry(); // the machine takes it from DosVm::Country
    d.session = provider->Start(provider->owner, d.launch, error, sizeof error);
    if (log)
    {
        char text[120];
        snprintf(text, sizeof text, "DOSVM session process=%u window=%u session=%p", process_id, d.window, (void *)d.session);
        log(text);
    }
    if (!d.session)
    {
        char text[320];
        snprintf(text, sizeof text, "The DOS machine refused the program: %s", error);
        Fail(text);
        ReportDosFailure(d.props_path, text);
        DosVmExit(0xc0000142u);
        return;
    }
    d.sound = Sound::Shared().OpenGenerator(
        [](void *owner, short *out, unsigned frames) { static_cast<DosVm::SoundPacer *>(owner)->Render(out, frames); },
        &d.sound_pacer);
    RunDosVmLoop();
}
bool Application::SavedDosUiThread(unsigned index) const
{
    if (index || !dos_vm || !dos_vm->window || !User::IsWindow(dos_vm->window)) return false;
    const auto &t = threads[0];
    return t.host_frame_count && t.host_frames[0].kind == HostDosUiRoot && t.host_frames[0].d == 1 &&
           t.host_frames[0].a == dos_vm->window;
}
bool Application::DosUiStateReady(char *why, size_t bytes, bool require_session) const
{
    const char *error = nullptr;
    if (!dos_vm || !SavedDosUiThread(0)) error = "the native DOS UI root is not initialized";
    else if (require_session && !dos_vm->session) error = "the DOS provider is not attached";
    else if (dos_vm->finished || dos_vm->closed || dos_vm->waiting_process) error = "the DOS UI is ending or owns a Windows child";
    else if (!cpu || (cpu->Backend() != CpuBackend::None && cpu->Backend() != CpuBackend::Unicorn && cpu->Backend() != CpuBackend::Native)) error = "the DOS UI uses an unsupported processor";
#ifdef NEO98_DOS_VOODOO
    else if (dos_vm->voodoo && !dos_vm->voodoo->Healthy()) error = "the DOS UI Voodoo renderer failed to draw its buffers";
    else if (dos_vm->voodoo_overlay) error = "the DOS UI Voodoo renderer overlay is outside this provider";
#endif
    if (!error)
        for (unsigned i = 1; i < 16; ++i)
            if (threads[i].fiber && !threads[i].fiber->Finished()) { error = "the DOS UI has another native thread"; break; }
    if (!error)
        for (unsigned i = 1; i < threads[0].host_frame_count; ++i)
            if (!MachineState::DosUiInnerFrameSupported(threads[0].host_frames[i].kind, threads[0].host_frames[i].d))
            { if (getenv("NEO98_STATE_PROBE")) fprintf(stderr,"NEO98 DOS UI frame kind=%u phase=%u\n",threads[0].host_frames[i].kind,threads[0].host_frames[i].d);
              error = "the DOS UI has an unsupported inner host continuation"; break; }
    if (!error)
    {
        const auto &t = threads[0];
        for (unsigned i = 1; i < t.host_frame_count; ++i)
            if (t.host_frames[i].kind == 61 || (t.host_frames[i].kind == 40 && t.host_frames[i].d == 2))
            {
                const unsigned api = t.host_frames[i].kind == 61 ? i - 1 : i;
                if (api + 3 >= t.host_frame_count ||
                    !MachineState::DosUiCollectedSheet(t.host_frames[api], t.host_frames[api+1],
                                                      t.host_frames[api+2], t.host_frames[api+3]) ||
                    !PropertyWorkRecorded(0, api+2, HostPropertySheet, 1))
                { error = "the DOS UI has an incomplete PIF collection continuation"; break; }
            }
    }
    if (why && bytes) snprintf(why, bytes, "%s", error ? error : "");
    return !error;
}
void Application::DrainDosUiGraphics()
{
#ifdef NEO98_DOS_VOODOO
    if (!dos_vm || !dos_vm->session || !gpu_backend) return;
    const auto *provider = DosVm::Current();
    if (!provider || !dos_vm->launch.voodoo_host) return;
    // While USER and guest fibers stand at the captured call boundary, the
    // core may still ask for the GPU buffers of its current frame. Update
    // only this derived renderer, never FontBox/Scale or window callbacks.
    const unsigned scale = dos_vm->voodoo ? dos_vm->voodoo->Scale() : 1;
    DosVoodoo::Drain(*provider, dos_vm->session, *gpu_backend, process_id | 0x20000000u,
                           dos_vm->voodoo, scale);
#endif
}
bool Application::ExportDosLaunch(DosVm::Launch &launch) const
{
    if (!dos_vm) return false;
    launch = dos_vm->launch;
    return true;
}
bool Application::BindRestoredDosVm(DosVm::Session *session, const DosVm::Launch &launch)
{
    if (!session || !dos_vm || dos_vm->session || !SavedDosUiThread(0)) return false;
    const auto &saved = dos_vm->launch;
    if (strcmp(saved.command, launch.command) || strcmp(saved.directory, launch.directory) ||
        saved.memory_mb != launch.memory_mb || saved.xms != launch.xms || saved.ems != launch.ems ||
        saved.conventional_top != launch.conventional_top || saved.xms_kb != launch.xms_kb ||
        saved.dpmi != launch.dpmi || saved.dpmi_kb != launch.dpmi_kb || saved.ems_kb != launch.ems_kb ||
        saved.fullscreen != launch.fullscreen || saved.close_on_exit != launch.close_on_exit ||
        saved.idle_sensitivity != launch.idle_sensitivity || strcmp(saved.keyboard_layout, launch.keyboard_layout) ||
        strcmp(saved.prelude, launch.prelude) || saved.lines != launch.lines || saved.fast_paste != launch.fast_paste ||
        saved.dos_mode != launch.dos_mode || saved.hide_windows != launch.hide_windows ||
        strcmp(saved.options, launch.options) || saved.voodoo_host != launch.voodoo_host) return false;
    dos_vm->session = session;
#ifdef NEO98_DOS_VOODOO
    // The restored GPU owner starts with the core's first restore packet.
    dos_vm->voodoo_time = 0;
    dos_vm->voodoo_read = 0;
#endif
    return true;
}
void Application::ResumeDosVm()
{
    auto &t = threads[0];
    t.host_resume = true; t.host_resume_at = 1; t.host_resume_top = depth; t.host_resume_level = 0; t.tail = TailNone;
    if (t.host_frame_count > 1 || depth) ResumeInner();
    PopHostFrame();
    t.host_resume = false;
    if (state != Failed && state != Exited && dos_vm && dos_vm->session) RunDosVmLoop();
}
void Application::RunDosVmLoop()
{
    auto &d = *dos_vm;
    const bool kept = !current_thread && PushHostFrame(HostDosUiRoot, d.window, 0, 0, 1);
    struct Root { Application &app; bool kept; ~Root() { if (kept) app.PopHostFrame(); } } root{*this, kept};
    input_idle = true;
    unsigned dispatched = 0;
    while (state != Failed && state != Exited && !threads[0].done)
    {
        ++native_turns;
        ProcessSentMessages();
        for (unsigned n = 0; n < 64 && state != Failed && state != Exited; ++n)
        {
            if (current_thread == InputThread() && InputPending()) DrainInput();
            User::Message message = {};
            if (!User::PeekMessage(&message, 0, 0, 0, true, true)) break;
            // WINOLDAP takes its messages with GetMessage, so the
            // WH_GETMESSAGE hooks of the session see the keys of the window.
            MessageHook(3, 0, 1, message);
            if (state == Failed || state == Exited) break;
            if (message.message == 0x12) break; // WM_QUIT: nobody posts it here, but a hook could
            if (log && trace_calls && dispatched < 64)
            {
                char text[120];
                snprintf(text, sizeof text, "DOSVM message hwnd=%u message=%04x wp=%x lp=%x", message.hwnd, message.message, message.wparam, message.lparam);
                log(text);
                ++dispatched;
            }
            if (User::IsWindow(message.hwnd))
            {
                if (kept) GiveTail(TailRecord);
                CallWindow(message.hwnd, message.message, message.wparam, message.lparam);
            }
        }
        if (state == Failed || state == Exited) break;
        if (d.closed) { DosVmExit(d.finished ? d.exit_code : 0); break; }
        if (d.session && !DosVmService(false)) break;
        // The wait of the loop is MsgWaitForMultipleObjects with no objects,
        // QS_ALLINPUT and a deadline (block code 7): the scheduler wakes a
        // GetMessage wait (block code 1) for messages only, never at its
        // deadline, and the machine's next picture and its end arrive
        // without any message.
        auto &thread = threads[0];
        thread.block = 7;
        thread.multiwait = Thread::Multiwait{};
        thread.multiwait.message = true;
        thread.multiwait.mask = 0x04ff; // QS_ALLINPUT
        unsigned long long wait = d.session ? FrameWait : IdleWait;
#ifdef NEO98_DOS_VOODOO
        if (d.session && d.voodoo_read && Now() - d.voodoo_read < VoodooReadSpan) wait = VoodooReadWait;
#endif
        thread.deadline = Now() + wait;
        Suspend(Idle);
    }
    // The destructor frees the state before it resumes this fiber to unwind.
    if (dos_vm && (state == Failed || state == Exited)) DosVmExit(threads[0].done ? threads[0].result : exit_code);
    threads[0].done = true;
}

// The size box of the toolbar, the COMBOBOX WINOLDAP puts at the left of
// the strip: Auto, the raster sizes of APP850.FON and the TrueType sizes
// of Lucida Console, as the FNT group allows them (4 raster, 8 TrueType),
// in the owner drawn form of the Font page (a TT mark before a TrueType
// size). It exists while the strip shows; a choice takes effect at once and
// goes into the PIF (DosVmChooseFont).
void Application::DosVmFontBox()
{
    auto &d = *dos_vm;
    const bool want = d.window && d.toolbar && !d.fullscreen && d.toolbar_images;
    if (want && !d.font_box)
    {
        // CBS_DROPDOWNLIST | CBS_OWNERDRAWFIXED | CBS_HASSTRINGS | WS_VSCROLL | WS_TABSTOP | WS_CHILD
        const unsigned klass = String("COMBOBOX"), text = String("");
        if (!klass || !text) { if (klass) Free(klass); if (text) Free(text); return; }
        const unsigned arguments[] = {0, klass, text, 0x40210213u, (unsigned)ComboLeft, (unsigned)ComboTop,
                                      (unsigned)ComboWidth, 200, d.window, DosVmFontBoxId, image.Base(), 0};
        d.font_box = CreateWindow(arguments);
        Free(klass);
        Free(text);
        if (!d.font_box) return;
        // WINOLDAP's font of the box is DEFAULT_GUI_FONT (WINOA386.MOD
        // 2:3CE6h), and its width is made for eight digits of it.
        const unsigned gui[] = {17}, font[] = {d.font_box, 0x30, Api("GetStockObject", gui), 0}; // WM_SETFONT
        Api("SendMessageA", font);
        DosVmFillFontBox();
    }
    if (d.font_box && want != d.font_box_shown)
    {
        ShowWindow(d.font_box, want ? 5 : 0);
        d.font_box_shown = want;
    }
}

void Application::DosVmFillFontBox()
{
    auto &d = *dos_vm;
    if (!d.font_box) return;
    auto send = [&](unsigned message, unsigned wp, unsigned lp) {
        const unsigned a[] = {d.font_box, message, wp, lp};
        return Api("SendMessageA", a);
    };
    send(0x14b, 0, 0); // CB_RESETCONTENT
    // The items of the Font page (PifFontList): Auto, then PIFMGR's sizes
    // with their data and text.
    auto add = [&](unsigned data, const char *text) {
        const unsigned s = String(text);
        if (!s) return;
        const unsigned at = send(0x143, 0, s); // CB_ADDSTRING
        Free(s);
        if (at < 0x8000) send(0x151, at, data); // CB_SETITEMDATA
    };
    char automatic[32] = "\x01"; // PIFMGR's string: a byte 01h before "Auto"
    PifPagesString(3330, automatic + 1, sizeof automatic - 1);
    add(DosVmAutoData, automatic);
    DosVmFontSize sizes[80];
    const unsigned count = DosVmFontSizes(sizes, 80, d.fnt_flags, true);
    unsigned selected = 0;
    for (unsigned i = 0; i < count; ++i)
    {
        char text[24];
        snprintf(text, sizeof text, "\t%2u\tx\t%2u", sizes[i].width, sizes[i].height);
        add(sizes[i].data, text);
        // The size of the group, or Auto.
        if (!(d.fnt_flags & 0x10) && sizes[i].width == d.fnt_width && sizes[i].height == d.fnt_height &&
            sizes[i].truetype == ((d.fnt_flags & 0x800) != 0))
            selected = i + 1;
    }
    send(0x14e, selected, 0); // CB_SETCURSEL
}

// A size of the box: the window draws with it at once, the PIF keeps it
// (FNT: 0x10 Auto, 0x800 TrueType, the cell at +8 and +0xa), and the
// keyboard goes back to the DOS window.
void Application::DosVmChooseFont(unsigned data)
{
    auto &d = *dos_vm;
    unsigned width = 0, height = 0;
    bool truetype = false;
    const bool automatic = !DosVmFontData(data, width, height, truetype);
    if (automatic) d.fnt_flags |= 0x10;
    else
    {
        d.fnt_flags &= ~0x810u;
        if (truetype) d.fnt_flags |= 0x800;
        d.fnt_width = width;
        d.fnt_height = height;
    }
    if (const unsigned props = d.props_path[0] ? PifMgrOpenHandle(d.props_path) : 0)
    {
        unsigned char fnt[78] = {};
        if (PifMgrGroup(props, Win98PifMgr::GroupFnt, fnt, sizeof fnt))
        {
            fnt[0] = (unsigned char)d.fnt_flags;
            fnt[1] = (unsigned char)(d.fnt_flags >> 8);
            if (!automatic)
            {
                fnt[8] = (unsigned char)d.fnt_width; fnt[9] = 0;
                fnt[0xa] = (unsigned char)d.fnt_height; fnt[0xb] = 0;
            }
            if (PifMgrSetGroup(props, Win98PifMgr::GroupFnt, fnt, sizeof fnt)) PifMgrFlushHandle(props);
        }
        PifMgrCloseHandle(props);
    }
    if (log)
    {
        char text[100];
        snprintf(text, sizeof text, "DOSVM font box flags=%04x cell=%ux%u", d.fnt_flags, d.fnt_width, d.fnt_height);
        log(text);
    }
    // A size chosen in the box (measured in Windows 98 SE with
    // tools/dos_window_fixture.c, "box" and "more", at 640 x 480): the
    // window becomes as large as the text in the new size, no larger than the
    // work area with six pixels more on each side, into which it is moved
    // (8 x 12 from 22,22 became -6,22 652 x 359; 10 x 18 -6,-6 652 x 464 with
    // both scroll bars); a window that shows scroll bars, smaller than its
    // text, keeps its size as the limit (8 x 12 chosen in a window sized
    // 300 x 200 stayed 300 x 200; 7 x 12 in 652 x 464 became 572 x 359).
    // SetWindowPos may make it larger than the work area afterwards, up to
    // the whole text (812 x 509). Maximized, the window is as large as the
    // text up to the maximized size and stays maximized. Auto is chosen for
    // the window as it is.
    Gdi::RECT now = {};
    if (d.window) User::GetWindowRect(d.window, &now);
    if (automatic && d.window && !d.fullscreen && !DosVmZoomed())
    {
        d.asked_width = now.right - now.left;
        d.asked_height = now.bottom - now.top;
        d.resized = true;
    }
    Gdi::RECT work = {0, 0, (int)ScreenWidth, (int)ScreenHeight};
    User::WorkArea(&work);
    const Gdi::RECT bounds = {work.left - 6, work.top - 6, work.right + 6, work.bottom + 6};
    if (!automatic && d.window && !d.fullscreen && !DosVmZoomed())
    {
        const int most_width = bounds.right - bounds.left, most_height = bounds.bottom - bounds.top;
        const bool bars = d.grab && User::IsWindow(d.grab) && (User::Style(d.grab) & 0x00300000u); // WS_HSCROLL, WS_VSCROLL
        d.asked_width = bars ? now.right - now.left : most_width;
        d.asked_height = bars ? now.bottom - now.top : most_height;
        if (d.asked_width > most_width) d.asked_width = most_width;
        if (d.asked_height > most_height) d.asked_height = most_height;
        d.resized = false;
    }
    d.client_width = d.client_height = 0;
    DosVmScale();
    if (!automatic && d.window && User::IsWindow(d.window) && !d.fullscreen && !DosVmZoomed())
    {
        Gdi::RECT after = {};
        User::GetWindowRect(d.window, &after);
        const int width = after.right - after.left, height = after.bottom - after.top;
        int x = after.left, y = after.top;
        if (x + width > bounds.right) x = bounds.right - width;
        if (x < bounds.left) x = bounds.left;
        if (y + height > bounds.bottom) y = bounds.bottom - height;
        if (y < bounds.top) y = bounds.top;
        if (x != after.left || y != after.top)
        {
            const bool self = d.sizing_self;
            d.sizing_self = true;
            User::MoveWindow(d.window, x, y, width, height);
            d.sizing_self = self;
        }
    }
    Api("SetFocus", &d.window);
}

// The strip: button face, the font size box with "Auto" and its arrow, the
// seven flat buttons in two groups. Flat, as COMCTL32 draws a toolbar with
// TBSTYLE_FLAT: a button shows its frame only under the pointer, which this
// port does not track.
void Application::DosVmPaintToolbar(unsigned dc, int width)
{
    auto &d = *dos_vm;
    const Gdi::RECT strip = {0, 0, width, ToolbarHeight};
    Gdi::FillRect(dc, &strip, stock[1]);
    auto line = [&](int x, int y, int w, int h, unsigned brush) {
        const Gdi::RECT r = {x, y, x + w, y + h};
        Gdi::FillRect(dc, &r, brush);
    };
    // The size box is a child window of its own (DosVmFontBox).
    // The buttons: their images out of the strip of WINOA386.MOD.
    DibEng::Bitmap bitmap{reinterpret_cast<unsigned char *>(d.toolbar_images), (int)ToolbarImageWidth, (int)ToolbarImageHeight,
                          (int)ToolbarImageWidth * 4, 32};
    if (auto source = Gdi::CreateSurfaceDC(bitmap))
    {
        int x = ButtonsLeft;
        for (unsigned i = 0; i < 7; ++i)
        {
            if (GapBefore(i))
            {
                line(x + 3, ButtonTop + 2, 1, ButtonHeight - 4, stock[2]);
                line(x + 4, ButtonTop + 2, 1, ButtonHeight - 4, stock[0]);
                x += GroupGap;
            }
            // A pressed button, Mark while marking, Paste while it types and
            // Background while on, shows the sunken frame of a checked flat
            // button.
            const bool pressed = (i == 0 && d.marking) || (i == 2 && d.pasting) || (i == 5 && d.background);
            if (pressed)
            {
                line(x, ButtonTop, ButtonWidth, 1, stock[2]); line(x, ButtonTop, 1, ButtonHeight, stock[2]);
                line(x, ButtonTop + ButtonHeight - 1, ButtonWidth, 1, stock[0]); line(x + ButtonWidth - 1, ButtonTop, 1, ButtonHeight, stock[0]);
            }
            Gdi::BitBlt(dc, x + (ButtonWidth - 16) / 2 + pressed, ButtonTop + (ButtonHeight - 16) / 2 + pressed, 16, 16, source,
                        (int)(ToolbarButtons[i].image * 16), 0, 0x00cc0020);
            x += ButtonWidth;
        }
        Gdi::DeleteDC(source);
    }
    User::DrawingChanged(dc);
}

// The clipboard of the session through the same entries a program uses,
// with a text of the DOS screen, or the text it holds for Paste.
bool Application::DosVmClipboardSet(unsigned hwnd, const char *text)
{
    const unsigned n = (unsigned)strlen(text) + 1;
    const unsigned open[] = {hwnd};
    if (!Api("OpenClipboard", open)) return false;
    Api("EmptyClipboard", open);
    const unsigned alloc[] = {0x2042, n};
    const unsigned handle = Api("GlobalAlloc", alloc);
    const unsigned pointer = handle ? Api("GlobalLock", &handle) : 0;
    bool ok = pointer && Store(pointer, text, n);
    if (pointer) Api("GlobalUnlock", &handle);
    if (ok)
    {
        const unsigned set[] = {7, handle}; // CF_OEMTEXT, as WINOLDAP publishes DOS screen bytes.
        ok = Api("SetClipboardData", set) != 0;
    }
    Api("CloseClipboard", open);
    if (!ok && handle) Api("GlobalFree", &handle);
    return ok;
}
// The clipboard's text in the OEM code page, whole: a block of new[] the
// caller deletes, null without text.
char *Application::DosVmClipboardGet(unsigned hwnd)
{
    const unsigned open[] = {hwnd};
    if (!Api("OpenClipboard", open)) return nullptr;
    const unsigned format[] = {7}; // USER converts CF_TEXT/Unicode to the OEM code page.
    const unsigned handle = Api("GetClipboardData", format);
    char *text = nullptr;
    if (handle)
    {
        const unsigned lock[] = {handle};
        const unsigned pointer = Api("GlobalLock", lock);
        const unsigned size = Api("GlobalSize", lock);
        text = new char[size + 1];
        unsigned length = 0;
        if (text && (!size || Read(pointer ? pointer : handle, text, size))) length = size;
        if (text) text[length] = 0;
        Api("GlobalUnlock", lock);
    }
    Api("CloseClipboard", open);
    return text;
}

// A call of WINOLDAP's clipboard by the DOS program (INT 2Fh AX=1701h to
// 170Ah, tools/dosbox_pure_clipboard.inc), made with the clipboard functions
// of USER in the window's name, as WINOLDAP makes it. Measured in Windows 95
// OSR2 and 98 SE (tools/dos_clipboard_fixture.c, docs/DOS-WINDOW-CLIPBOARD.md):
// open stays open until close, and a second open of the program answers 1;
// empty, set, the size and the data need it open (AX=0, a size of 0
// otherwise); the data is the clipboard's as USER gives it, CF_OEMTEXT made
// of CF_TEXT and the other way round; a size is that of the block in the
// global heap of Windows, rounded up to 32 bytes, and the data fills it, its
// end zero; compact answers GlobalCompact's largest free block (00FF0000h at
// most); 170Ah answers GetDeviceCaps of the
// display.
void Application::DosVmClipboardCall(DosVm::ClipboardCall &call)
{
    auto &d = *dos_vm;
    auto rounded = [](unsigned n) { return (n + 31u) & ~31u; };
    const unsigned none[1] = {0};
    switch (call.function)
    {
    case 0x01:
        if (!d.clip_open)
        {
            const unsigned open[] = {d.window};
            d.clip_open = d.window && Api("OpenClipboard", open) != 0;
        }
        call.ax = d.clip_open ? 1 : 0;
        break;
    case 0x02:
        call.ax = d.clip_open && Api("EmptyClipboard", none) ? 1 : 0;
        break;
    case 0x03:
    {
        if (!d.clip_open || call.size > call.capacity) break;
        const unsigned alloc[] = {0x2002, call.size ? call.size : 1}; // GMEM_MOVEABLE | GMEM_DDESHARE
        const unsigned handle = Api("GlobalAlloc", alloc);
        const unsigned pointer = handle ? Api("GlobalLock", &handle) : 0;
        bool ok = pointer && (!call.size || Store(pointer, call.data, call.size));
        if (pointer) Api("GlobalUnlock", &handle);
        if (ok)
        {
            const unsigned set[] = {call.format, handle};
            ok = Api("SetClipboardData", set) != 0;
        }
        if (!ok && handle) Api("GlobalFree", &handle);
        call.ax = ok ? 1 : 0;
        break;
    }
    case 0x04: case 0x05:
    {
        if (!d.clip_open) break;
        const unsigned format[] = {call.format};
        const unsigned handle = Api("GetClipboardData", format);
        if (!handle) break;
        const unsigned size = Api("GlobalSize", &handle), block = rounded(size);
        if (call.function == 0x04)
        {
            call.ax = block & 0xffff;
            call.dx = block >> 16;
            break;
        }
        if (block > call.capacity) break;
        const unsigned pointer = Api("GlobalLock", &handle);
        memset(call.data, 0, block);
        const bool ok = !size || (pointer && Read(pointer, call.data, size));
        if (pointer) Api("GlobalUnlock", &handle);
        if (!ok) break;
        call.length = block;
        call.ax = 1;
        break;
    }
    case 0x08:
        if (!d.clip_open) break;
        Api("CloseClipboard", none);
        d.clip_open = false;
        call.ax = 1;
        break;
    case 0x09:
    {
        // WINOLDAP calls KERNEL's GlobalCompact with SI:CX: the largest free
        // block of the global heap, at most KRNL386's limit of a block
        // (00FF0000h, what Windows 98 answers with memory to spare).
        unsigned total = 0, largest = 0;
        HeapFree(total, largest);
        const unsigned answer = largest > 0x00ff0000u ? 0x00ff0000u : largest;
        call.ax = answer & 0xffff;
        call.dx = answer >> 16;
        break;
    }
    case 0x0a:
    {
        const unsigned screen[] = {0};
        const unsigned dc = Api("GetDC", screen);
        if (!dc) break;
        const unsigned query[] = {dc, call.format};
        call.ax = GdiApi("GetDeviceCaps", query) & 0xffff;
        const unsigned release[] = {0, dc};
        Api("ReleaseDC", release);
        break;
    }
    }
    if (log)
    {
        char text[120];
        snprintf(text, sizeof text, "DOSVM clipboard %02xh format=%x size=%u ax=%x dx=%x", call.function, call.format,
                 call.size, call.ax, call.dx);
        log(text);
    }
}

// The keys the machine holds down go up: the window loses the keyboard, or
// its menu takes the keys (Alt+Space: the release of Alt goes to the menu,
// and the program would keep Alt pressed, so that a later paste or typing
// came as Alt and a letter).
void Application::DosVmReleaseKeys()
{
    auto &d = *dos_vm;
    const auto *provider = DosVm::Current();
    if (!d.session || !provider) return;
    for (unsigned e = 0; e < 2; ++e)
        for (unsigned sc = 0; sc < 128; ++sc)
            if (d.keys_down[e][sc])
            {
                provider->Key(provider->owner, d.session, d.keys_down_vk[e][sc], sc, e != 0, false);
                d.keys_down[e][sc] = 0;
            }
}

// The menu has let go of the keyboard: the machine gets the shift keys that
// are down now, as Windows 95 and 98 hand the keyboard back to the DOS
// machine when the menu loop ends (WINOLDAP at WM_EXITMENULOOP). Shift held
// while the menu closed types a capital letter after it. The keys it holds
// down went up when the menu opened (DosVmReleaseKeys).
void Application::DosVmHoldShiftKeys()
{
    auto &d = *dos_vm;
    const auto *provider = DosVm::Current();
    if (!d.session || !provider) return;
    // Left and right of Shift, Ctrl and Alt: their own virtual keys when the
    // host tells them apart, else the key of either side counts as the left.
    static const struct { unsigned key, side, scan; bool extended; } keys[] = {
        {0x10, 0xa0, 0x2a, false}, {0x10, 0xa1, 0x36, false}, {0x11, 0xa2, 0x1d, false},
        {0x11, 0xa3, 0x1d, true},  {0x12, 0xa4, 0x38, false}, {0x12, 0xa5, 0x38, true}};
    for (unsigned i = 0; i < sizeof keys / sizeof *keys; ++i)
    {
        const auto &k = keys[i];
        const bool sides_known = User::PhysicalKeyDown(k.side & ~1u) || User::PhysicalKeyDown(k.side | 1u);
        const bool down = sides_known ? User::PhysicalKeyDown(k.side) : (!(k.side & 1) && User::PhysicalKeyDown(k.key));
        if (!down || d.keys_down[k.extended][k.scan]) continue;
        provider->Key(provider->owner, d.session, k.key, k.scan, k.extended, true);
        d.keys_down[k.extended][k.scan] = 1;
        d.keys_down_vk[k.extended][k.scan] = k.key;
    }
}

// Paste of the system menu and the strip: the clipboard's text in the OEM
// code page goes to the machine, which types it; the title says "Paste - "
// meanwhile (DosVmService).
void Application::DosVmPaste()
{
    auto &d = *dos_vm;
    const auto *provider = DosVm::Current();
    if (!provider || !provider->PasteText || !d.session) return;
    char *text = DosVmClipboardGet(d.window);
    if (text && text[0])
    {
        DosVmReleaseKeys();
        if (!DosConsolePaste(text)) provider->PasteText(provider->owner, d.session, text);
        if (log)
        {
            char line[80];
            snprintf(line, sizeof line, "DOSVM paste characters=%u", (unsigned)strlen(text));
            log(line);
        }
    }
    delete[] text;
    DosVmPasteState();
}

// "Paste - " before the title and the strip's Paste button down while text
// of a paste is still to be typed.
void Application::DosVmPasteState()
{
    auto &d = *dos_vm;
    const auto *provider = DosVm::Current();
    const bool pasting = d.session && provider && provider->Pasting && provider->Pasting(provider->owner, d.session);
    if (pasting == d.pasting) return;
    d.pasting = pasting;
    DosVmTitle();
    if (d.window && d.Strip())
    {
        const Gdi::RECT strip = {0, 0, 0x7fff, ToolbarHeight};
        User::InvalidateRect(d.window, &strip, false);
    }
}

// Copy of the toolbar, and Enter or a right click with QuickEdit: the
// marked block of the text screen goes to the clipboard, lines without
// their trailing blanks.
void Application::DosVmCopySelection()
{
    auto &d = *dos_vm;
    unsigned short cells[80 * 50];
    unsigned columns = 0, rows = 0;
    const auto *provider = DosVm::Current();
    if (d.selected && provider && provider->ScreenText &&
        provider->ScreenText(provider->owner, d.session, columns, rows, cells, 80 * 50) && columns && rows)
    {
        char text[80 * 50 + 200];
        unsigned n = 0;
        const int x0 = d.sel_x0 < d.sel_x1 ? d.sel_x0 : d.sel_x1, x1 = d.sel_x0 < d.sel_x1 ? d.sel_x1 : d.sel_x0;
        const int y0 = d.sel_y0 < d.sel_y1 ? d.sel_y0 : d.sel_y1, y1 = d.sel_y0 < d.sel_y1 ? d.sel_y1 : d.sel_y0;
        for (int row = y0; row <= y1 && row < (int)rows; ++row)
        {
            unsigned start = n;
            for (int column = x0; column <= x1 && column < (int)columns; ++column)
            {
                const unsigned c = cells[row * columns + column] & 0xff;
                text[n++] = c ? (char)c : ' ';
            }
            while (n > start && text[n - 1] == ' ') --n;
            // Every row ends with CR LF, the last one too, as WINOLDAP copies.
            text[n++] = '\r';
            text[n++] = '\n';
        }
        text[n] = 0;
        DosVmClipboardSet(d.window, text);
    }
    d.selected = false;
    d.selecting = false;
    d.mouse_selection = false;
    d.marking = false;
    DosVmScale();
    DosVmTitle();
}

// The exclusive mouse of the Misc page, and the mouse of a program that
// moves a pointer of its own by the motion counters: the Windows pointer is
// hidden and held in the client area, every movement goes to DOS.
void Application::DosVmCaptureMouse(const char *why)
{
    auto &d = *dos_vm;
    if (!d.window || d.captured) return;
    const unsigned rect = Allocate(16);
    if (!rect) return;
    const unsigned client[] = {d.window, rect};
    Api("GetClientRect", client);
    const unsigned map[] = {d.window, 0, rect, 2};
    Api("MapWindowPoints", map);
    Api("ClipCursor", &rect);
    Free(rect);
    const unsigned hide[] = {0};
    Api("ShowCursor", hide);
    Api("SetCapture", &d.window);
    d.captured = true;
    d.mouse_seen = false;
    if (log) { char text[120]; snprintf(text, sizeof text, "DOSVM mouse held (%s)", why); log(text); }
}
// The held pointer goes back to the middle of the picture once it has gone a
// quarter of the way to an edge, so a movement to one side never ends at
// the edge of the window: the steps of the hand reach DOS as they are, as
// VMD gives them to the DOS mouse of an exclusive VM.
void Application::DosVmRecentreMouse()
{
    auto &d = *dos_vm;
    if (!d.window || !d.captured || !d.mouse_seen) return;
    const unsigned rect = Allocate(16);
    if (!rect) return;
    const unsigned client[] = {d.window, rect};
    Api("GetClientRect", client);
    const int width = (int)Read32(rect + 8), height = (int)Read32(rect + 12) - d.Strip();
    const int cx = width / 2, cy = d.Strip() + height / 2;
    if (width < 8 || height < 8 ||
        (abs(d.mouse_x - cx) < width / 4 && abs(d.mouse_y - cy) < height / 4)) { Free(rect); return; }
    Write32(rect, (unsigned)cx);
    Write32(rect + 4, (unsigned)cy);
    const unsigned point[] = {d.window, rect};
    Api("ClientToScreen", point);
    const unsigned place[] = {Read32(rect), Read32(rect + 4)};
    Free(rect);
    // The move the warp brings is no step: it ends where the last one is taken from.
    d.mouse_x = cx;
    d.mouse_y = cy;
    Api("SetCursorPos", place);
}
void Application::DosVmReleaseMouse()
{
    auto &d = *dos_vm;
    if (!d.captured) return;
    d.captured = false;
    const unsigned none[] = {0};
    Api("ClipCursor", none);
    const unsigned show[] = {1};
    Api("ShowCursor", show);
    Api("ReleaseCapture", none);
    if (log) log("DOSVM mouse let go");
}

// A click in the strip: the seven buttons of WINOLDAP. Mark starts the
// selection of a text block with the pointer, Copy puts the block on the
// clipboard, Paste types the clipboard's text into the machine, Full screen
// switches, Background lets the machine run behind other windows or not.
// Properties opens the property sheet of the program with the pages of
// PIFMGR (src/x86_pif_pages.cpp), Font the same sheet on its Font page, the
// way WINOLDAP calls EDITPROPERTIES (PIFMGR ) with a start page.
void Application::DosVmToolbarClick(int x, int y)
{
    const unsigned tail = TakeTail();
    auto &d = *dos_vm;
    if (y < ButtonTop || y >= ButtonTop + ButtonHeight) return;
    int left = ButtonsLeft;
    for (unsigned i = 0; i < 7; ++i)
    {
        if (GapBefore(i)) left += GroupGap;
        if (x >= left && x < left + ButtonWidth)
        {
            if (log)
            {
                char text[80];
                snprintf(text, sizeof text, "DOSVM toolbar button=%s", ToolbarButtons[i].name);
                log(text);
            }
            DosVmToolbarCommand(i, tail);
            return;
        }
        left += ButtonWidth;
    }
}

// The command of a button of the strip (ToolbarButtons), also reached from
// the system menu (DosVmSystemCommand).
void Application::DosVmToolbarCommand(unsigned i, unsigned tail)
{
    auto &d = *dos_vm;
    {
        {
            switch (i)
            {
            case 0: // Mark
                d.marking = !d.marking;
                d.selected = false;
                d.selecting = false;
                d.mouse_selection = false;
                d.mark_x = d.mark_y = 0;
                DosVmScale();
                break;
            case 1: // Copy
                DosVmCopySelection();
                break;
            case 2: // Paste
                DosVmPaste();
                break;
            case 3: DosVmFullscreen(true); break;
            case 4: // Properties
            case 6: // Font
            {
                // The sheet runs a modal loop of its own; the window's timer
                // keeps the machine's pictures and sound going meanwhile.
                const unsigned window = d.window;
                const unsigned start_timer[] = {window, DosVmServiceTimer, 15, 0};
                exact_timer_request = true;
                Api("SetTimer", start_timer);
                d.sheet_open = true;
                const bool kept = (tail == TailResult || tail == TailRecord) && PushHostFrame(HostDosToolbar, window);
                if (kept) GiveTail(TailFresh);
                PifPropertySheet(d.props_path, window, i == 6 ? 1 : 0, d.title);
                FinishDosVmToolbar(window);
                if (kept) PopHostFrame();
            }
                break;
            case 5: d.background = !d.background; break;
            default: break;
            }
            // A modal sheet can return while destruction unwinds this fiber
            // after FreeDosVm. Reacquire the owner before touching its window.
            if (dos_vm)
            {
                if (i == 0) dos_vm->scrolling = false;
                DosVmTitle();
            }
            if (dos_vm && dos_vm->window) User::InvalidateRect(dos_vm->window, nullptr, false);
            if (dos_vm) DosVmRepaint();
            return;
        }
    }
}

// WM_SYSCOMMAND of WINOLDAP's items (the table of commands of its 16-bit
// module): Mark (E002h, E003h the button), Copy (E000h), Paste (E001h),
// Scroll (E004h), Font (E00Ah), Toolbar (E00Eh), Full screen (E00Fh),
// Background (E011h), Properties (E005h, E00Dh the button).
void Application::DosVmSystemCommand(unsigned command)
{
    const unsigned tail = TakeTail();
    auto &d = *dos_vm;
    switch (command)
    {
    case 0xe002: case 0xe003: DosVmToolbarCommand(0, tail); break;
    case 0xe000: DosVmToolbarCommand(1, tail); break;
    case 0xe001: DosVmToolbarCommand(2, tail); break;
    case 0xe00f: DosVmToolbarCommand(3, tail); break;
    case 0xe005: case 0xe00d: DosVmToolbarCommand(4, tail); break;
    case 0xe011: DosVmToolbarCommand(5, tail); break;
    case 0xe00a: DosVmToolbarCommand(6, tail); break;
    case 0xe004:
        d.scrolling = true;
        d.marking = d.selecting = d.selected = false;
        DosVmScale();
        DosVmTitle();
        break;
    case 0xe00e: DosVmToggleToolbar(); break;
    default: break;
    }
}

// The path a DOS program hands over, in the spelling of the Windows side: a
// component the store does not know by that name is an 8.3 alias of a long
// name, and the alias of a directory entry names it.
bool Application::DosVmWindowsPath(const char *dos, char (&out)[260])
{
    if (!(dos[0] && dos[1] == ':')) return false;
    snprintf(out, sizeof out, "%c:", dos[0]);
    const char *p = dos + 2;
    while (*p)
    {
        while (*p == '\\') ++p;
        if (!*p) break;
        const char *end = p;
        while (*end && *end != '\\') ++end;
        char component[256];
        const unsigned length = (unsigned)(end - p) < sizeof component - 1 ? (unsigned)(end - p) : sizeof component - 1;
        memcpy(component, p, length);
        component[length] = 0;
        char candidate[260];
        snprintf(candidate, sizeof candidate, "%s\\%s", out, component);
        unsigned node = 0;
        const char *spelling = component;
        if (files.store.Lookup(candidate, node))
        {
            char parent_path[260];
            snprintf(parent_path, sizeof parent_path, "%s\\", out);
            unsigned parent = 0;
            if (!files.store.Lookup(parent_path, parent))
                for (unsigned index = 0, child = 0; !files.store.Enumerate(parent, index, child); ++index)
                {
                    const auto *entry = files.store.Get(child);
                    if (entry && entry->alias[0] && SameText(entry->alias, component)) { spelling = entry->name; break; }
                }
        }
        if (strlen(out) + strlen(spelling) + 2 >= sizeof out) return false;
        snprintf(candidate, sizeof candidate, "%s\\%s", out, spelling);
        snprintf(out, sizeof out, "%s", candidate);
        p = end;
    }
    if (strlen(out) == 2) snprintf(out, sizeof out, "%c:\\", dos[0]);
    return true;
}

// Both the toolbar and its window procedure have work after the sheet.
void Application::FinishDosVmToolbar(unsigned window)
{
    if (dos_vm)
    {
        dos_vm->sheet_open = false;
        dos_vm->mouse_seen = false;
        if (dos_vm->window) User::InvalidateRect(dos_vm->window, nullptr, false);
    }
    const unsigned stop_timer[] = {window, DosVmServiceTimer};
    Api("KillTimer", stop_timer);
}

// The window procedure of the `tty` class.
unsigned Application::DosVmWindowMessage(unsigned hwnd, unsigned message, unsigned wp, unsigned lp)
{
    const unsigned tail = TakeTail();
    auto *d = dos_vm;
    switch (message)
    {
    case 0x0020: // WM_SETCURSOR: a graphics mode has its own pointer.
        if(d && d->OwnPointer() && (lp & 0xffff)==1) {
            Gdi::POINT point = {};User::CursorPosition(&point);
            User::ScreenToClient(hwnd, &point);
            if(point.y>=d->Strip()) {const unsigned cursor[1]={0};Api("SetCursor",cursor);return 1;}
        }
        return DefaultWindowMessage(hwnd,message,wp,lp);

    case 0x8000 + 0x98: // Host request for the properties of this DOS window.
        if (d) { GiveTail(tail); DosVmToolbarClick(ButtonLeft(4) + 1, ButtonTop + 1); }
        return 0;
    case 0x0400 + 0x0292:
        // A page of the property sheet applied a group (PIFMGR posts the
        // group to the window that opened the sheet): what can change while
        // the program runs changes now, the rest with the next start.
        if (d) DosVmReloadSettings();
        return 0;
    case 0x000f: // WM_PAINT
    {
        User::Paint paint = {};
        SendFramePaint(hwnd);
        if (!User::IsWindow(hwnd)) return 0;
        const unsigned dc = User::BeginPaint(hwnd, paint);
        if (log && trace_calls)
        {
            char text[160];
            snprintf(text, sizeof text, "DOSVM paint hwnd=%u dc=%u pixels=%u size=%ux%u", hwnd, dc, d && d->pixels ? 1u : 0u,
                     d ? d->width : 0u, d ? d->height : 0u);
            log(text);
        }
        if (!dc) return 0;
        Gdi::RECT client = {};
        User::GetClientRect(hwnd, &client);
        const int strip = d ? d->Strip() : 0;
        if (strip) DosVmPaintToolbar(dc, client.right);
        // In a window the text area draws the picture (DosVmGrabMessage).
        if (d && d->grab && User::IsWindow(d->grab) && User::IsVisible(d->grab)) {}
        else if (d && d->pixels)
        {
            DibEng::Bitmap bitmap{reinterpret_cast<unsigned char *>(d->pixels), (int)d->width, (int)d->height,
                                  (int)d->width * 4, 32};
            if (auto source = Gdi::CreateSurfaceDC(bitmap))
            {
                const bool drawn = Gdi::BitBlt(dc, 0, strip, (int)d->width, (int)d->height, source, 0, 0, 0x00cc0020);
                if (log && trace_calls && !drawn) log("DOSVM paint BitBlt refused");
                Gdi::DeleteDC(source);
                // Direct drawing into the window's surface: tell the
                // composition that these pixels changed.
                User::DrawingChanged(dc);
            }
            if ((int)d->width < client.right) Gdi::PatBlt(dc, (int)d->width, strip, client.right - (int)d->width, client.bottom - strip, 0x00000042);
            if ((int)d->height + strip < client.bottom) Gdi::PatBlt(dc, 0, (int)d->height + strip, client.right, client.bottom - (int)d->height - strip, 0x00000042);
        }
        else Gdi::PatBlt(dc, 0, strip, client.right, client.bottom - strip, 0x00000042);
        User::EndPaint(hwnd, paint);
        return 0;
    }
    case 0x0014: // WM_ERASEBKGND: the picture covers the client area
        return 1;
    case 0x0024: // WM_GETMINMAXINFO: maximized, the window is as large as
                 // its picture (DosVmZoomed), not as the screen; it may be
                 // sized as large as its whole text, past the screen
                 // (Windows 98: SetWindowPos of 2000 x 2000 after 10 x 18 at
                 // 640 x 480 made it 812 x 509).
    {
        const unsigned result = DefaultWindowMessage(hwnd, message, wp, lp);
        unsigned width = 0, height = 0;
        if (d && d->window == hwnd && !d->fullscreen && lp && !DosVmZoomed() && DosVmPictureSize(false, width, height))
        {
            Gdi::RECT frame = {0, 0, (int)width + TextMargin, (int)height + d->Strip() + TextMargin};
            User::AdjustWindowRect(&frame, User::Style(hwnd), 0, User::ExtendedStyle(hwnd));
            int track[2] = {};
            Read(lp + 0x20, track, sizeof track); // ptMaxTrackSize
            if (frame.right - frame.left > track[0]) track[0] = frame.right - frame.left;
            if (frame.bottom - frame.top > track[1]) track[1] = frame.bottom - frame.top;
            Store(lp + 0x20, track, sizeof track);
        }
        if (d && d->window == hwnd && !d->fullscreen && lp && DosVmPictureSize(true, width, height))
        {
            Gdi::RECT frame = {0, 0, (int)width + TextMargin, (int)height + d->Strip() + TextMargin};
            User::AdjustWindowRect(&frame, User::Style(hwnd), 0, User::ExtendedStyle(hwnd));
            int size[2] = {frame.right - frame.left, frame.bottom - frame.top};
            DosVmZoomedSize(width, height, size[0], size[1]);
            Store(lp + 8, size, sizeof size); // ptMaxSize
        }
        return result;
    }
    case 0x0005: // WM_SIZE: maximized or restored, the font Auto follows and
                 // the frame fits the picture again; a new size asked of the
                 // window takes the picture Auto chose for it (DosVmAsk).
        if (d && d->window == hwnd && !d->fullscreen && (wp == 0 || wp == 2) && d->zoomed != (wp == 2))
        {
            d->zoomed = wp == 2;
            d->client_width = d->client_height = 0;
            if (d->raw) DosVmScale();
            if (log)
            {
                char text[100];
                snprintf(text, sizeof text, "DOSVM maximized=%u client=%ux%u", d->zoomed ? 1u : 0u, d->client_width, d->client_height);
                log(text);
            }
        }
        else if (d && d->window == hwnd && !d->fullscreen && wp == 0 && !d->sizing_self && d->raw)
            DosVmScale();
        if (d && d->window == hwnd) DosVmLayout();
        return DefaultWindowMessage(hwnd, message, wp, lp);
    case 0x0046: // WM_WINDOWPOSCHANGING: a size asked of the window
    {
        if (d && d->window == hwnd && !d->fullscreen && !d->sizing_self && lp && !DosVmZoomed() &&
            !(User::Style(hwnd) & 0x20000000u)) // WS_MINIMIZE
        {
            unsigned position[7] = {};
            Read(lp, position, sizeof position);
            Gdi::RECT now = {};
            User::GetWindowRect(hwnd, &now);
            int width = (int)position[4], height = (int)position[5];
            if (!(position[6] & 1) && (width != now.right - now.left || height != now.bottom - now.top)) // SWP_NOSIZE
            {
                DosVmAsk(width, height);
                if (log)
                {
                    char text[120];
                    snprintf(text, sizeof text, "DOSVM asked size=%dx%d takes=%dx%d", (int)position[4], (int)position[5], width, height);
                    log(text);
                }
                position[4] = (unsigned)width;
                position[5] = (unsigned)height;
                Store(lp, position, sizeof position);
            }
        }
        return DefaultWindowMessage(hwnd, message, wp, lp);
    }
    case 0x0233: // WM_DROPFILES: the name of the first file dropped is typed
                 // into the program, in the OEM characters of DOS, as
                 // WINOLDAP does with DragQueryFile and AnsiToOem.
        if (d && d->session && wp)
        {
            const unsigned lock[] = {wp};
            const unsigned drop = Api("GlobalLock", lock);
            const auto *provider = DosVm::Current();
            if (drop && provider && provider->PasteText)
            {
                const unsigned files = Read32(drop), wide = Read32(drop + 0x10);
                char name[262] = {};
                for (unsigned i = 0; i + 1 < sizeof name; ++i)
                {
                    unsigned c = 0;
                    Read(drop + files + (wide ? i * 2 : i), &c, wide ? 2 : 1);
                    if (!c) break;
                    name[i] = wide ? Win98CodePages::AnsiByte(c) : (char)c;
                }
                if (name[0])
                {
                    const unsigned text = String(name);
                    if (text)
                    {
                        const unsigned convert[] = {text, text};
                        Api("CharToOemA", convert);
                        Read(text, name, sizeof name - 1);
                        Free(text);
                    }
                    DosVmReleaseKeys();
                    if (!DosConsolePaste(name)) provider->PasteText(provider->owner, d->session, name);
                    DosVmPasteState();
                }
            }
            if (drop) Api("GlobalUnlock", lock);
            Api("GlobalFree", lock);
        }
        return 0;
    case 0x0214: // WM_SIZING: the frame dragged; the edge that moves takes
                 // what the window allows, the opposite one stays.
        if (d && d->window == hwnd && !d->fullscreen && lp)
        {
            int edges[4] = {};
            Read(lp, edges, sizeof edges);
            int width = edges[2] - edges[0], height = edges[3] - edges[1];
            const int asked_width = width, asked_height = height;
            DosVmAsk(width, height);
            if (log)
            {
                char text[120];
                snprintf(text, sizeof text, "DOSVM sizing edge=%u size=%dx%d takes=%dx%d", wp, asked_width, asked_height, width, height);
                log(text);
            }
            if (wp == 1 || wp == 4 || wp == 7) edges[0] = edges[2] - width; // WMSZ_LEFT, TOPLEFT, BOTTOMLEFT
            else edges[2] = edges[0] + width;
            if (wp == 3 || wp == 4 || wp == 5) edges[1] = edges[3] - height; // WMSZ_TOP, TOPLEFT, TOPRIGHT
            else edges[3] = edges[1] + height;
            Store(lp, edges, sizeof edges);
            return 1;
        }
        return DefaultWindowMessage(hwnd, message, wp, lp);
    case 0x0112: // WM_SYSCOMMAND: the items of WINOLDAP, the rest to USER
        if (d && (wp & 0xffff) >= 0xe000 && (wp & 0xffff) <= 0xe01f)
        {
            GiveTail(tail);
            DosVmSystemCommand(wp & 0xffff);
            return 0;
        }
        return DefaultWindowMessage(hwnd, message, wp, lp);
    case 0x0116: // WM_INITMENU: the system menu is about to open
        if (d && d->window) DosVmMenuStates();
        return DefaultWindowMessage(hwnd, message, wp, lp);
    case 0x0100: case 0x0101: case 0x0104: case 0x0105: // WM_KEYDOWN, WM_KEYUP, WM_SYSKEYDOWN, WM_SYSKEYUP
    {
        const bool down = message == 0x0100 || message == 0x0104;
        // Mark and Scroll keep the keys from the program: Escape ends
        // either, Enter copies a marked block (Copy, "Enter" in the menu)
        // and ends Mark, the others move the view or the block.
        if (d && (d->marking || d->scrolling) && (message == 0x0100 || message == 0x0101))
        {
            if (message == 0x0100 && wp == 0x1b)
            {
                d->marking = d->scrolling = d->selecting = d->selected = d->mouse_selection = false;
                DosVmScale();
                DosVmTitle();
            }
            else if (message == 0x0100 && d->marking && wp >= 0x25 && wp <= 0x28 && d->text_columns && d->text_rows)
            {
                // The arrows move the block cursor; with Shift they mark the
                // cells from where it stood to where it goes.
                const unsigned shift[] = {0x10};
                const bool extend = (Api("GetKeyState", shift) & 0x8000) != 0;
                if (extend && !d->selected) { d->sel_x0 = d->mark_x; d->sel_y0 = d->mark_y; }
                if (wp == 0x25 && d->mark_x > 0) --d->mark_x;
                if (wp == 0x27 && d->mark_x + 1 < (int)d->text_columns) ++d->mark_x;
                if (wp == 0x26 && d->mark_y > 0) --d->mark_y;
                if (wp == 0x28 && d->mark_y + 1 < (int)d->text_rows) ++d->mark_y;
                d->selected = extend;
                d->selecting = false;
                d->mouse_selection = false;
                d->sel_x1 = d->mark_x;
                d->sel_y1 = d->mark_y;
                DosVmScale();
                DosVmTitle();
            }
            else if (message == 0x0100 && wp == 0x0d && d->marking)
            {
                DosVmCopySelection();
                DosVmTitle();
            }
            else if (message == 0x0100 && wp == 0x0d)
            {
                d->scrolling = false;
                DosVmTitle();
            }
            else if (message == 0x0100 && d->scrolling && d->grab && wp >= 0x21 && wp <= 0x28)
            {
                // The keys of Scroll move the view as the bars do: the page
                // keys, End and Home, the arrows.
                static const unsigned short moves[8][2] = {{0x115, 2}, {0x115, 3}, {0x115, 7}, {0x115, 6},
                                                           {0x114, 0}, {0x115, 0}, {0x114, 1}, {0x115, 1}};
                DosVmGrabMessage(d->grab, moves[wp - 0x21][0], moves[wp - 0x21][1], 0);
            }
            return 0;
        }
        const unsigned scan = (lp >> 16) & 0xff;
        const bool extended = (lp >> 24) & 1;
        // Alt+Enter switches between the window and the full screen, as
        // WINOLDAP does; the key does not reach DOS.
        // Without "Alt+Enter" reserved on the Misc page the keys go to DOS.
        if (d && d->alt_enter && wp == 0x0d && (lp & (1u << 29)))
        {
            if (message == 0x0104) DosVmFullscreen(!d->fullscreen);
            if (message == 0x0104 || message == 0x0105) return 0;
        }
        // Alt+Space opens the window's system menu, WINOLDAP's items in it,
        // as the menu key of any window does, unless the Misc page leaves
        // the key to the program.
        if (d && d->alt_space && !d->fullscreen && wp == 0x20 && (lp & (1u << 29)) &&
            (message == 0x0104 || message == 0x0105))
        {
            if (message == 0x0104) return DefaultWindowMessage(hwnd, 0x112, 0xf100, ' ');
            return 0;
        }
        // QuickEdit: Enter copies a marked block, the way the console does.
        if (d && d->quickedit && d->selected && wp == 0x0d && message == 0x0100)
        {
            DosVmCopySelection();
            return 0;
        }
        if (d && d->session)
        {
            if (DosConsoleKey(wp, lp, down)) return 0;
            const auto *provider = DosVm::Current();
            if (provider) provider->Key(provider->owner, d->session, wp, scan, extended, down);
            if (scan < 128) { d->keys_down[extended][scan] = down; d->keys_down_vk[extended][scan] = wp; }
        }
        return 0;
    }
    case 0x0200: case 0x0201: case 0x0202: case 0x0204: case 0x0205: case 0x0207: case 0x0208:
    {
        // WM_MOUSEMOVE and the button messages: the DOS mouse takes steps in
        // the pixels of its own mode, so the window's movement is divided by
        // the scale it shows the picture at. In a window Win98 maps the
        // pointer to the DOS screen the same way, the DOS cursor follows the
        // Windows pointer over the client area.
        // Handed on by the text area (ttyGrab), or sent to the window itself.
        const bool forwarded = d && d->from_grab;
        if (d) d->from_grab = false;
        if (!d || !d->session) return 0;
        const int x = (short)(lp & 0xffff), y = (short)(lp >> 16);
        // The toolbar and the game both hit HTCLIENT. USER's hit-test cache
        // cannot distinguish them, so update the shape on client movement.
        if(d->OwnPointer()) {
            if(y>=d->Strip()) {const unsigned cursor[1]={0};Api("SetCursor",cursor);}
            else DefaultWindowMessage(hwnd,0x0020,hwnd,1u|(message<<16));
        }
        // The held mouse is the program's alone, also over the strip.
        if (y < d->Strip() && !d->captured)
        {
            if (message == 0x0201) { GiveTail(tail); DosVmToolbarClick(x, y); }
            if (dos_vm) dos_vm->mouse_seen = false;
            return 0;
        }
        // QuickEdit: a right click copies a marked block.
        if (d->quickedit && message == 0x0204 && d->selected) { DosVmCopySelection(); return 0; }
        if ((d->marking || d->quickedit) && d->text_columns && d->text_rows && d->width && d->height)
        {
            // Mark, and QuickEdit of the Misc page: the pointer selects
            // cells of the text screen instead of moving the DOS mouse.
            const int strip = d->Strip();
            const int cw = (int)(d->width / d->text_columns), ch = (int)(d->height / d->text_rows);
            int cx = (x / (cw ? cw : 1)), cy = ((y - strip) / (ch ? ch : 1));
            if (cx < 0) cx = 0; if (cy < 0) cy = 0;
            if (cx >= (int)d->text_columns) cx = (int)d->text_columns - 1;
            if (cy >= (int)d->text_rows) cy = (int)d->text_rows - 1;
            // WINOLDAP's text area is a window of its own (ttyGrab): a click
            // or a move posted to the window itself, over the text, marks
            // nothing; one posted to the text area marks as the mouse does
            // (measured in Windows 98 SE).
            if ((message == 0x0201 || message == 0x0200 || message == 0x0202) && !forwarded)
                return 0;
            if (message == 0x0201)
            {
                d->selecting = true; d->selected = true; d->mouse_selection = true;
                d->sel_x0 = d->sel_x1 = cx; d->sel_y0 = d->sel_y1 = cy; d->mark_x = cx; d->mark_y = cy;
                DosVmScale();
                DosVmTitle();
                if (log) { char text[80]; snprintf(text, sizeof text, "DOSVM mark start cell=%d,%d picture=%ux%u", cx, cy, d->width, d->height); log(text); }
            }
            else if (message == 0x0200 && d->selecting) { d->sel_x1 = cx; d->sel_y1 = cy; DosVmScale(); }
            else if (message == 0x0202) { d->selecting = false; d->sel_x1 = cx; d->sel_y1 = cy; DosVmScale(); }
            return 0;
        }
        // Exclusive mode: the first click takes the pointer into the window
        // until the window loses the focus. A program that moves a pointer of
        // its own by the motion counters (Arachne) gets the mouse the same
        // way: its pointer starts where it likes and stops at its own edges,
        // so it would drift away from the Windows pointer. On the full screen
        // the mouse is the program's from its first movement, as the screen is.
        const auto *provider = DosVm::Current();
        const bool steps = provider && provider->MouseSteps && provider->MouseSteps(provider->owner, d->session);
        if (d->captured && !d->exclusive && !steps) DosVmReleaseMouse();
        if (!d->captured && message == 0x0201 && (d->exclusive || steps))
        {
            DosVmCaptureMouse(d->exclusive ? "exclusive mode" : "the program counts the mouse's steps");
            return 0;
        }
        if (!d->captured && steps && d->fullscreen && User::GetForegroundWindow() == d->window)
            DosVmCaptureMouse("the program counts the mouse's steps on the full screen");
        // The steps in the pixels of the DOS mode: the window's movement
        // divided by the scale it shows the picture at. What the division
        // leaves stays for the next move, on each axis, so slow movement
        // still arrives.
        int dx = 0, dy = 0;
        if (d->mouse_seen)
        {
            auto step = [](int now, int &last, unsigned scale, unsigned raw, unsigned shown) {
                if (!raw || (!scale && !shown)) { last = now; return 0; }
                const int moved = now - last;
                const int pixels = scale ? moved / (int)scale : (int)((long long)moved * (int)raw / (int)shown);
                if (pixels) last += scale ? pixels * (int)scale : (int)((long long)pixels * (int)shown / (int)raw);
                return pixels;
            };
            dx = step(x, d->mouse_x, d->scale, d->raw_width, ScreenWidth);
            dy = step(y, d->mouse_y, d->scale, d->raw_height, ScreenHeight);
        }
        else { d->mouse_x = x; d->mouse_y = y; }
        d->mouse_seen = true;
        const unsigned buttons = (wp & 1 ? 1u : 0u) | (wp & 2 ? 2u : 0u) | (wp & 0x10 ? 4u : 0u);
        // The place: where the Windows pointer is over the picture, as
        // WINOLDAP and VMD give it to the DOS mouse driver of a windowed VM. The exclusive mouse has no Windows pointer; its place
        // moves by the steps.
        if (d->width && d->height)
        {
            auto clamp = [](long long v) { return (unsigned)(v < 0 ? 0 : v > 65535 ? 65535 : v); };
            if (d->captured && d->raw_width && d->raw_height)
            {
                d->place_x = clamp((long long)d->place_x + (long long)dx * 65536 / (int)d->raw_width);
                d->place_y = clamp((long long)d->place_y + (long long)dy * 65536 / (int)d->raw_height);
            }
            else
            {
                d->place_x = clamp(((long long)x * 2 + 1) * 32768 / (int)d->width);
                d->place_y = clamp(((long long)(y - d->Strip()) * 2 + 1) * 32768 / (int)d->height);
            }
        }
        if (provider) provider->Mouse(provider->owner, d->session, dx, dy, d->place_x, d->place_y, buttons);
        if (d->captured) DosVmRecentreMouse();
        return 0;
    }
    case 0x0010: // WM_CLOSE
        // While a program runs, WINOLDAP asks first: strings 260, 1284 and
        // 2308 of WINOA386.MOD (DosVmCloseQuestion), a Yes/No box with the
        // window's title. At the bare prompt, or after the program has
        // ended, the window just closes. "Warn if still active" of the Misc
        // page off: no question.
        // A program that asked for Close (INT 2Fh AX=168Fh, as EDIT) is
        // asked itself: no question of the window, "Closing - " in the title
        // until it acknowledges or cancels, as in Windows 95 and 98.
        if (d && d->session && !d->finished && d->running[0] && strcmp(d->running, "DOSBOX"))
            if (const auto *provider = DosVm::Current())
                if (provider->CloseAware && provider->RequestClose && provider->CloseAware(provider->owner, d->session))
                {
                    d->closing = true;
                    d->close_acknowledged = false;
                    provider->RequestClose(provider->owner, d->session, true);
                    DosVmTitle();
                    return 0;
                }
        if (d && d->session && d->warn_close && !d->finished && d->running[0] && strcmp(d->running, "DOSBOX"))
        {
            char title[120], question[700];
            User::GetWindowText(hwnd, title, sizeof title);
            DosVmCloseQuestion(question, sizeof question);
            const unsigned answer = MessageBox(hwnd, question, title, 0x34); // MB_YESNO | MB_ICONEXCLAMATION
            if (answer != 6) return 0;
        }
        if (d && d->window == hwnd) DosVmKeepPlace();
        CbtDestroyWindow(hwnd, false);
        return 0;
    case 0x0111: // WM_COMMAND: CBN_CLOSEUP of the size box. WINOLDAP takes
                 // the item when the list closes, not as the selection moves
                 // (measured in Windows 98 SE with tools/dos_window_fixture.c:
                 // of CBN_SELCHANGE, CBN_SELENDOK, CBN_CLOSEUP,
                 // CBN_SELENDCANCEL and CBN_DBLCLK sent by another program
                 // only CBN_CLOSEUP changed the size).
        if (d && (wp & 0xffff) == DosVmFontBoxId && (wp >> 16) == 8 && d->font_box)
        {
            const unsigned get[] = {d->font_box, 0x147, 0, 0}; // CB_GETCURSEL
            const unsigned at = Api("SendMessageA", get);
            const unsigned data_args[] = {d->font_box, 0x150, at, 0}; // CB_GETITEMDATA
            if (at < 0x8000) DosVmChooseFont(Api("SendMessageA", data_args));
            return 0;
        }
        return DefaultWindowMessage(hwnd, message, wp, lp);
    case 0x002b: // WM_DRAWITEM of the size box
        if (d && lp && Read32(lp + 4) == DosVmFontBoxId) return PifFontDrawItem(lp);
        return DefaultWindowMessage(hwnd, message, wp, lp);
    case 0x002c: // WM_MEASUREITEM of the size box
        // The field, which makes the box 19 high as WINOLDAP's, and the items
        // of the open list alike.
        if (d && lp && Read32(lp + 4) == DosVmFontBoxId) { Write32(lp + 0x10, PifFontItemHeight); return 1; }
        return DefaultWindowMessage(hwnd, message, wp, lp);
    case 0x0113: // WM_TIMER: the service turn while the property sheet is open
        if (wp == DosVmServiceTimer)
        {
            if (d && d->sheet_open) DosVmService(true);
            return 0;
        }
        return DefaultWindowMessage(hwnd, message, wp, lp);
    case 0x0006: // WM_ACTIVATE: a full screen in the background leaves the topmost band
        if (d && d->fullscreen) User::OrderWindow(hwnd, (wp & 0xffff) ? ~0u : ~1u);
        return DefaultWindowMessage(hwnd, message, wp, lp);
    case 0x0008: // WM_KILLFOCUS: an exclusive mouse lets go
        if (d && d->captured) DosVmReleaseMouse();
        // The keys held down go up: their releases reach the window that
        // has the keyboard now, and the machine would keep them pressed.
        if (d) DosVmReleaseKeys();
        return DefaultWindowMessage(hwnd, message, wp, lp);
    case 0x0211: // WM_ENTERMENULOOP: the menu takes the keys from here on,
                 // the releases of those held down among them.
        if (d) DosVmReleaseKeys();
        return DefaultWindowMessage(hwnd, message, wp, lp);
    case 0x0212: // WM_EXITMENULOOP: the keys come back, the shift keys held
                 // now with them.
        if (d && d->window == hwnd && User::GetFocus() == hwnd) DosVmHoldShiftKeys();
        return DefaultWindowMessage(hwnd, message, wp, lp);
    case 0x0002: // WM_DESTROY
        if (d && d->captured) DosVmReleaseMouse();
        if (d && d->window == hwnd) { d->closed = true; d->window = 0; }
        return DefaultWindowMessage(hwnd, message, wp, lp);
    default:
        return DefaultWindowMessage(hwnd, message, wp, lp);
    }
}

// The text area, WINOLDAP's child "ttyGrab": it draws the picture from the
// view's offset, scrolls by its bars, and gives the mouse to the window in
// the coordinates of the picture below the toolbar.
unsigned Application::DosVmGrabMessage(unsigned hwnd, unsigned message, unsigned wp, unsigned lp)
{
    const unsigned tail = TakeTail();
    auto *d = dos_vm;
    switch (message)
    {
    case 0x000f: // WM_PAINT
    {
        // The sunken edge first: the window takes the size of its text, and the
        // right and bottom edge have their new place then.
        User::Paint paint = {};
        SendFramePaint(hwnd);
        if (!User::IsWindow(hwnd)) return 0;
        const unsigned dc = User::BeginPaint(hwnd, paint);
        if (!dc) return 0;
        Gdi::RECT client = {};
        User::GetClientRect(hwnd, &client);
        int right = 0, bottom = 0;
        if (d && d->pixels && d->grab == hwnd)
        {
            DibEng::Bitmap bitmap{reinterpret_cast<unsigned char *>(d->pixels), (int)d->width, (int)d->height,
                                  (int)d->width * 4, 32};
            if (auto source = Gdi::CreateSurfaceDC(bitmap))
            {
                Gdi::BitBlt(dc, -d->scroll_x, -d->scroll_y, (int)d->width, (int)d->height, source, 0, 0, 0x00cc0020);
                Gdi::DeleteDC(source);
                User::DrawingChanged(dc);
            }
            right = (int)d->width - d->scroll_x;
            bottom = (int)d->height - d->scroll_y;
        }
        // Beside and below the picture the area is black.
        if (right < client.right) Gdi::PatBlt(dc, right, 0, client.right - right, client.bottom, 0x00000042);
        if (bottom < client.bottom) Gdi::PatBlt(dc, 0, bottom, right < client.right ? right : client.right, client.bottom - bottom, 0x00000042);
        User::EndPaint(hwnd, paint);
        return 0;
    }
    case 0x0014: // WM_ERASEBKGND: the picture covers it
        return 1;
    case 0x0114: case 0x0115: // WM_HSCROLL, WM_VSCROLL
    {
        if (!d || d->grab != hwnd) return 0;
        const bool across = message == 0x0114;
        Gdi::RECT client = {};
        User::GetClientRect(hwnd, &client);
        const int page = across ? client.right : client.bottom;
        int line = 8;
        if (d->text_columns && d->text_rows) line = across ? (int)(d->width / d->text_columns) : (int)(d->height / d->text_rows);
        int &at = across ? d->scroll_x : d->scroll_y;
        const int before = at;
        switch (wp & 0xffff)
        {
        case 0: at -= line; break;              // SB_LINEUP
        case 1: at += line; break;              // SB_LINEDOWN
        case 2: at -= page; break;              // SB_PAGEUP
        case 3: at += page; break;              // SB_PAGEDOWN
        case 4: case 5: at = (int)(wp >> 16); break; // SB_THUMBPOSITION, SB_THUMBTRACK
        case 6: at = 0; break;                  // SB_TOP
        case 7: at = across ? (int)d->width : (int)d->height; break; // SB_BOTTOM
        default: break;
        }
        DosVmLayout(); // keeps the view inside the picture and moves the thumb
        if (at != before) User::InvalidateRect(hwnd, nullptr, false);
        return 0;
    }
    case 0x0200: case 0x0201: case 0x0202: case 0x0203: case 0x0204: case 0x0205: case 0x0206: case 0x0207: case 0x0208:
    case 0x0209:
        // The window's own handling, in its coordinates of the picture.
        if (d && d->window && d->grab == hwnd)
        {
            const int x = (short)(lp & 0xffff) + d->scroll_x, y = (short)(lp >> 16) + d->scroll_y + d->Strip();
            // Whether the mouse of the system brought it (Mark takes no other).
            if (message <= 0x0202) d->from_grab = true;
            GiveTail(tail);
            return DosVmWindowMessage(d->window, message, wp, ((unsigned)y & 0xffff) << 16 | ((unsigned)x & 0xffff));
        }
        return DefaultWindowMessage(hwnd, message, wp, lp);
    default:
        GiveTail(tail);
        return DefaultWindowMessage(hwnd, message, wp, lp);
    }
}
} // namespace X86
namespace DosVm
{
bool IsProgram(const char *name, const void *bytes, unsigned length)
{
    if (name && (X86::DosVmEndsWith(name, ".COM") || X86::DosVmEndsWith(name, ".BAT") || X86::DosVmEndsWith(name, ".PIF"))) return true;
    const auto *data = static_cast<const unsigned char *>(bytes);
    if (data && length >= Win98PifMgr::HeaderBytes + Win98PifMgr::SectionHeader &&
        Win98PifMgr::Detail::SectionName(data + Win98PifMgr::HeaderBytes, "MICROSOFT PIFEX")) return true;
    // An MZ file whose new-executable pointer names no PE or NE header: a
    // plain DOS program, also a DOS4GW one with an LE/LX image behind the stub,
    // and the NE one of Borland's DOS extender.
    if (!data || length < 0x40 || data[0] != 'M' || data[1] != 'Z') return false;
    const unsigned relocation_table = data[0x18] | (unsigned)data[0x19] << 8;
    const unsigned header = data[0x3c] | (unsigned)data[0x3d] << 8 | (unsigned)data[0x3e] << 16 | (unsigned)data[0x3f] << 24;
    if (relocation_table < 0x40) return true; // a header this short has no e_lfanew
    if (header + 4 > length) return true;
    if (data[header] == 'P' && data[header + 1] == 'E' && !data[header + 2] && !data[header + 3]) return false;
    if (data[header] == 'N' && data[header + 1] == 'E') return Win98Ne::IsDosExtended(bytes, length);
    return true;
}
} // namespace DosVm
