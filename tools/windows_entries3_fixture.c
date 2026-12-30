/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The 32-bit side of the third set of entries
 * (tools/test_windows_entries3_host.py):
 *
 * sig        GetLocaleInfoA(LOCALE_FONTSIGNATURE) and TranslateCharsetInfo
 *            with TCI_SRCLOCALE for every locale EnumSystemLocalesA lists.
 * updown     up-down controls of COMCTL32 beside an edit: where the
 *            alignment styles put both, the text and the answers of the
 *            UDM_ messages, the pixels of the control.
 * win16      starts tools/windows_entries3_win16_fixture.asm (GAPS16.EXE)
 *            and closes the boxes and dialogs it opens (SHFormatDrive),
 *            writing their texts; then its lines.
 * drop       WM_DROPFILES of this program to a window of GAPS16.EXE: a
 *            DROPFILES posted, sent, with wide names, outside the client
 *            area and in a fixed block; the 16-bit side writes what it
 *            gets, this side what is left of its handle.
 * format32   SHELL32's SHFormatDrive of C:.
 *
 * Every line goes into C:\GAPS32.TXT and to COM1. Under QEMU the program
 * then starts C:\MEAS\HOOKTYPE.EXE, which writes MEASURE_DONE; without it
 * the last line is MEASURE_DONE.
 */
#include <windows.h>
#include <shellapi.h>
#include <commctrl.h>
#include <shlobj.h>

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

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static CRITICAL_SECTION lock;
static void put(const char *s)
{
    DWORD n;
    EnterCriticalSection(&lock);
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, s, lstrlenA(s), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, s, lstrlenA(s), &n, 0);
    LeaveCriticalSection(&lock);
}
static char line[2048];
static void addf(const char *format, ...)
{
    char piece[1024];
    va_list list;
    va_start(list, format);
    wvsprintfA(piece, format, list);
    va_end(list);
    if (lstrlenA(line) + lstrlenA(piece) < (int)sizeof line - 3)
        lstrcatA(line, piece);
}
static void flush(void)
{
    lstrcatA(line, "\r\n");
    put(line);
    line[0] = 0;
}
static void hex(const unsigned char *p, int n)
{
    int i;
    for (i = 0; i < n; ++i)
        addf("%02x", p[i]);
}
static void pump(DWORD ms)
{
    const DWORD end = GetTickCount() + ms;
    MSG m;
    while ((int)(end - GetTickCount()) > 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        MsgWaitForMultipleObjects(0, 0, FALSE, 10, QS_ALLINPUT);
    }
}
static HINSTANCE instance;

/* ------------------------------------------------------------------ sig */

