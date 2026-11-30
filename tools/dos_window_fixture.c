/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * Where an MS-DOS window opens and how large, what a size chosen in its
 * toolbar's box does, and how USER's frame tracking treats the rectangle
 * WM_SIZING gives back (tools/test_dos_window_host.py,
 * docs/DOS-WINDOW-START.md). The same program measures Windows 98 SE and
 * Windows 95 OSR2 under QEMU and Neo98. The DOS program is
 * tools/dos_probe_fixture.asm (C:\DOSPROBE.COM), copied under a name of its
 * own for each case; "W" shows a line of text and waits for "~".
 *
 *   place   windows of this program created with CW_USEDEFAULT and MS-DOS
 *           windows started between them, in turn: where each opens
 *   win     PIFs whose WIN group says a size and a place (cxWindow,
 *           cyWindow, rcNormalPosition, showCmd, "save settings"), and a
 *           window moved and sized before it closes: where and how large
 *           it opens, and what WINOLDAP writes into the group at its end
 *   cap     at 1024 x 768: the window of Auto as it opens without a PIF,
 *           with fresh PIFs whose FNT group holds other cells and whose
 *           WIN group holds other sizes: what limits its height
 *   box     sizes chosen in the toolbar's box with the mouse and the keys,
 *           as a person chooses them: the window, its text area, its scroll
 *           bars, larger than the screen too; after the window was made
 *           smaller; maximized
 *   track   a window of this program whose WM_SIZING moves the edge it is
 *           given, sized by the keys and by the mouse: the rectangles
 *           WM_SIZING is given at each step
 *   more    the notifications of the box WINOLDAP takes from a message;
 *           Auto chosen and the window then given a size; a window asked to
 *           be larger than the screen; the PIF's bytes before and after a
 *           window that was moved closes; a WIN group written with the size
 *           PIFMGR answers
 *   lines   at 1024 x 768, the window as it opens with 50 and 43 lines
 *   rows    (only when named) at 1024 x 768 PIFs of 25, 43 and 50 lines with
 *           the font Auto and the raster sizes 8 x 12 and 6 x 8, at 640 x
 *           480 of 43 and 50 lines with Auto: the window as it opens and a
 *           while later, the rows and the font the program finds (the probe's
 *           "R", C:\ROWS.OUT), the WIN group the window leaves
 *   dossize tools/dos_resize_fixture.c's keys of Size (C:\DOSSIZE.EXE)
 *   maxplace (only when named) a program with a PIF of its own whose
 *           window closes as it opened, closes maximized after it was moved
 *           and sized, opens again and is restored, is maximized and
 *           restored before it closes: what the WIN group keeps each time
 *   dosapi  (only when named) tools/dos_dpmi_api_fixture.c (C:\DOSAPI.EXE) with the cases
 *           C:\DOSAPI.ONE names, its lines passed on with "dosapi."
 *
 * With C:\SIZEHK.DLL beside it (tools/dos_size_hook_fixture.c), its hooks
 * see every size an MS-DOS window is asked for and takes; "lines" and
 * "dossize" pass the lines on with "hook." and the part before them.
 *
 * C:\DOSWIN.TXT (and COM1, when it opens) gets name=value lines; "only=NAME"
 * on the command line, or NAME in C:\DOSWIN.ONE, runs one part.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}
void *memcpy(void *to, const void *from, unsigned n)
{
    unsigned char *q = to;
    const unsigned char *p = from;
    while (n--)
        *q++ = *p++;
    return to;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static char line[2048];
static int length;

static void add(const char *text)
{
    while (*text && length < (int)sizeof line - 3)
        line[length++] = *text++;
}
static void addf(const char *format, int value)
{
    char text[64];
    wsprintfA(text, format, value);
    add(text);
}
static void flush(void)
{
    DWORD n;
    add("\r\n");
    WriteFile(out, line, length, &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, line, length, &n, 0);
    length = 0;
}
static void begin(const char *prefix, const char *name)
{
    length = 0;
    add(prefix);
    add(".");
    add(name);
    add("=");
}
static void addrect(const RECT *r)
{
    addf("%d", r->left);
    addf(",%d", r->top);
    addf(",%d", r->right);
    addf(",%d", r->bottom);
}
static void wait(int milliseconds)
{
    MSG m;
    DWORD until = GetTickCount() + milliseconds;
    do
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        Sleep(20);
    } while ((int)(until - GetTickCount()) > 0);
}
/* A line for the machine that measures Windows: it takes screendumps for a
   while (BURST name milliseconds); elsewhere nothing reads it. */
static void burst(const char *name)
{
    DWORD n;
    char text[64];
    const int k = wsprintfA(text, "BURST %s 300\r\n", name);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, text, k, &n, 0);
    wait(1500);
}

typedef HANDLE(WINAPI *OpenProperties)(LPCSTR, LPCSTR, UINT, UINT);
typedef int(WINAPI *GetProperties)(HANDLE, LPCSTR, LPVOID, int, UINT);
typedef int(WINAPI *SetProperties)(HANDLE, LPCSTR, const VOID *, int, UINT);
typedef HANDLE(WINAPI *CloseProperties)(HANDLE, UINT);
static OpenProperties pif_open;
static GetProperties pif_get;
static SetProperties pif_set;
static CloseProperties pif_close;
static void put_word(unsigned char *p, int value)
{
    p[0] = (unsigned char)value;
    p[1] = (unsigned char)(value >> 8);
}
static int get_word(const unsigned char *p)
{
    return (short)(p[0] | p[1] << 8);
}

static HWND tty_known[16];
static int tty_count;
static HWND find_tty(void)
{
    HWND w = 0;
    while ((w = FindWindowExA(0, w, "tty", 0)) != 0)
    {
        int i, known = 0;
        for (i = 0; i < tty_count; ++i)
            known |= tty_known[i] == w;
        if (!known && IsWindowVisible(w))
            return w;
    }
    return 0;
}

static HWND found_grab, found_box;
static BOOL CALLBACK children(HWND w, LPARAM unused)
{
    char klass[32];
    (void)unused;
    GetClassNameA(w, klass, sizeof klass);
    if (!lstrcmpiA(klass, "ttyGrab"))
        found_grab = w;
    else if (!lstrcmpiA(klass, "ComboBox"))
        found_box = w;
    return TRUE;
}

/* The window as it is: its rectangle, client area, text area, the item of
   the size box, the scroll bars of the text area, maximized. */
