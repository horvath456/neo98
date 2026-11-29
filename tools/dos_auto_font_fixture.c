/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The font "Auto" of the MS-DOS window at several screen sizes, and the text
 * area of a graphics mode (tools/test_dos_auto_font_host.py), measured with
 * the same program in Windows 95 OSR2 and Windows 98 SE.
 *
 * For the screen as it is, then for each other size the display takes
 * (ChangeDisplaySettings, 640 x 480 to 1280 x 1024; none when the command
 * line says "once" or C:\DOSAUTO.ONE exists):
 *
 * - the metrics, the work area, and three windows of the top level that
 *   USER places and sizes itself (CW_USEDEFAULT), one after the other;
 * - a DOS program without a PIF (C:\AUTOn.COM, tools/dos_probe_fixture.asm
 *   with "G") that fills its text screen: the window, its client area, the
 *   text area "ttyGrab", the toolbar, the placement, as it opens, maximized
 *   and restored again, and after the window was made smaller;
 * - the same in modes 13h and 12h, with the bounds of the white pixels in
 *   the text area;
 * - the same once more at the first size with a work area 300 pixels high;
 * - the FNT and WIN groups PIFMGR gives for the program before and while it
 *   runs, and, when a measurement puts C:\SIZEHK.DLL beside it, the sizes
 *   its hooks saw the window take.
 *
 * C:\DOSAUTO.TXT (and COM1, when it opens) gets name=value lines.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static char line[512];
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
static void rect(const char *prefix, const char *name, const RECT *r)
{
    begin(prefix, name);
    addf("%d", r->left);
    addf(",%d", r->top);
    addf(",%d", r->right);
    addf(",%d", r->bottom);
    flush();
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

static LRESULT CALLBACK plain(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    return DefWindowProcA(w, m, wp, lp);
}

/* What USER makes of CW_USEDEFAULT: three windows in a row. */
static void default_windows(const char *prefix)
{
    HWND made[3];
    char name[32];
    int i;
    for (i = 0; i < 3; ++i)
    {
        RECT r;
        made[i] = CreateWindowExA(0, "AutoPlain", "Plain", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT,
                                  CW_USEDEFAULT, CW_USEDEFAULT, 0, 0, GetModuleHandleA(0), 0);
        ShowWindow(made[i], SW_SHOWNORMAL);
        wait(300);
        GetWindowRect(made[i], &r);
        wsprintfA(name, "default.%d", i);
        rect(prefix, name, &r);
    }
    for (i = 0; i < 3; ++i)
        DestroyWindow(made[i]);
    wait(500);
}

static HWND found_tty, found_grab, found_bar, found_box;
static BOOL CALLBACK children(HWND w, LPARAM unused)
{
    char klass[32];
    (void)unused;
    GetClassNameA(w, klass, sizeof klass);
    if (!lstrcmpiA(klass, "ttyGrab"))
        found_grab = w;
    else if (!lstrcmpiA(klass, "ToolbarWindow") || !lstrcmpiA(klass, "ToolbarWindow32"))
        found_bar = w;
    else if (!lstrcmpiA(klass, "ComboBox"))
        found_box = w;
    return TRUE;
}

/* The window and its parts, as offsets in the client area. */
static void parts(const char *prefix, const char *state, HWND tty)
{
    RECT window, client, r;
    POINT origin = {0, 0};
    WINDOWPLACEMENT place;
    char name[48], text[64];
    found_grab = found_bar = found_box = 0;
    EnumChildWindows(tty, children, 0);
    GetWindowRect(tty, &window);
    GetClientRect(tty, &client);
    ClientToScreen(tty, &origin);
    wsprintfA(name, "%s.window", state);
    rect(prefix, name, &window);
    wsprintfA(name, "%s.client", state);
    rect(prefix, name, &client);
    if (found_grab)
    {
        GetWindowRect(found_grab, &r);
        OffsetRect(&r, -origin.x, -origin.y);
        wsprintfA(name, "%s.grab", state);
        rect(prefix, name, &r);
    }
    if (found_bar && IsWindowVisible(found_bar))
    {
        GetWindowRect(found_bar, &r);
        OffsetRect(&r, -origin.x, -origin.y);
        wsprintfA(name, "%s.toolbar", state);
        rect(prefix, name, &r);
    }
    if (found_box)
    {
        const int at = (int)SendMessageA(found_box, CB_GETCURSEL, 0, 0);
        text[0] = 0;
        if (at >= 0 && SendMessageA(found_box, CB_GETLBTEXTLEN, at, 0) < (LRESULT)sizeof text)
            SendMessageA(found_box, CB_GETLBTEXT, at, (LPARAM)text);
        wsprintfA(name, "%s.box", state);
        begin(prefix, name);
        add("\"");
        add(text);
        add("\"");
        addf(",%x", at >= 0 ? (int)SendMessageA(found_box, CB_GETITEMDATA, at, 0) : -1);
        flush();
    }
    place.length = sizeof place;
    if (GetWindowPlacement(tty, &place))
    {
        wsprintfA(name, "%s.show", state);
        begin(prefix, name);
        addf("%d", place.showCmd);
        flush();
        wsprintfA(name, "%s.normal", state);
        rect(prefix, name, &place.rcNormalPosition);
    }
}

/* The bounds of the white pixels in the text area, along its middle row and
   column. */
static void white(const char *prefix, const char *state, HWND tty)
{
    RECT area;
    HDC dc;
    int x, y, left = -1, right = -1, top = -1, bottom = -1;
    char name[48];
    found_grab = 0;
    EnumChildWindows(tty, children, 0);
    if (!found_grab)
        return;
    GetClientRect(found_grab, &area);
    dc = GetDC(found_grab);
    for (x = 0; x < area.right; ++x)
        if ((GetPixel(dc, x, area.bottom / 2) & 0xffffff) == 0xffffff)
        {
            if (left < 0)
                left = x;
            right = x;
        }
    for (y = 0; y < area.bottom; ++y)
        if ((GetPixel(dc, area.right / 2, y) & 0xffffff) == 0xffffff)
        {
            if (top < 0)
                top = y;
            bottom = y;
        }
    ReleaseDC(found_grab, dc);
    wsprintfA(name, "%s.white", state);
    begin(prefix, name);
    addf("%d", left);
    addf(",%d", top);
    addf(",%d", right + 1);
    addf(",%d", bottom + 1);
    flush();
}

/* What the sizes hook of a measurement wrote (C:\SIZEHK.TXT, when the
   DLL is there), and then nothing more. */
static void hook_log(const char *prefix, const char *name)
{
    char got[1500];
    DWORD n = 0;
    HANDLE f = CreateFileA("C:\\SIZEHK.TXT", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE)
        return;
    ReadFile(f, got, sizeof got - 1, &n, 0);
    CloseHandle(f);
    got[n] = 0;
    DeleteFileA("C:\\SIZEHK.TXT");
    begin(prefix, name);
    add(got);
    flush();
}

typedef HANDLE(WINAPI *OpenProperties)(LPCSTR, LPCSTR, UINT, UINT);
typedef int(WINAPI *GetProperties)(HANDLE, LPCSTR, LPVOID, int, UINT);
typedef HANDLE(WINAPI *CloseProperties)(HANDLE, UINT);

/* The FNT and WIN groups PIFMGR gives for the program. */
static void groups(const char *prefix, const char *name, const char *program)
{
    HMODULE shell = LoadLibraryA("SHELL32.DLL");
    OpenProperties open = (OpenProperties)GetProcAddress(shell, (LPCSTR)9);
    GetProperties get = (GetProperties)GetProcAddress(shell, (LPCSTR)10);
    CloseProperties close = (CloseProperties)GetProcAddress(shell, (LPCSTR)13);
    unsigned char fnt[0x4e], win[0x26];
    char key[48];
    HANDLE h;
    int k;
    if (!open || !get || !close || !(h = open(program, 0, 0, 0)))
        return;
    if (get(h, (LPCSTR)8, fnt, sizeof fnt, 0) > 0)
    {
        wsprintfA(key, "%s.fnt", name);
        begin(prefix, key);
        for (k = 0; k < 12; k += 2)
            addf(k ? " %d" : "%x", fnt[k] | fnt[k + 1] << 8);
        flush();
    }
    if (get(h, (LPCSTR)9, win, sizeof win, 0) > 0)
    {
        wsprintfA(key, "%s.win", name);
        begin(prefix, key);
        for (k = 0; k < (int)sizeof win; k += 2)
            addf(k ? " %d" : "%x", (short)(win[k] | win[k + 1] << 8));
        flush();
    }
    close(h, 0);
}

/* C:\PROBE.OUT with this text, written by the DOS program. */
static int probe_is(const char *want, int seconds)
{
    int i;
    for (i = 0; i < seconds * 10; ++i)
    {
        HANDLE f = CreateFileA("C:\\PROBE.OUT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
        if (f != INVALID_HANDLE_VALUE)
        {
            char got[8] = {0};
            DWORD n = 0;
            ReadFile(f, got, sizeof got - 1, &n, 0);
            CloseHandle(f);
            if (n && !lstrcmpA(got, want))
                return 1;
        }
        wait(100);
    }
    return 0;
}

static void key_n(HWND tty)
{
    SetForegroundWindow(tty);
    wait(300);
    keybd_event('N', 0x31, 0, 0);
    wait(80);
    keybd_event('N', 0x31, KEYEVENTF_KEYUP, 0);
}

static HWND window_before;
static HWND find_tty(void)
{
    HWND w = FindWindowA("tty", 0);
    return w && w != window_before ? w : 0;
}

static void dos_case(const char *prefix, const char *program)
{
    char command[64];
    HWND tty = 0;
    RECT r;
    int i;
    DeleteFileA("C:\\PROBE.OUT");
    DeleteFileA("C:\\SIZEHK.TXT");
    groups(prefix, "before", program);
    wsprintfA(command, "%s G", program);
    begin(prefix, "started");
    addf("%d", WinExec(command, SW_SHOWNORMAL) > 31);
    flush();
    for (i = 0; i < 300 && !tty; ++i)
    {
        wait(100);
        tty = find_tty();
    }
    begin(prefix, "text");
    addf("%d", tty && probe_is("T", 30));
    flush();
    if (!tty)
        return;
    wait(2500);
    parts(prefix, "open", tty);
    white(prefix, "open", tty);
    hook_log(prefix, "open.hook");
    groups(prefix, "open", program);
    PostMessageA(tty, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
    wait(2500);
    parts(prefix, "max", tty);
    white(prefix, "max", tty);
    hook_log(prefix, "max.hook");
    PostMessageA(tty, WM_SYSCOMMAND, SC_RESTORE, 0);
    wait(2500);
    parts(prefix, "restored", tty);
    hook_log(prefix, "restored.hook");
    /* Smaller by a third, as a frame dragged by the mouse. */
    GetWindowRect(tty, &r);
    SetWindowPos(tty, 0, 0, 0, (r.right - r.left) * 2 / 3, (r.bottom - r.top) * 2 / 3, SWP_NOMOVE | SWP_NOZORDER);
    wait(2500);
    parts(prefix, "smaller", tty);
    white(prefix, "smaller", tty);
    hook_log(prefix, "smaller.hook");
    SetWindowPos(tty, 0, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
    wait(1500);
    key_n(tty);
    begin(prefix, "mode13");
    addf("%d", probe_is("13", 30));
    flush();
    wait(2500);
    parts(prefix, "13", tty);
    white(prefix, "13", tty);
    PostMessageA(tty, WM_SYSCOMMAND, SC_MAXIMIZE, 0);
    wait(2500);
    parts(prefix, "13max", tty);
    PostMessageA(tty, WM_SYSCOMMAND, SC_RESTORE, 0);
    wait(2000);
    key_n(tty);
    begin(prefix, "mode12");
    addf("%d", probe_is("12", 30));
    flush();
    wait(2500);
    parts(prefix, "12", tty);
    white(prefix, "12", tty);
    key_n(tty);
    for (i = 0; i < 100 && IsWindow(tty) && IsWindowVisible(tty); ++i)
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
    window_before = IsWindow(tty) ? tty : 0;
}

static void screen(const char *prefix)
{
    RECT work;
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    begin(prefix, "screen");
    addf("%d", GetSystemMetrics(SM_CXSCREEN));
    addf(",%d", GetSystemMetrics(SM_CYSCREEN));
    flush();
    rect(prefix, "work", &work);
    begin(prefix, "metrics");
    addf("caption %d", GetSystemMetrics(SM_CYCAPTION));
    addf(" frame %d", GetSystemMetrics(SM_CXFRAME));
    addf(",%d", GetSystemMetrics(SM_CYFRAME));
    addf(" edge %d", GetSystemMetrics(SM_CXEDGE));
    addf(" size %d", GetSystemMetrics(SM_CXSIZE));
    addf(",%d", GetSystemMetrics(SM_CYSIZE));
    flush();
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
    static const int sizes[][2] = {{640, 480}, {800, 600}, {1024, 768}, {1280, 1024}, {1152, 864}, {1600, 1200}};
    const char *command = GetCommandLineA();
    int once = 0, i, first = -1;
    WNDCLASSA klass = {0};
    char prefix[16], program[32];
    for (i = 0; command[i]; ++i)
        if (command[i] == 'o' && command[i + 1] == 'n' && command[i + 2] == 'c' && command[i + 3] == 'e')
            once = 1;
    if (GetFileAttributesA("C:\\DOSAUTO.ONE") != 0xffffffffu)
        once = 1;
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
    out = CreateFileA("C:\\DOSAUTO.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    wait(3000);
    EnumWindows(close_welcome, 0);
    wait(1000);
    if (GetFileAttributesA("C:\\SIZEHK.DLL") != 0xffffffffu)
    {
        HMODULE dll = LoadLibraryA("C:\\SIZEHK.DLL");
        void (*install)(void) = dll ? (void (*)(void))GetProcAddress(dll, "Install") : 0;
        if (install)
            install();
    }
    klass.lpfnWndProc = plain;
    klass.hInstance = GetModuleHandleA(0);
    klass.hCursor = LoadCursorA(0, IDC_ARROW);
    klass.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    klass.lpszClassName = "AutoPlain";
    RegisterClassA(&klass);
    /* The screen as it is first, then the other sizes the display takes. */
    for (i = -1; i < (once ? 0 : (int)(sizeof sizes / sizeof *sizes)); ++i)
    {
        if (i >= 0)
        {
            DEVMODEA mode;
            LONG changed;
            if (GetSystemMetrics(SM_CXSCREEN) == sizes[i][0] && GetSystemMetrics(SM_CYSCREEN) == sizes[i][1] &&
                i == first)
                continue;
            ZeroMemory(&mode, sizeof mode);
            mode.dmSize = sizeof mode;
            mode.dmPelsWidth = sizes[i][0];
            mode.dmPelsHeight = sizes[i][1];
            mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
            changed = ChangeDisplaySettingsA(&mode, 0);
            wsprintfA(prefix, "s%d", i);
            begin(prefix, "change");
            addf("%d", changed);
            flush();
            if (changed != DISP_CHANGE_SUCCESSFUL)
                continue;
            wait(5000);
        }
        else
        {
            int k;
            lstrcpyA(prefix, "now");
            for (k = 0; k < (int)(sizeof sizes / sizeof *sizes); ++k)
                if (GetSystemMetrics(SM_CXSCREEN) == sizes[k][0] && GetSystemMetrics(SM_CYSCREEN) == sizes[k][1])
                    first = k;
        }
        screen(prefix);
        default_windows(prefix);
        wsprintfA(program, "C:\\AUTO%d.COM", i + 1);
        CopyFileA("C:\\DOSPROBE.COM", program, FALSE);
        dos_case(prefix, program);
        wait(1000);
        /* The screen as it is, with a work area 300 pixels high: what
           follows the screen and what follows the work area. */
        if (i < 0)
        {
            RECT work, small;
            SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
            small = work;
            small.bottom = small.top + 300;
            SystemParametersInfoA(SPI_SETWORKAREA, 0, &small, 0);
            wait(1000);
            screen("low");
            default_windows("low");
            CopyFileA("C:\\DOSPROBE.COM", "C:\\AUTOLOW.COM", FALSE);
            dos_case("low", "C:\\AUTOLOW.COM");
            SystemParametersInfoA(SPI_SETWORKAREA, 0, &work, 0);
            wait(1000);
        }
    }
    if (!once)
        ChangeDisplaySettingsA(0, 0);
    wait(2000);
    {
        WIN32_FIND_DATAA data;
        HANDLE find = FindFirstFileA("C:\\WINDOWS\\PIF\\*.PIF", &data);
        length = 0;
        add("pifs=");
        if (find != INVALID_HANDLE_VALUE)
        {
            do
            {
                add(data.cFileName);
                add(" ");
            } while (FindNextFileA(find, &data));
            FindClose(find);
        }
        find = FindFirstFileA("C:\\*.PIF", &data);
        if (find != INVALID_HANDLE_VALUE)
        {
            do
            {
                add(data.cFileName);
                add(" ");
            } while (FindNextFileA(find, &data));
            FindClose(find);
        }
        flush();
    }
    length = 0;
    add("done=1");
    flush();
    CloseHandle(out);
    ExitProcess(0);
}