static DWORD locales[400];
static int locale_count;
static BOOL CALLBACK locale_found(LPSTR name)
{
    DWORD value = 0;
    int i;
    for (i = 0; name[i]; ++i)
    {
        const char c = name[i];
        value = value * 16 + (c >= '0' && c <= '9' ? c - '0' : (c | 32) - 'a' + 10);
    }
    if (locale_count < 400)
        locales[locale_count++] = value;
    return TRUE;
}
static void sig(void)
{
    int i, j;
    unsigned char buffer[80];
    EnumSystemLocalesA(locale_found, LCID_SUPPORTED);
    for (i = 1; i < locale_count; ++i)
        for (j = i; j > 0 && locales[j - 1] > locales[j]; --j)
        {
            const DWORD t = locales[j];
            locales[j] = locales[j - 1];
            locales[j - 1] = t;
        }
    addf("sig.count=%d", locale_count);
    flush();
    for (i = 0; i < locale_count; ++i)
    {
        CHARSETINFO cs;
        int n;
        BOOL r;
        memset(buffer, 0xcc, sizeof buffer);
        SetLastError(0);
        n = GetLocaleInfoA(locales[i], 0x58, (LPSTR)buffer, 64);
        addf("sig %x=%d/%u:", (unsigned)locales[i], n, (unsigned)GetLastError());
        hex(buffer, n > 0 && n <= 64 ? n : 0);
        memset(&cs, 0x55, sizeof cs);
        SetLastError(0);
        r = TranslateCharsetInfo((DWORD *)(DWORD_PTR)locales[i], &cs, TCI_SRCLOCALE);
        addf(" tci=%d/%u,%u,%u,%08x%08x%08x%08x,%08x%08x", r, (unsigned)GetLastError(), cs.ciCharset, cs.ciACP,
             (unsigned)cs.fs.fsUsb[0], (unsigned)cs.fs.fsUsb[1], (unsigned)cs.fs.fsUsb[2], (unsigned)cs.fs.fsUsb[3],
             (unsigned)cs.fs.fsCsb[0], (unsigned)cs.fs.fsCsb[1]);
        flush();
    }
    {
        int n;
        SetLastError(0);
        n = GetLocaleInfoA(0x409, 0x58, 0, 0);
        addf("sig.size=%d/%u", n, (unsigned)GetLastError());
        memset(buffer, 0xcc, sizeof buffer);
        SetLastError(0);
        n = GetLocaleInfoA(0x409, 0x58, (LPSTR)buffer, 4);
        addf(" small=%d/%u:", n, (unsigned)GetLastError());
        hex(buffer, 6);
        SetLastError(0);
        n = GetLocaleInfoA(0x409, 0x20000058, (LPSTR)buffer, 64);
        addf(" number=%d/%u", n, (unsigned)GetLastError());
        memset(buffer, 0xcc, sizeof buffer);
        SetLastError(0);
        n = GetLocaleInfoA(LOCALE_USER_DEFAULT, 0x58, (LPSTR)buffer, 64);
        addf(" user=%d/%u:", n, (unsigned)GetLastError());
        hex(buffer, n > 0 && n <= 64 ? n : 0);
        flush();
    }
}

/* --------------------------------------------------------------- updown */