static void window_state(const char *prefix, const char *name, HWND tty)
{
    RECT window, client, r;
    POINT origin = {0, 0};
    char text[64];
    int min, max;
    found_grab = found_box = 0;
    EnumChildWindows(tty, children, 0);
    GetWindowRect(tty, &window);
    GetClientRect(tty, &client);
    ClientToScreen(tty, &origin);
    begin(prefix, name);
    addrect(&window);
    addf(" client %d", client.right);
    addf("x%d", client.bottom);
    if (found_grab)
    {
        GetWindowRect(found_grab, &r);
        OffsetRect(&r, -origin.x, -origin.y);
        add(" grab ");
        addrect(&r);
        min = max = -1;
        GetScrollRange(found_grab, SB_HORZ, &min, &max);
        addf(" grabh %d", min);
        addf(",%d", max);
        min = max = -1;
        GetScrollRange(found_grab, SB_VERT, &min, &max);
        addf(" grabv %d", min);
        addf(",%d", max);
        addf(" grabstyle %x", (int)GetWindowLongA(found_grab, GWL_STYLE));
    }
    if (found_box)
    {
        const int at = (int)SendMessageA(found_box, CB_GETCURSEL, 0, 0);
        int k;
        text[0] = 0;
        if (at >= 0 && SendMessageA(found_box, CB_GETLBTEXTLEN, at, 0) < (LRESULT)sizeof text)
            SendMessageA(found_box, CB_GETLBTEXT, at, (LPARAM)text);
        for (k = 0; text[k]; ++k)
            if (text[k] == '\t')
                text[k] = '|';
            else if (text[k] == 1)
                text[k] = '^';
        add(" box \"");
        add(text);
        add("\"");
        addf(",%x", at >= 0 ? (int)SendMessageA(found_box, CB_GETITEMDATA, at, 0) : -1);
    }
    addf(" zoomed %d", IsZoomed(tty));
    flush();
}

static void type_key(BYTE vk)
{
    keybd_event(vk, (BYTE)MapVirtualKeyA(vk, 0), 0, 0);
    wait(60);
    keybd_event(vk, (BYTE)MapVirtualKeyA(vk, 0), KEYEVENTF_KEYUP, 0);
    wait(150);
}
static void type_text(const char *text)
{
    for (; *text; ++text)
    {
        const SHORT scan = VkKeyScanA(*text);
        const BYTE vk = (BYTE)(scan & 0xff), code = (BYTE)MapVirtualKeyA(vk, 0);
        if (scan & 0x100)
            keybd_event(VK_SHIFT, 0x2a, 0, 0);
        keybd_event(vk, code, 0, 0);
        wait(50);
        keybd_event(vk, code, KEYEVENTF_KEYUP, 0);
        if (scan & 0x100)
            keybd_event(VK_SHIFT, 0x2a, KEYEVENTF_KEYUP, 0);
        wait(150);
    }
}
static void mouse_to(int x, int y)
{
    const int cx = GetSystemMetrics(SM_CXSCREEN), cy = GetSystemMetrics(SM_CYSCREEN);
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, (DWORD)((x * 65535 + cx / 2) / (cx - 1)),
                (DWORD)((y * 65535 + cy / 2) / (cy - 1)), 0, 0);
    wait(80);
}
static void click(int x, int y)
{
    mouse_to(x, y);
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    wait(80);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    wait(300);
}

static HWND start(const char *command, int seconds)
{
    HWND tty = 0;
    int i;
    WinExec(command, SW_SHOWNORMAL);
    for (i = 0; i < seconds * 10 && !tty; ++i)
    {
        wait(100);
        tty = find_tty();
    }
    if (tty)
    {
        if (tty_count < 16)
            tty_known[tty_count++] = tty;
        SetForegroundWindow(tty);
        wait(3000);
    }
    return tty;
}

/* "~" to the program, then the window closed. */
static void finish(HWND tty)
{
    int i;
    if (!tty || !IsWindow(tty))
        return;
    SetForegroundWindow(tty);
    wait(500);
    type_text("~");
    for (i = 0; i < 60 && IsWindow(tty) && IsWindowVisible(tty); ++i)
    {
        char text[64];
        if (GetWindowTextA(tty, text, sizeof text) > 9 && text[0] == 'F' && text[1] == 'i')
            break;
        wait(100);
    }
    if (IsWindow(tty) && IsWindowVisible(tty))
    {
        PostMessageA(tty, WM_CLOSE, 0, 0);
        for (i = 0; i < 50 && IsWindow(tty) && IsWindowVisible(tty); ++i)
            wait(100);
    }
    wait(1500);
}

/* The WIN group of a program's PIF: its 19 words. */
static void win_group(const char *prefix, const char *name, const char *program)
{
    unsigned char win[0x40];
    HANDLE h = pif_open ? pif_open(program, 0, 0, 0) : 0;
    int i, n = 0;
    begin(prefix, name);
    if (h)
    {
        n = pif_get(h, (LPCSTR)9, win, sizeof win, 0);
        addf("%d:", n);
        for (i = 0; i + 1 < n && i < 0x40; i += 2)
            addf(i ? ",%d" : "%d", get_word(win + i));
        pif_close(h, 0);
    }
    if (!n)
        add("none");
    flush();
}
/* A fresh PIF for a program (the program copied first), its WIN group
   changed where the values are not -32768: the words at 0 (flWin), 8 and
   10 (cxClient, cyClient), 12 and 14 (cxWindow, cyWindow), 20 (showCmd),
   30 to 36 (rcNormalPosition); its FNT group's cell when given. */
#define KEEP (-32768)
static int win_set;
static void make_pif(const char *program, int flags, int cx_client, int cy_client, int cx_window, int cy_window,
                     int show, const int *normal, int cell_width, int cell_height)
{
    unsigned char win[0x40], fnt[0x50], prg[0x292];
    HANDLE h;
    char pif[64];
    int i, size;
    CopyFileA("C:\\DOSPROBE.COM", program, FALSE);
    lstrcpyA(pif, program);
    lstrcpyA(pif + lstrlenA(pif) - 3, "PIF");
    DeleteFileA(pif);
    h = pif_open ? pif_open(program, 0, 0, 0) : 0;
    if (!h)
        return;
    /* Written once, so that the PIF is there. */
    if (pif_get(h, (LPCSTR)1, prg, sizeof prg, 0) > 0)
        pif_set(h, (LPCSTR)1, prg, 0x292, 0);
    if ((size = pif_get(h, (LPCSTR)9, win, sizeof win, 0)) > 0)
    {
        if (flags != KEEP)
            put_word(win, flags);
        if (cx_client != KEEP)
            put_word(win + 8, cx_client);
        if (cy_client != KEEP)
            put_word(win + 10, cy_client);
        if (cx_window != KEEP)
            put_word(win + 12, cx_window);
        if (cy_window != KEEP)
            put_word(win + 14, cy_window);
        if (show != KEEP)
            put_word(win + 20, show);
        if (normal)
            for (i = 0; i < 4; ++i)
                put_word(win + 30 + 2 * i, normal[i]);
        win_set = pif_set(h, (LPCSTR)9, win, size, 0);
    }
    if (cell_width && pif_get(h, (LPCSTR)8, fnt, sizeof fnt, 0) > 0)
    {
        put_word(fnt + 4, cell_width);
        put_word(fnt + 6, cell_height);
        put_word(fnt + 8, cell_width);
        put_word(fnt + 10, cell_height);
        pif_set(h, (LPCSTR)8, fnt, 0x4e, 0);
    }
    pif_close(h, 0);
}

static void metrics(void)
{
    RECT work;
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    begin("screen", "work");
    addrect(&work);
    addf(" screen %d", GetSystemMetrics(SM_CXSCREEN));
    addf("x%d", GetSystemMetrics(SM_CYSCREEN));
    addf(" frame %d", GetSystemMetrics(SM_CXFRAME));
    addf(" caption %d", GetSystemMetrics(SM_CYCAPTION));
    addf(" maxtrack %d", GetSystemMetrics(SM_CXMAXTRACK));
    addf(",%d", GetSystemMetrics(SM_CYMAXTRACK));
    addf(" scroll %d", GetSystemMetrics(SM_CXVSCROLL));
    flush();
}

/* ------------------------------------------------------------ own windows */
static LRESULT CALLBACK plain_procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    return DefWindowProcA(w, m, wp, lp);
}
static HWND own_window(const char *prefix, const char *name, int x, int y, int cx, int cy)
{
    HWND w = CreateWindowExA(0, "DosWinPlain", name, WS_OVERLAPPEDWINDOW, x, y, cx, cy, 0, 0, GetModuleHandleA(0), 0);
    RECT r = {0, 0, 0, 0};
    ShowWindow(w, SW_SHOWNORMAL);
    wait(800);
    GetWindowRect(w, &r);
    begin(prefix, name);
    addrect(&r);
    flush();
    return w;
}

static void place_case(void)
{
    HWND a, b, c, d, e, f, t1, t2, t3;
    a = own_window("place", "a", CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT);
    CopyFileA("C:\\DOSPROBE.COM", "C:\\PLACE1.COM", FALSE);
    CopyFileA("C:\\DOSPROBE.COM", "C:\\PLACE2.COM", FALSE);
    CopyFileA("C:\\DOSPROBE.COM", "C:\\PLACE3.COM", FALSE);
    DeleteFileA("C:\\PLACE1.PIF");
    DeleteFileA("C:\\PLACE2.PIF");
    DeleteFileA("C:\\PLACE3.PIF");
    t1 = start("C:\\PLACE1.COM W", 30);
    if (t1)
        window_state("place", "dos1", t1);
    burst("place-dos1");
    b = own_window("place", "b", CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT);
    t2 = start("C:\\PLACE2.COM W", 30);
    if (t2)
        window_state("place", "dos2", t2);
    c = own_window("place", "c", CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT);
    d = own_window("place", "d", CW_USEDEFAULT, 0, 300, 200);
    finish(t2);
    finish(t1);
    DestroyWindow(a);
    DestroyWindow(b);
    DestroyWindow(c);
    DestroyWindow(d);
    wait(500);
    begin("place", "pif1");
    addf("%d", GetFileAttributesA("C:\\PLACE1.PIF") != 0xffffffffu);
    flush();
    e = own_window("place", "e", CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT);
    t3 = start("C:\\PLACE3.COM W", 30);
    if (t3)
        window_state("place", "dos3", t3);
    f = own_window("place", "f", CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT);
    finish(t3);
    DestroyWindow(e);
    DestroyWindow(f);
    /* The program of the first window again, alone: its place now. */
    t1 = start("C:\\PLACE1.COM W", 30);
    if (t1)
        window_state("place", "dos1again", t1);
    finish(t1);
}

/* ------------------------------------------------------------ WIN group */
static void win_case(const char *name, const char *program, int moved)
{
    char prefix[32], command[64];
    HWND tty;
    RECT r;
    wsprintfA(prefix, "win.%s", name);
    win_group(prefix, "before", program);
    wsprintfA(command, "%s W", program);
    tty = start(command, 30);
    begin(prefix, "started");
    addf("%d", tty != 0);
    flush();
    if (!tty)
        return;
    window_state(prefix, "open", tty);
    if (moved)
    {
        GetWindowRect(tty, &r);
        SetWindowPos(tty, 0, 40, 30, r.right - r.left - 60, r.bottom - r.top - 40, SWP_NOZORDER | SWP_NOACTIVATE);
        wait(2500);
        window_state(prefix, "moved", tty);
    }
    finish(tty);
    win_group(prefix, "after", program);
    if (moved)
    {
        tty = start(command, 30);
        if (tty)
            window_state(prefix, "again", tty);
        finish(tty);
        win_group(prefix, "after2", program);
    }
}
static void win_cases(void)
{
    static const int normal[4] = {60, 50, 560, 350}, normal2[4] = {70, 60, 470, 360}, normal3[4] = {80, 70, 580, 370};
    /* A PIF as PIFMGR makes it, moved and sized before it closes. */
    make_pif("C:\\WINSAVE.COM", KEEP, KEEP, KEEP, KEEP, KEEP, KEEP, 0, 0, 0);
    win_case("save", "C:\\WINSAVE.COM", 1);
    /* No PIF of its own, moved and sized. */
    CopyFileA("C:\\DOSPROBE.COM", "C:\\WINNONE.COM", FALSE);
    DeleteFileA("C:\\WINNONE.PIF");
    win_case("none", "C:\\WINNONE.COM", 1);
    begin("win.none", "pif");
    addf("%d", GetFileAttributesA("C:\\WINNONE.PIF") != 0xffffffffu);
    flush();
    /* A place and a size of its own. */
    make_pif("C:\\WINSET.COM", KEEP, KEEP, KEEP, 500, 300, KEEP, normal, 0, 0);
    win_case("set", "C:\\WINSET.COM", 0);
    /* The size alone. */
    make_pif("C:\\WINSIZE.COM", KEEP, KEEP, KEEP, 450, 280, KEEP, 0, 0, 0);
    win_case("size", "C:\\WINSIZE.COM", 0);
    /* The place alone. */
    make_pif("C:\\WINPOS.COM", KEEP, KEEP, KEEP, 0, 0, KEEP, normal2, 0, 0);
    win_case("pos", "C:\\WINPOS.COM", 0);
    /* The place and size without "save settings" (flWin bit 0). */
    make_pif("C:\\WINNOSAV.COM", 2, KEEP, KEEP, 500, 300, KEEP, normal3, 0, 0);
    win_case("nosave", "C:\\WINNOSAV.COM", 1);
    /* Maximized. */
    make_pif("C:\\WINMAX.COM", KEEP, KEEP, KEEP, KEEP, KEEP, SW_SHOWMAXIMIZED, normal, 0, 0);
    win_case("max", "C:\\WINMAX.COM", 0);
    /* A client size of its own. */
    make_pif("C:\\WINCLI.COM", KEEP, 400, 200, KEEP, KEEP, KEEP, 0, 0, 0);
    win_case("client", "C:\\WINCLI.COM", 0);
}