static LRESULT CALLBACK parent_procedure(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    return DefWindowProcA(hwnd, message, wp, lp);
}
static void place(HWND parent, HWND child, RECT *r)
{
    GetWindowRect(child, r);
    MapWindowPoints(0, parent, (POINT *)r, 2);
}
static char colour_letter(COLORREF c)
{
    if (c == GetSysColor(COLOR_3DFACE))
        return '.';
    if (c == GetSysColor(COLOR_3DSHADOW))
        return 'g';
    if (c == GetSysColor(COLOR_3DHILIGHT))
        return 'w';
    if (c == GetSysColor(COLOR_3DDKSHADOW))
        return '#';
    if (c == GetSysColor(COLOR_3DLIGHT))
        return 'l';
    if (c == GetSysColor(COLOR_BTNTEXT))
        return 'k';
    if (c == GetSysColor(COLOR_WINDOW))
        return 'W';
    if (c == GetSysColor(COLOR_GRAYTEXT))
        return 'G';
    return '?';
}
static void pixels(const char *name, HWND parent, const RECT *r)
{
    HDC dc = GetDC(parent);
    int x, y;
    for (y = r->top; y < r->bottom && y < r->top + 40; ++y)
    {
        addf("updown.%s.px%d=", name, y - r->top);
        for (x = r->left; x < r->right && x < r->left + 40; ++x)
        {
            char piece[2] = {colour_letter(GetPixel(dc, x, y)), 0};
            addf("%s", piece);
        }
        flush();
    }
    ReleaseDC(parent, dc);
}
static void updown(void)
{
    static const struct
    {
        const char *name;
        DWORD style, edit_style, edit_ex;
        int x, y, cx, cy, buddy_later, draw;
    } cases[] = {
        {"right", UDS_ALIGNRIGHT | UDS_AUTOBUDDY | UDS_SETBUDDYINT | UDS_ARROWKEYS, 0, WS_EX_CLIENTEDGE, 0, 0, 0, 0, 0, 1},
        {"left", UDS_ALIGNLEFT | UDS_AUTOBUDDY | UDS_SETBUDDYINT, 0, WS_EX_CLIENTEDGE, 0, 0, 0, 0, 0, 1},
        {"horz", UDS_ALIGNRIGHT | UDS_HORZ | UDS_AUTOBUDDY, 0, WS_EX_CLIENTEDGE, 0, 0, 0, 0, 0, 1},
        {"border", UDS_ALIGNRIGHT | UDS_AUTOBUDDY | UDS_SETBUDDYINT, WS_BORDER, 0, 0, 0, 0, 0, 0, 1},
        {"plain", UDS_ALIGNRIGHT | UDS_AUTOBUDDY, 0, 0, 0, 0, 0, 0, 0, 0},
        {"none", UDS_AUTOBUDDY | UDS_SETBUDDYINT, 0, WS_EX_CLIENTEDGE, 150, 5, 16, 30, 0, 0},
        {"sized", UDS_ALIGNRIGHT | UDS_AUTOBUDDY | UDS_SETBUDDYINT, 0, WS_EX_CLIENTEDGE, 150, 5, 30, 40, 0, 0},
        {"nothousands", UDS_ALIGNRIGHT | UDS_AUTOBUDDY | UDS_SETBUDDYINT | UDS_NOTHOUSANDS, 0, WS_EX_CLIENTEDGE, 0, 0, 0, 0, 0, 0},
        {"later", UDS_ALIGNRIGHT | UDS_SETBUDDYINT, 0, WS_EX_CLIENTEDGE, 150, 5, 16, 30, 1, 0},
        {"wrapleft", UDS_ALIGNLEFT | UDS_WRAP | UDS_AUTOBUDDY | UDS_SETBUDDYINT | UDS_ARROWKEYS, 0, WS_EX_CLIENTEDGE, 0, 0, 0, 0, 0, 0},
    };
    WNDCLASSA c;
    HWND parent;
    unsigned i;
    INITCOMMONCONTROLSEX icc = {sizeof icc, ICC_UPDOWN_CLASS};
    InitCommonControls();
    InitCommonControlsEx(&icc);
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = parent_procedure;
    c.hInstance = instance;
    c.hbrBackground = (HBRUSH)(COLOR_3DFACE + 1);
    c.lpszClassName = "UpDownParent";
    RegisterClassA(&c);
    parent = CreateWindowExA(0, "UpDownParent", "UpDown", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 20, 20, 400, 300, 0, 0,
                             instance, 0);
    SetForegroundWindow(parent);
    pump(200);
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i)
    {
        HWND edit, control;
        RECT e, u;
        char text[32];
        LRESULT pos;
        edit = CreateWindowExA(cases[i].edit_ex, "EDIT", "7", WS_CHILD | WS_VISIBLE | cases[i].edit_style, 20, 40, 100, 24,
                               parent, (HMENU)100, instance, 0);
        control = CreateWindowExA(0, UPDOWN_CLASSA, "", WS_CHILD | WS_VISIBLE | cases[i].style, cases[i].x, cases[i].y,
                                  cases[i].cx, cases[i].cy, parent, (HMENU)101, instance, 0);
        if (cases[i].buddy_later)
            addf("updown.%s.setbuddy=%d,", cases[i].name, SendMessageA(control, UDM_SETBUDDY, (WPARAM)edit, 0) ? 1 : 0);
        else
            addf("updown.%s=", cases[i].name);
        if (!control)
        {
            addf("none");
            flush();
            DestroyWindow(edit);
            continue;
        }
        SendMessageA(control, UDM_SETRANGE, 0, MAKELONG(5000, 0));
        SendMessageA(control, UDM_SETPOS, 0, MAKELONG(1234, 0));
        pump(100);
        place(parent, edit, &e);
        place(parent, control, &u);
        GetWindowTextA(edit, text, sizeof text);
        pos = SendMessageA(control, UDM_GETPOS, 0, 0);
        addf("edit:%d,%d,%d,%d,updown:%d,%d,%d,%d,style:%x,buddy:%d,text:\"%s\",pos:%x", e.left, e.top, e.right, e.bottom,
             u.left, u.top, u.right, u.bottom, (unsigned)GetWindowLongA(control, GWL_STYLE),
             SendMessageA(control, UDM_GETBUDDY, 0, 0) == (LRESULT)edit, text, (unsigned)pos);
        if (cases[i].style & UDS_ARROWKEYS)
        {
            SetFocus(edit);
            SendMessageA(edit, WM_KEYDOWN, VK_UP, 0x00480001);
            SendMessageA(edit, WM_KEYUP, VK_UP, 0xc0480001);
            GetWindowTextA(edit, text, sizeof text);
            addf(",up:%x/\"%s\"", (unsigned)SendMessageA(control, UDM_GETPOS, 0, 0), text);
        }
        flush();
        if (cases[i].draw)
        {
            InvalidateRect(parent, 0, TRUE);
            UpdateWindow(parent);
            pump(100);
            pixels(cases[i].name, parent, &u);
        }
        DestroyWindow(control);
        DestroyWindow(edit);
    }
    {
        /* the UDM_ messages on one control */
        HWND edit = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "", WS_CHILD | WS_VISIBLE, 20, 40, 100, 24, parent, 0,
                                    instance, 0);
        HWND control = CreateWindowExA(0, UPDOWN_CLASSA, "", WS_CHILD | WS_VISIBLE | UDS_ALIGNRIGHT | UDS_SETBUDDYINT,
                                       0, 0, 0, 0, parent, 0, instance, 0);
        UDACCEL accel[3] = {{0, 1}, {2, 5}, {4, 20}}, back[4];
        int low = -1, high = -1, error = -1;
        addf("udm range=%x", (unsigned)SendMessageA(control, UDM_GETRANGE, 0, 0));
        addf(",setrange=%x", (unsigned)SendMessageA(control, UDM_SETRANGE, 0, MAKELONG(10, -10)));
        addf(",getrange=%x", (unsigned)SendMessageA(control, UDM_GETRANGE, 0, 0));
        addf(",setpos=%x", (unsigned)SendMessageA(control, UDM_SETPOS, 0, MAKELONG(30, 0)));
        addf(",getpos=%x", (unsigned)SendMessageA(control, UDM_GETPOS, 0, 0));
        addf(",setbuddy=%d", SendMessageA(control, UDM_SETBUDDY, (WPARAM)edit, 0) != 0);
        addf(",getbuddy=%d", SendMessageA(control, UDM_GETBUDDY, 0, 0) == (LRESULT)edit);
        addf(",setaccel=%x", (unsigned)SendMessageA(control, UDM_SETACCEL, 3, (LPARAM)accel));
        addf(",getaccel=%x", (unsigned)SendMessageA(control, UDM_GETACCEL, 4, (LPARAM)back));
        addf(",accel=%u/%u", back[2].nSec, back[2].nInc);
        addf(",setbase=%x", (unsigned)SendMessageA(control, UDM_SETBASE, 16, 0));
        addf(",getbase=%x", (unsigned)SendMessageA(control, UDM_GETBASE, 0, 0));
        addf(",badbase=%x", (unsigned)SendMessageA(control, UDM_SETBASE, 7, 0));
        addf(",setrange32=%x", (unsigned)SendMessageA(control, UDM_SETRANGE32, (WPARAM)-100000, 100000));
        SendMessageA(control, UDM_GETRANGE32, (WPARAM)&low, (LPARAM)&high);
        addf(",range32=%d,%d", low, high);
        addf(",setpos32=%x", (unsigned)SendMessageA(control, 0x471, 0, 70000));
        {
            const unsigned position = SendMessageA(control, 0x472, 0, (LPARAM)&error);
            addf(",getpos32=%x/%d", position, error);
        }
        {
            char text[32];
            GetWindowTextA(edit, text, sizeof text);
            addf(",text=\"%s\"", text);
        }
        addf(",unicode=%x", (unsigned)SendMessageA(control, 0x2006, 0, 0));
        addf(",user0=%x,user64=%x,user73=%x,user7f=%x", (unsigned)SendMessageA(control, WM_USER, 1, 2),
             (unsigned)SendMessageA(control, WM_USER + 0x64, 1, 2), (unsigned)SendMessageA(control, WM_USER + 0x73, 1, 2),
             (unsigned)SendMessageA(control, WM_USER + 0x7f, 1, 2));
        flush();
        DestroyWindow(control);
        DestroyWindow(edit);
    }
    {
        /* COMCTL32's CreateUpDownControl with an alignment */
        HWND edit = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "", WS_CHILD | WS_VISIBLE, 20, 40, 100, 24, parent, 0,
                                    instance, 0);
        HWND control = CreateUpDownControl(WS_CHILD | WS_VISIBLE | UDS_ALIGNRIGHT | UDS_SETBUDDYINT, 5, 6, 20, 22, parent,
                                           0x3f0, instance, edit, 0x3f, 2, 7);
        RECT e, u;
        char text[32];
        place(parent, edit, &e);
        place(parent, control, &u);
        GetWindowTextA(edit, text, sizeof text);
        addf("updown.create=%d,edit:%d,%d,%d,%d,updown:%d,%d,%d,%d,text:\"%s\",range:%x", control != 0, e.left, e.top,
             e.right, e.bottom, u.left, u.top, u.right, u.bottom, text,
             (unsigned)SendMessageA(control, UDM_GETRANGE, 0, 0));
        flush();
        DestroyWindow(control);
        DestroyWindow(edit);
    }
    DestroyWindow(parent);
    pump(100);
}