/* ------------------------------------------------------------ the cap */
static void cap_one(const char *name, const char *program, int flags, int cx_client, int cy_client, int cx_window,
                    int cy_window, int cell_width, int cell_height)
{
    char prefix[32], command[64];
    HWND tty;
    if (flags != -1)
        make_pif(program, flags, cx_client, cy_client, cx_window, cy_window, KEEP, 0, cell_width, cell_height);
    else
    {
        char pif[64];
        CopyFileA("C:\\DOSPROBE.COM", program, FALSE);
        lstrcpyA(pif, program);
        lstrcpyA(pif + lstrlenA(pif) - 3, "PIF");
        DeleteFileA(pif);
    }
    wsprintfA(prefix, "cap.%s", name);
    if (flags != -1)
        win_group(prefix, "group", program);
    wsprintfA(command, "%s W", program);
    tty = start(command, 30);
    begin(prefix, "started");
    addf("%d", tty != 0);
    flush();
    if (!tty)
        return;
    window_state(prefix, "open", tty);
    finish(tty);
}
static void cap_case(void)
{
    DEVMODEA mode;
    RECT work;
    ZeroMemory(&mode, sizeof mode);
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = 1024;
    mode.dmPelsHeight = 768;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    begin("cap", "change");
    addf("%d", (int)ChangeDisplaySettingsA(&mode, 0));
    flush();
    wait(5000);
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    if (work.bottom == GetSystemMetrics(SM_CYSCREEN))
    {
        work.bottom -= 28;
        SystemParametersInfoA(SPI_SETWORKAREA, 0, &work, 0);
    }
    metrics();
    cap_one("none", "C:\\CAPNONE.COM", -1, 0, 0, 0, 0, 0, 0);
    cap_one("fresh", "C:\\CAPFRESH.COM", KEEP, KEEP, KEEP, KEEP, KEEP, 0, 0);
    cap_one("c46", "C:\\CAPC46.COM", KEEP, KEEP, KEEP, KEEP, KEEP, 4, 6);
    cap_one("c1018", "C:\\CAPC1018.COM", KEEP, KEEP, KEEP, KEEP, KEEP, 10, 18);
    cap_one("c1216", "C:\\CAPC1216.COM", KEEP, KEEP, KEEP, KEEP, KEEP, 12, 16);
    cap_one("zero", "C:\\CAPZERO.COM", KEEP, 0, 0, 0, 0, 0, 0);
    cap_one("client", "C:\\CAPCLI.COM", KEEP, 800, 450, KEEP, KEEP, 0, 0);
    cap_one("window", "C:\\CAPWIN.COM", KEEP, KEEP, KEEP, 900, 600, 0, 0);
    cap_one("bare", "C:\\CAPBARE.COM", 1, KEEP, KEEP, KEEP, KEEP, 0, 0);
    burst("cap-last");
    ChangeDisplaySettingsA(0, 0);
    wait(4000);
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    if (work.bottom == GetSystemMetrics(SM_CYSCREEN))
    {
        work.bottom -= 28;
        SystemParametersInfoA(SPI_SETWORKAREA, 0, &work, 0);
    }
    metrics();
}

/* ------------------------------------------------------------ the box */
/* The item of the box whose text is "w x h" (0 and 0: Auto, the first). */
static int box_item(HWND box, int width, int height)
{
    const int count = (int)SendMessageA(box, CB_GETCOUNT, 0, 0);
    int i;
    if (!width)
        return 0;
    for (i = 1; i < count && i < 64; ++i)
    {
        char text[64] = "";
        const char *p;
        int numbers[2] = {0, 0}, n = 0;
        if (SendMessageA(box, CB_GETLBTEXTLEN, i, 0) >= (LRESULT)sizeof text)
            continue;
        SendMessageA(box, CB_GETLBTEXT, i, (LPARAM)text);
        for (p = text; *p && n < 2; ++p)
            if (*p >= '0' && *p <= '9')
            {
                while (*p >= '0' && *p <= '9')
                    numbers[n] = numbers[n] * 10 + (*p++ - '0');
                ++n;
                --p;
            }
        /* A raster size: its item data is a small number (a TrueType one has
           the height in the high word). */
        if (n == 2 && numbers[0] == width && numbers[1] == height &&
            (unsigned)SendMessageA(box, CB_GETITEMDATA, i, 0) < 0x10000u)
            return i;
    }
    return -1;
}
/* Chooses a size as a person does: the box clicked open, Home, Down to
   the item, Enter. */