/* ---------------------------------------------------------------- boxes */

static volatile LONG watching;
static HWND seen[32];
static int seen_count;
static char child_text[1024];
static BOOL CALLBACK child_found(HWND child, LPARAM unused)
{
    char klass[32], text[300], piece[400];
    (void)unused;
    if (GetParent(child) != (HWND)unused)
        return TRUE;
    GetClassNameA(child, klass, sizeof klass);
    GetWindowTextA(child, text, sizeof text);
    wsprintfA(piece, "|%s:%d:%s", klass, GetDlgCtrlID(child), text);
    if (lstrlenA(child_text) + lstrlenA(piece) < (int)sizeof child_text - 1)
        lstrcatA(child_text, piece);
    return TRUE;
}
static BOOL CALLBACK top_found(HWND hwnd, LPARAM unused)
{
    char klass[32], title[128], text[1500];
    int i;
    (void)unused;
    if (!IsWindowVisible(hwnd) || GetWindowThreadProcessId(hwnd, 0) == GetCurrentThreadId())
        return TRUE;
    GetClassNameA(hwnd, klass, sizeof klass);
    if (lstrcmpA(klass, "#32770"))
        return TRUE;
    for (i = 0; i < seen_count; ++i)
        if (seen[i] == hwnd)
            return TRUE;
    if (seen_count < 32)
        seen[seen_count++] = hwnd;
    Sleep(300);
    GetWindowTextA(hwnd, title, sizeof title);
    child_text[0] = 0;
    EnumChildWindows(hwnd, child_found, (LPARAM)hwnd);
    wsprintfA(text, "box=%s%s\r\n", title, child_text);
    put(text);
    PostMessageA(hwnd, WM_COMMAND, GetDlgItem(hwnd, IDCANCEL) ? IDCANCEL : IDOK, 0);
    return TRUE;
}
static DWORD WINAPI watcher(LPVOID unused)
{
    (void)unused;
    while (watching)
    {
        EnumWindows(top_found, 0);
        Sleep(200);
    }
    return 0;
}
static HANDLE start_watcher(void)
{
    DWORD id;
    watching = 1;
    return CreateThread(0, 0, watcher, 0, 0, &id);
}
static void stop_watcher(HANDLE thread)
{
    watching = 0;
    WaitForSingleObject(thread, 2000);
    CloseHandle(thread);
}

/* ---------------------------------------------------------------- win16 */

static void forward(const char *path)
{
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    static char text[20000];
    DWORD n = 0;
    if (f == INVALID_HANDLE_VALUE)
    {
        addf("win16.file=none:%s", path);
        flush();
        return;
    }
    ReadFile(f, text, sizeof text - 1, &n, 0);
    text[n] = 0;
    CloseHandle(f);
    put(text);
}
static int wait_file(const char *path, DWORD ms)
{
    const DWORD end = GetTickCount() + ms;
    while ((int)(end - GetTickCount()) > 0)
    {
        if (GetFileAttributesA(path) != (DWORD)-1)
            return 1;
        pump(100);
    }
    return 0;
}
static void win16(void)
{
    HANDLE thread;
    DeleteFileA("C:\\GAPS16.END");
    thread = start_watcher();
    addf("win16.start=%d", WinExec("C:\\GAPS16.EXE", SW_SHOWNORMAL) > 31);
    flush();
    addf("win16.end=%d", wait_file("C:\\GAPS16.END", 120000));
    flush();
    stop_watcher(thread);
    forward("C:\\GAPS16.TXT");
}

/* ----------------------------------------------------------------- drop */

static HGLOBAL make_drop(UINT flags, int x, int y, BOOL nc, BOOL wide)
{
    static const char names[] = "C:\\Program Files\\Accessories\\WORDPAD.EXE\0C:\\NO SUCH FILE.TXT\0";
    const unsigned bytes = sizeof names * (wide ? 2 : 1);
    HGLOBAL h = GlobalAlloc(flags, sizeof(DROPFILES) + bytes);
    DROPFILES *d = (DROPFILES *)GlobalLock(h);
    unsigned i;
    d->pFiles = sizeof(DROPFILES);
    d->pt.x = x;
    d->pt.y = y;
    d->fNC = nc;
    d->fWide = wide;
    for (i = 0; i < sizeof names; ++i)
    {
        if (wide)
            ((WCHAR *)(d + 1))[i] = (unsigned char)names[i];
        else
            ((char *)(d + 1))[i] = names[i];
    }
    GlobalUnlock(h);
    return h;
}
static void drop(void)
{
    static const struct
    {
        const char *name;
        UINT flags;
        int x, y;
        BOOL nc, wide, send;
    } cases[] = {
        {"post", GHND | GMEM_DDESHARE, 7, 9, FALSE, FALSE, FALSE},
        {"send", GHND | GMEM_DDESHARE, 11, 12, FALSE, FALSE, TRUE},
        {"wide", GHND | GMEM_DDESHARE, 13, 14, FALSE, TRUE, FALSE},
        {"nc", GHND, -3, 5, TRUE, FALSE, FALSE},
        {"fixed", GPTR, 15, 16, FALSE, FALSE, FALSE},
    };
    HWND target = 0;
    DWORD end;
    unsigned i;
    DeleteFileA("C:\\DROP16.END");
    addf("drop.start=%d", WinExec("C:\\GAPS16.EXE d", SW_SHOWNORMAL) > 31);
    end = GetTickCount() + 30000;
    while (!(target = FindWindowA("Gaps16Drop", 0)) && (int)(end - GetTickCount()) > 0)
        pump(100);
    addf(",window=%d", target != 0);
    flush();
    if (!target)
        return;
    pump(500);
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i)
    {
        HGLOBAL h = make_drop(cases[i].flags, cases[i].x, cases[i].y, cases[i].nc, cases[i].wide);
        LRESULT r;
        if (cases[i].send)
            r = SendMessageA(target, WM_DROPFILES, (WPARAM)h, 0);
        else
            r = PostMessageA(target, WM_DROPFILES, (WPARAM)h, 0);
        pump(1500);
        SetLastError(0);
        {
            /* The calls first: the order of arguments is the compiler's. */
            const unsigned size = GlobalSize(h), flags = GlobalFlags(h), error = GetLastError();
            addf("drop32.%s=%d,size=%u,flags=%x/%u", cases[i].name, (int)r, size, flags, error);
        }
        flush();
    }
    SendMessageA(target, WM_CLOSE, 0, 0);
    addf("drop.end=%d", wait_file("C:\\DROP16.END", 20000));
    flush();
    forward("C:\\DROP16.TXT");
}