static void choose(const char *name, HWND tty, int width, int height)
{
    RECT r;
    int item, i;
    found_grab = found_box = 0;
    EnumChildWindows(tty, children, 0);
    begin("box", name);
    if (!found_box)
    {
        add("nobox");
        flush();
        return;
    }
    item = box_item(found_box, width, height);
    if (item < 0)
    {
        add("noitem");
        flush();
        return;
    }
    SetForegroundWindow(tty);
    wait(500);
    GetWindowRect(found_box, &r);
    click((r.left + r.right) / 2, (r.top + r.bottom) / 2);
    wait(500);
    type_key(VK_HOME);
    for (i = 0; i < item; ++i)
        type_key(VK_DOWN);
    type_key(VK_RETURN);
    wait(3000);
    length = 0;
    window_state("box", name, tty);
}
static void box_case(void)
{
    HWND tty;
    RECT r;
    CopyFileA("C:\\DOSPROBE.COM", "C:\\BOXSIZE.COM", FALSE);
    DeleteFileA("C:\\BOXSIZE.PIF");
    tty = start("C:\\BOXSIZE.COM W", 30);
    begin("box", "started");
    addf("%d", tty != 0);
    flush();
    if (!tty)
        return;
    window_state("box", "open", tty);
    choose("c46", tty, 4, 6);
    choose("c812", tty, 8, 12);
    burst("box-812");
    choose("c1018", tty, 10, 18);
    burst("box-1018");
    choose("c1216", tty, 12, 16);
    burst("box-1216");
    choose("auto", tty, 0, 0);
    burst("box-auto");
    choose("c712", tty, 7, 12);
    GetWindowRect(tty, &r);
    SetWindowPos(tty, 0, 0, 0, 300, 200, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    wait(2500);
    window_state("box", "small", tty);
    choose("c812small", tty, 8, 12);
    choose("autosmall", tty, 0, 0);
    SetWindowPos(tty, 0, 300, 200, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    wait(1500);
    window_state("box", "moved", tty);
    choose("c1018moved", tty, 10, 18);
    burst("box-1018moved");
    PostMessageA(tty, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
    wait(2500);
    window_state("box", "max", tty);
    choose("c46max", tty, 4, 6);
    choose("c1018max", tty, 10, 18);
    PostMessageA(tty, WM_SYSCOMMAND, SC_RESTORE, 0);
    wait(2500);
    window_state("box", "restored", tty);
    /* What a shell that sizes the window from another process does: the
       item set and the window told by a message. */
    found_grab = found_box = 0;
    EnumChildWindows(tty, children, 0);
    if (found_box)
    {
        const int item = box_item(found_box, 8, 12);
        SendMessageA(found_box, CB_SETCURSEL, (WPARAM)item, 0);
        SendMessageA(tty, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(found_box), CBN_SELCHANGE), (LPARAM)found_box);
        wait(3000);
        window_state("box", "message", tty);
    }
    finish(tty);
}


/* ------------------------------------------------------------ more */
/* The bytes of the PIF's section "WINDOWS VMM 4.0" where PIFMGR keeps the
   WIN group (0x12C), as the file holds them. */
static void pif_bytes(const char *prefix, const char *name, const char *program)
{
    char path[64];
    static unsigned char file[2048];
    DWORD n = 0;
    HANDLE f;
    int i, k;
    lstrcpyA(path, program);
    lstrcpyA(path + lstrlenA(path) - 3, "PIF");
    begin(prefix, name);
    f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE)
    {
        add("nofile");
        flush();
        return;
    }
    ReadFile(f, file, sizeof file, &n, 0);
    CloseHandle(f);
    addf("size %d", (int)n);
    for (i = 0; i + 16 < (int)n; ++i)
        if (!lstrcmpA((char *)file + i, "WINDOWS VMM 4.0"))
        {
            const int data = file[i + 18] | file[i + 19] << 8, length = file[i + 20] | file[i + 21] << 8;
            addf(" vmm %d", length);
            add(" win");
            for (k = 0; k < 0x26 && data + 0x12c + k + 1 < (int)n; k += 2)
                addf(" %d", get_word(file + data + 0x12c + k));
            break;
        }
    flush();
}
static void notify(const char *name, HWND tty, int width, int height, int code)
{
    int item;
    found_grab = found_box = 0;
    EnumChildWindows(tty, children, 0);
    if (!found_box)
        return;
    item = box_item(found_box, width, height);
    SendMessageA(found_box, CB_SETCURSEL, (WPARAM)item, 0);
    SendMessageA(tty, WM_COMMAND, MAKEWPARAM(GetDlgCtrlID(found_box), code), (LPARAM)found_box);
    wait(2500);
    window_state("more", name, tty);
}
static void more_case(void)
{
    HWND tty;
    char prefix[32];
    CopyFileA("C:\\DOSPROBE.COM", "C:\\MORE.COM", FALSE);
    DeleteFileA("C:\\MORE.PIF");
    tty = start("C:\\MORE.COM W", 30);
    begin("more", "started");
    addf("%d", tty != 0);
    flush();
    if (tty)
    {
        window_state("more", "open", tty);
        /* What WINOLDAP takes for a choice in its box. */
        notify("selchange", tty, 4, 6, CBN_SELCHANGE);
        notify("selendok", tty, 8, 12, CBN_SELENDOK);
        notify("closeup", tty, 7, 12, CBN_CLOSEUP);
        notify("selendcancel", tty, 4, 6, CBN_SELENDCANCEL);
        notify("dblclk", tty, 10, 18, CBN_DBLCLK);
        /* Auto chosen as a person does, then the window given a size. */
        choose("c46", tty, 4, 6);
        choose("auto", tty, 0, 0);
        SetWindowPos(tty, 0, 0, 0, 500, 330, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
        wait(2500);
        window_state("more", "autosized", tty);
        /* A size larger than the screen, then the window asked to be larger. */
        choose("c1018", tty, 10, 18);
        SetWindowPos(tty, 0, -6, -6, 2000, 2000, SWP_NOZORDER | SWP_NOACTIVATE);
        wait(2500);
        window_state("more", "huge", tty);
        SetWindowPos(tty, 0, 0, 0, 900, 600, SWP_NOZORDER | SWP_NOACTIVATE);
        wait(2500);
        window_state("more", "big", tty);
        burst("more-big");
        choose("c812big", tty, 8, 12);
        finish(tty);
    }
    /* What WINOLDAP keeps of a window in its PIF: the program ends and the
       window closes itself ("Close on exit"), or it stays "Finished" and is
       closed. */
    {
        static const char *const programs[2] = {"C:\\WSAVE.COM", "C:\\WFIN.COM"};
        int k;
        for (k = 0; k < 2; ++k)
        {
            unsigned char prg[0x292];
            HANDLE h;
            RECT r;
            char command[64];
            make_pif(programs[k], KEEP, KEEP, KEEP, KEEP, KEEP, KEEP, 0, 0, 0);
            h = pif_open ? pif_open(programs[k], 0, 0, 0) : 0;
            if (h && pif_get(h, (LPCSTR)1, prg, sizeof prg, 0) > 0)
            {
                if (k == 0)
                    prg[0] |= 1;
                else
                    prg[0] &= ~1;
                pif_set(h, (LPCSTR)1, prg, 0x292, 0);
            }
            if (h)
                pif_close(h, 0);
            wsprintfA(prefix, "more.keep%d", k);
            pif_bytes(prefix, "before", programs[k]);
            win_group(prefix, "group", programs[k]);
            wsprintfA(command, "%s W", programs[k]);
            tty = start(command, 30);
            if (!tty)
                continue;
            window_state(prefix, "open", tty);
            GetWindowRect(tty, &r);
            SetWindowPos(tty, 0, 40, 30, 412, 259, SWP_NOZORDER | SWP_NOACTIVATE);
            wait(2500);
            window_state(prefix, "moved", tty);
            finish(tty);
            pif_bytes(prefix, "after", programs[k]);
            win_group(prefix, "groupafter", programs[k]);
            tty = start(command, 30);
            if (tty)
                window_state(prefix, "again", tty);
            finish(tty);
        }
    }
    /* A WIN group written with the size PIFMGR answers. */
    {
        static const int normal[4] = {60, 50, 560, 350};
        make_pif("C:\\WSET.COM", KEEP, KEEP, KEEP, 500, 300, KEEP, normal, 0, 0);
        begin("more", "winset");
        addf("%d", win_set);
        flush();
        win_group("more.wset", "group", "C:\\WSET.COM");
        pif_bytes("more.wset", "bytes", "C:\\WSET.COM");
        tty = start("C:\\WSET.COM W", 30);
        if (tty)
            window_state("more.wset", "open", tty);
        finish(tty);
    }
}
static void hook_lines(const char *part);
/* The height the opening window takes with more lines (VID group). */
static void lines_case(void)
{
    DEVMODEA mode;
    RECT work;
    static const int counts[2] = {50, 43};
    int k;
    ZeroMemory(&mode, sizeof mode);
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = 1024;
    mode.dmPelsHeight = 768;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    begin("lines", "change");
    addf("%d", (int)ChangeDisplaySettingsA(&mode, 0));
    flush();
    wait(5000);
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    if (work.bottom == GetSystemMetrics(SM_CYSCREEN))
    {
        work.bottom -= 28;
        SystemParametersInfoA(SPI_SETWORKAREA, 0, &work, 0);
    }
    metrics();
    for (k = 0; k < 2; ++k)
    {
        char program[32], prefix[32], command[64];
        unsigned char vid[0x20];
        HANDLE h;
        HWND tty;
        int n;
        wsprintfA(program, "C:\\LINES%d.COM", counts[k]);
        make_pif(program, KEEP, KEEP, KEEP, KEEP, KEEP, KEEP, 0, 0, 0);
        h = pif_open ? pif_open(program, 0, 0, 0) : 0;
        wsprintfA(prefix, "lines.l%d", counts[k]);
        if (h && (n = pif_get(h, (LPCSTR)3, vid, sizeof vid, 0)) > 0)
        {
            put_word(vid + 0xa, counts[k]);
            begin(prefix, "vid");
            addf("%d", n);
            addf(",%d", pif_set(h, (LPCSTR)3, vid, n, 0));
            flush();
        }
        if (h)
            pif_close(h, 0);
        wsprintfA(command, "%s W", program);
        hook_lines("lines.before");
        tty = start(command, 30);
        if (!tty)
            continue;
        window_state(prefix, "open", tty);
        finish(tty);
        hook_lines(prefix);
    }
    ChangeDisplaySettingsA(0, 0);
    wait(4000);
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    if (work.bottom == GetSystemMetrics(SM_CYSCREEN))
    {
        work.bottom -= 28;
        SystemParametersInfoA(SPI_SETWORKAREA, 0, &work, 0);
    }
}


/* The rows of a PIF's lines and its font (rows): the window, what the
   program finds, what the window leaves in its PIF. */
static void rows_one(const char *prefix, int count, int cell_width, int cell_height)
{
    char program[32], command[48];
    unsigned char vid[0x20], fnt[0x50];
    char label[24];
    HANDLE h, f;
    HWND tty;
    int i;
    wsprintfA(program, "C:\\%s.COM", prefix);
    wsprintfA(label, "rows.%s", prefix);
    make_pif(program, KEEP, KEEP, KEEP, KEEP, KEEP, KEEP, 0, 0, 0);
    h = pif_open ? pif_open(program, 0, 0, 0) : 0;
    if (h)
    {
        if (pif_get(h, (LPCSTR)3, vid, sizeof vid, 0) > 0)
        {
            put_word(vid + 0xa, count);
            pif_set(h, (LPCSTR)3, vid, 0x1a, 0);
        }
        if (cell_width && pif_get(h, (LPCSTR)8, fnt, sizeof fnt, 0) > 0)
        {
            fnt[0] &= ~0x10;
            fnt[1] &= ~0x08;
            put_word(fnt + 4, cell_width);
            put_word(fnt + 6, cell_height);
            put_word(fnt + 8, cell_width);
            put_word(fnt + 10, cell_height);
            pif_set(h, (LPCSTR)8, fnt, 0x4e, 0);
        }
        pif_close(h, 0);
    }
    DeleteFileA("C:\\ROWS.OUT");
    hook_lines("rows.before");
    wsprintfA(command, "%s R", program);
    tty = start(command, 30);
    if (!tty)
    {
        begin(label, "open");
        add("none");
        flush();
        return;
    }
    window_state(label, "open", tty);
    wait(4000);
    window_state(label, "later", tty);
    begin(label, "program");
    f = CreateFileA("C:\\ROWS.OUT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (f != INVALID_HANDLE_VALUE)
    {
        char text[128];
        DWORD n = 0;
        ReadFile(f, text, sizeof text - 1, &n, 0);
        CloseHandle(f);
        text[n] = 0;
        for (i = 0; text[i]; ++i)
            if (text[i] == '\r' || text[i] == '\n')
                text[i] = 0;
        add(text);
    }
    else
        add("none");
    flush();
    finish(tty);
    hook_lines(label);
    win_group(label, "after", program);
}
static void rows_screen(int width, int height)
{
    DEVMODEA mode;
    RECT work;
    ZeroMemory(&mode, sizeof mode);
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = width;
    mode.dmPelsHeight = height;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    begin("rows", "change");
    addf("%d", (int)ChangeDisplaySettingsA(&mode, 0));
    flush();
    wait(5000);
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    if (work.bottom == GetSystemMetrics(SM_CYSCREEN))
    {
        work.bottom -= 28;
        SystemParametersInfoA(SPI_SETWORKAREA, 0, &work, 0);
    }
    metrics();
}
static void pass_on(const char *file, const char *prefix);
static void rows_case(void)
{
    static const int counts[3] = {25, 43, 50};
    static const int cells[3][2] = {{0, 0}, {8, 12}, {6, 8}};
    int k, c;
    rows_screen(1024, 768);
    for (k = 0; k < 3; ++k)
        for (c = 0; c < 3; ++c)
        {
            char prefix[16];
            wsprintfA(prefix, "R%d%c", counts[k], "AFS"[c]);
            rows_one(prefix, counts[k], cells[c][0], cells[c][1]);
        }
    rows_screen(640, 480);
    rows_one("R43V", 43, 0, 0);
    rows_one("R50V", 50, 0, 0);
    ChangeDisplaySettingsA(0, 0);
    wait(4000);
    /* WIN.COM in an MS-DOS window: what it says. */
    {
        HWND tty;
        int i;
        DeleteFileA("C:\\WINOUT.TXT");
        tty = start("C:\\WINDOWS\\COMMAND.COM /C C:\\WINDOWS\\WIN.COM >C:\\WINOUT.TXT", 30);
        for (i = 0; i < 200 && tty && IsWindow(tty) && IsWindowVisible(tty); ++i)
        {
            char text[64];
            if (GetWindowTextA(tty, text, sizeof text) > 9 && text[0] == 'F' && text[1] == 'i')
                break;
            wait(100);
        }
        if (tty && IsWindow(tty) && IsWindowVisible(tty))
        {
            begin("rows", "winrunning");
            add("1");
            flush();
            PostMessageA(tty, WM_CLOSE, 0, 0);
            wait(3000);
        }
        pass_on("C:\\WINOUT.TXT", "rows.win=");
    }
}

/* ------------------------------------------------------------ dossize */
/* The lines of a file passed on with `prefix` before them. */
static void pass_on(const char *file, const char *prefix)
{
    static char text[32768];
    DWORD n = 0;
    HANDLE f;
    int i, start;
    f = CreateFileA(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE)
        return;
    ReadFile(f, text, sizeof text - 1, &n, 0);
    CloseHandle(f);
    text[n] = 0;
    for (i = start = 0; i <= (int)n; ++i)
        if (i == (int)n || text[i] == '\r' || text[i] == '\n')
        {
            if (i > start)
            {
                text[i] = 0;
                length = 0;
                add(prefix);
                add(text + start);
                flush();
            }
            start = i + 1;
        }
}
/* What the hooks of C:\SIZEHK.DLL saw since the last time. */
static int hooked;
static void hook_lines(const char *part)
{
    char prefix[32];
    if (!hooked)
        return;
    wsprintfA(prefix, "hook.%s.", part);
    pass_on("C:\\SIZEHK.TXT", prefix);
    DeleteFileA("C:\\SIZEHK.TXT");
}
/* Another fixture run to its end, its lines passed on. */
static void chain(const char *part, const char *command_line, const char *file)
{
    STARTUPINFOA info;
    PROCESS_INFORMATION process;
    char command[96], prefix[32];
    int i;
    lstrcpyA(command, command_line);
    ZeroMemory(&info, sizeof info);
    info.cb = sizeof info;
    if (!CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &info, &process))
    {
        begin(part, "started");
        add("0");
        flush();
        return;
    }
    for (i = 0; i < 18000 && WaitForSingleObject(process.hProcess, 0) == WAIT_TIMEOUT; ++i)
        wait(100);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    wsprintfA(prefix, "%s.", part);
    pass_on(file, prefix);
}
/* tools/dos_resize_fixture.c's keys of Size (C:\DOSSIZE.EXE only=key), its
   lines passed on with "dossize." before them. */
static void dossize_case(void)
{
    hook_lines("before");
    chain("dossize", "C:\\DOSSIZE.EXE only=key", "C:\\DOSSIZE.TXT");
    hook_lines("dossize");
}

/* ------------------------------------------------------------ maxplace */
/* A PIF of the program's own as WINOLDAP keeps a place in it: PIFMGR writes
   the file when the Program group changes ("Close on exit" on), not for a
   WIN group a program writes (more.wset). */
static void keeping_pif(const char *program)
{
    unsigned char prg[0x292];
    HANDLE h;
    make_pif(program, KEEP, KEEP, KEEP, KEEP, KEEP, KEEP, 0, 0, 0);
    h = pif_open ? pif_open(program, 0, 0, 0) : 0;
    if (h && pif_get(h, (LPCSTR)1, prg, sizeof prg, 0) > 0)
    {
        prg[0] |= 1;
        pif_set(h, (LPCSTR)1, prg, 0x292, 0);
    }
    if (h)
        pif_close(h, 0);
}
/* The window closed as it opened; moved, sized and closed maximized; then
   opened again, restored and closed; maximized and restored before it
   closes. After each, the WIN group in the file. */
static void maxplace_case(void)
{
    HWND tty;
    RECT r;
    keeping_pif("C:\\WINMAXC.COM");
    pif_bytes("maxplace", "before", "C:\\WINMAXC.COM");
    tty = start("C:\\WINMAXC.COM W", 30);
    if (!tty)
        return;
    window_state("maxplace", "open", tty);
    finish(tty);
    pif_bytes("maxplace", "unmoved", "C:\\WINMAXC.COM");
    tty = start("C:\\WINMAXC.COM W", 30);
    if (!tty)
        return;
    window_state("maxplace", "open2", tty);
    GetWindowRect(tty, &r);
    SetWindowPos(tty, 0, 40, 30, r.right - r.left - 60, r.bottom - r.top - 40, SWP_NOZORDER | SWP_NOACTIVATE);
    wait(2500);
    window_state("maxplace", "moved", tty);
    PostMessageA(tty, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
    wait(2500);
    window_state("maxplace", "max", tty);
    finish(tty);
    pif_bytes("maxplace", "after", "C:\\WINMAXC.COM");
    tty = start("C:\\WINMAXC.COM W", 30);
    if (!tty)
        return;
    window_state("maxplace", "again", tty);
    PostMessageA(tty, WM_SYSCOMMAND, SC_RESTORE, 0);
    wait(2500);
    window_state("maxplace", "restored", tty);
    finish(tty);
    pif_bytes("maxplace", "after2", "C:\\WINMAXC.COM");
    tty = start("C:\\WINMAXC.COM W", 30);
    if (!tty)
        return;
    window_state("maxplace", "open3", tty);
    PostMessageA(tty, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
    wait(2500);
    PostMessageA(tty, WM_SYSCOMMAND, SC_RESTORE, 0);
    wait(2500);
    window_state("maxplace", "maxrestored", tty);
    finish(tty);
    pif_bytes("maxplace", "after3", "C:\\WINMAXC.COM");
    tty = start("C:\\WINMAXC.COM W", 30);
    if (tty)
        window_state("maxplace", "again3", tty);
    finish(tty);
}

/* ------------------------------------------------------------ tracking */
static int sizing_count;
static LRESULT CALLBACK track_procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_SIZING)
    {
        RECT *r = (RECT *)lp;
        char name[16];
        wsprintfA(name, "in%d", sizing_count);
        begin("track", name);
        addf("%d ", (int)wp);
        addrect(r);
        flush();
        /* The moving edge goes back to a multiple of 50 pixels of width
           (right) or height (bottom). */
        if (wp == WMSZ_RIGHT || wp == WMSZ_BOTTOMRIGHT)
            r->right = r->left + (r->right - r->left) / 50 * 50;
        if (wp == WMSZ_BOTTOM || wp == WMSZ_BOTTOMRIGHT)
            r->bottom = r->top + (r->bottom - r->top) / 50 * 50;
        if (wp == WMSZ_LEFT)
            r->left = r->right - (r->right - r->left) / 50 * 50;
        wsprintfA(name, "out%d", sizing_count++);
        begin("track", name);
        addrect(r);
        flush();
        return TRUE;
    }
    return DefWindowProcA(w, m, wp, lp);
}
/* The input of a size loop comes from a thread of its own: the loop runs
   inside the message pump of the window's thread until it ends. */
static HWND track_window;
static DWORD WINAPI track_keys(LPVOID unused)
{
    (void)unused;
    Sleep(800);
    /* Size, the right edge, Right three times, Left once, Enter. */
    PostMessageA(track_window, WM_SYSCOMMAND, SC_SIZE, 0);
    Sleep(800);
    type_key(VK_RIGHT);
    type_key(VK_RIGHT);
    type_key(VK_RIGHT);
    type_key(VK_LEFT);
    type_key(VK_RETURN);
    return 0;
}
static RECT track_start;
static DWORD WINAPI track_mouse(LPVOID unused)
{
    const int x = track_start.right - 2, y = (track_start.top + track_start.bottom) / 2;
    int i;
    (void)unused;
    Sleep(500);
    mouse_to(x, y);
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    Sleep(300);
    /* Right by 20 pixels five times, then to 90 pixels right of the start. */
    for (i = 1; i <= 5; ++i)
    {
        mouse_to(x + 20 * i, y);
        Sleep(200);
    }
    mouse_to(x + 90, y);
    Sleep(300);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    return 0;
}
static void track_case(void)
{
    HWND w = CreateWindowExA(0, "DosWinTrack", "Track", WS_OVERLAPPEDWINDOW, 100, 80, 300, 200, 0, 0,
                             GetModuleHandleA(0), 0);
    RECT r;
    DWORD id;
    HANDLE thread;
    track_window = w;
    ShowWindow(w, SW_SHOWNORMAL);
    SetForegroundWindow(w);
    wait(1000);
    GetWindowRect(w, &r);
    begin("track", "start");
    addrect(&r);
    flush();
    thread = CreateThread(0, 0, track_keys, 0, 0, &id);
    wait(5000);
    WaitForSingleObject(thread, 5000);
    CloseHandle(thread);
    wait(500);
    GetWindowRect(w, &r);
    begin("track", "keys");
    addrect(&r);
    flush();
    SetWindowPos(w, 0, 100, 80, 300, 200, SWP_NOZORDER);
    wait(500);
    GetWindowRect(w, &track_start);
    begin("track", "mouse");
    add("begin");
    flush();
    thread = CreateThread(0, 0, track_mouse, 0, 0, &id);
    wait(4000);
    WaitForSingleObject(thread, 5000);
    CloseHandle(thread);
    wait(800);
    GetWindowRect(w, &r);
    begin("track", "mouse");
    addrect(&r);
    flush();
    DestroyWindow(w);
}

/* Whether a part runs: every part, or those named (separated by commas)
   in C:\DOSWIN.ONE or after "only=" on the command line. */
static int listed(const char *list, const char *part)
{
    while (*list && *list != ' ' && *list != '\r' && *list != '\n')
    {
        int k;
        for (k = 0; part[k] && list[k] == part[k]; ++k)
            ;
        if (!part[k] && (!list[k] || list[k] == ',' || list[k] == ' ' || list[k] == '\r' || list[k] == '\n'))
            return 1;
        while (*list && *list != ',' && *list != ' ' && *list != '\r' && *list != '\n')
            ++list;
        if (*list == ',')
            ++list;
    }
    return 0;
}
/* Parts that run only when they are named: they are measurements of
   their own (a chained fixture, a window closed maximized). */
static int named_only(const char *part)
{
    return !lstrcmpA(part, "maxplace") || !lstrcmpA(part, "dosapi") || !lstrcmpA(part, "rows");
}
static int wanted(const char *command, const char *part)
{
    int i;
    static char one[64];
    HANDLE f = CreateFileA("C:\\DOSWIN.ONE", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (f != INVALID_HANDLE_VALUE)
    {
        DWORD n = 0;
        ReadFile(f, one, sizeof one - 1, &n, 0);
        CloseHandle(f);
        one[n] = 0;
        return listed(one, part);
    }
    for (i = 0; command[i]; ++i)
        if (command[i] == 'o' && command[i + 1] == 'n' && command[i + 2] == 'l' && command[i + 3] == 'y' &&
            command[i + 4] == '=')
            return listed(command + i + 5, part);
    return !named_only(part);
}
static BOOL CALLBACK close_welcome(HWND w, LPARAM unused)
{
    char text[64];
    (void)unused;
    if (IsWindowVisible(w) && GetWindowTextA(w, text, sizeof text) >= 7 && text[0] == 'W' && text[1] == 'e' &&
        text[2] == 'l' && text[3] == 'c' && text[4] == 'o' && text[5] == 'm' && text[6] == 'e')
        PostMessageA(w, WM_CLOSE, 0, 0);
    return TRUE;
}
void mainCRTStartup(void)
{
    HMODULE shell = LoadLibraryA("SHELL32.DLL");
    const char *command = GetCommandLineA();
    WNDCLASSA plain = {0}, track = {0};
    pif_open = (OpenProperties)GetProcAddress(shell, (LPCSTR)9);
    pif_get = (GetProperties)GetProcAddress(shell, (LPCSTR)10);
    pif_set = (SetProperties)GetProcAddress(shell, (LPCSTR)11);
    pif_close = (CloseProperties)GetProcAddress(shell, (LPCSTR)13);
    out = CreateFileA("C:\\DOSWIN.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    plain.lpfnWndProc = plain_procedure;
    plain.hInstance = GetModuleHandleA(0);
    plain.hCursor = LoadCursorA(0, IDC_ARROW);
    plain.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    plain.lpszClassName = "DosWinPlain";
    RegisterClassA(&plain);
    track = plain;
    track.lpfnWndProc = track_procedure;
    track.lpszClassName = "DosWinTrack";
    RegisterClassA(&track);
    wait(2000);
    EnumWindows(close_welcome, 0);
    wait(1000);
    length = 0;
    add("begin=1");
    flush();
    /* A session without a taskbar gets the band of one at the bottom, 28
       pixels, as the work area of the measuring machine has it. */
    {
        RECT work;
        SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
        if (work.bottom == GetSystemMetrics(SM_CYSCREEN))
        {
            work.bottom -= 28;
            SystemParametersInfoA(SPI_SETWORKAREA, 0, &work, 0);
        }
    }
    metrics();
    if (GetFileAttributesA("C:\\SIZEHK.DLL") != 0xffffffffu)
    {
        HMODULE dll = LoadLibraryA("C:\\SIZEHK.DLL");
        void (*install)(void) = dll ? (void (*)(void))GetProcAddress(dll, "Install") : 0;
        if (install)
        {
            install();
            hooked = 1;
            DeleteFileA("C:\\SIZEHK.TXT");
        }
    }
    if (wanted(command, "track"))
        track_case();
    if (wanted(command, "place"))
        place_case();
    if (wanted(command, "win"))
        win_cases();
    if (wanted(command, "box"))
        box_case();
    if (wanted(command, "cap"))
        cap_case();
    if (wanted(command, "more"))
        more_case();
    if (wanted(command, "lines"))
        lines_case();
    if (wanted(command, "dossize"))
        dossize_case();
    if (wanted(command, "rows"))
        rows_case();
    if (wanted(command, "maxplace"))
        maxplace_case();
    if (wanted(command, "dosapi"))
        chain("dosapi", "C:\\DOSAPI.EXE", "C:\\DOSAPI.TXT");
    length = 0;
    add("done=1");
    flush();
    CloseHandle(out);
    if (com != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
        CloseHandle(com);
    }
    ExitProcess(0);
}