/* ----------------------------------------------------------------- gdi32 */

/* GDI32 beside the 16-bit entries: GetOutlineTextMetricsA of Arial at 20
   pixels, the records of a 32-bit metafile with a pen, and SHGetFileInfoA of
   a file that is not there with SHGFI_USEFILEATTRIBUTES. */
static char record_trace[600];
static int CALLBACK record_found(HDC dc, HANDLETABLE *table, METARECORD *record, int objects, LPARAM unused)
{
    char piece[120];
    unsigned i;
    (void)dc; (void)table; (void)unused;
    wsprintfA(piece, " %x:%u:%d:", record->rdFunction, (unsigned)record->rdSize, objects);
    for (i = 0; i < record->rdSize - 3 && i < 8; ++i)
        wsprintfA(piece + lstrlenA(piece), "%04x", record->rdParm[i]);
    if (lstrlenA(record_trace) + lstrlenA(piece) < (int)sizeof record_trace - 1)
        lstrcatA(record_trace, piece);
    return 1;
}
static void gdi32(void)
{
    HDC screen = GetDC(0), dc = CreateCompatibleDC(screen);
    HFONT font = CreateFontA(-20, 0, 0, 0, 400, 0, 0, 0, 0, 0, 0, 0, 0, "Arial"), old = SelectObject(dc, font);
    static unsigned char otm[512];
    UINT size = GetOutlineTextMetricsA(dc, 0, 0), i;
    memset(otm, 0xcc, sizeof otm);
    addf("otm32=%u,%u", size, GetOutlineTextMetricsA(dc, size < sizeof otm ? size : sizeof otm, (OUTLINETEXTMETRICA *)otm));
    flush();
    for (i = 0; i < size && i < sizeof otm; i += 64)
    {
        addf("otm32.%u=", i);
        hex(otm + i, size - i < 64 ? size - i : 64);
        flush();
    }
    SelectObject(dc, old);
    DeleteObject(font);
    DeleteDC(dc);
    ReleaseDC(0, screen);
    {
        HDC meta = CreateMetaFileA(0);
        HPEN pen = CreatePen(PS_SOLID, 1, RGB(255, 0, 0));
        HMETAFILE file;
        SelectObject(meta, pen);
        Rectangle(meta, 1, 2, 30, 40);
        SetTextColor(meta, RGB(0, 0, 255));
        file = CloseMetaFile(meta);
        DeleteObject(pen);
        record_trace[0] = 0;
        screen = GetDC(0);
        addf("meta32=%d", EnumMetaFile(screen, file, record_found, 0));
        addf(":%s", record_trace);
        ReleaseDC(0, screen);
        DeleteMetaFile(file);
        flush();
    }
    {
        SHFILEINFOA info;
        DWORD answer;
        memset(&info, 0, sizeof info);
        answer = (DWORD)SHGetFileInfoA("C:\\NOFILE.XYZ", FILE_ATTRIBUTE_NORMAL, &info, sizeof info,
                                       SHGFI_USEFILEATTRIBUTES | SHGFI_TYPENAME);
        addf("shgfi32.usefile=%x,type=%s", (unsigned)answer, info.szTypeName);
        flush();
    }
}

/* ------------------------------------------------------------- format32 */

static void format32(void)
{
    HANDLE thread = start_watcher();
    HMODULE shell = LoadLibraryA("SHELL32.DLL");
    typedef DWORD(WINAPI * Format)(HWND, UINT, UINT, UINT);
    Format f = (Format)GetProcAddress(shell, "SHFormatDrive");
    if (f)
        addf("format32 2=%x", (unsigned)f(0, 2, 0xffff, 0));
    else
        addf("format32=none");
    flush();
    stop_watcher(thread);
}

void WINAPI mainCRTStartup(void)
{
    instance = GetModuleHandleA(0);
    InitializeCriticalSection(&lock);
    out = CreateFileA("C:\\GAPS32.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (GetFileAttributesA("C:\\GAPS16.NOWAIT") == (DWORD)-1)
    {
        /* The shell starts the program early. */
        const DWORD end = GetTickCount() + 60000;
        while (!FindWindowA("Shell_TrayWnd", 0) && (int)(end - GetTickCount()) > 0)
            pump(200);
        pump(5000);
    }
    sig();
    updown();
    win16();
    drop();
    gdi32();
    format32();
    put("DONE32\r\n");
    CloseHandle(out);
    if (GetFileAttributesA("C:\\MEAS\\HOOKTYPE.EXE") != (DWORD)-1)
    {
        STARTUPINFOA si;
        PROCESS_INFORMATION pi;
        if (serial != INVALID_HANDLE_VALUE)
            CloseHandle(serial);
        memset(&si, 0, sizeof si);
        si.cb = sizeof si;
        if (CreateProcessA("C:\\MEAS\\HOOKTYPE.EXE", 0, 0, 0, FALSE, 0, 0, "C:\\MEAS", &si, &pi))
        {
            CloseHandle(pi.hThread);
            CloseHandle(pi.hProcess);
        }
        ExitProcess(0);
    }
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
        CloseHandle(serial);
    }
    ExitProcess(0);
}
