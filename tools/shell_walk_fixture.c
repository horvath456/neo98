/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * What going through Explorer's drag and drop, the clipboard of files and
 * Dr. Watson left to measure: one program for one boot of the real Windows
 * 98 SE under QEMU and the same program in Neo98
 * (tools/test_shell_walk_host.py).
 *
 * lock       LockWindowUpdate of a window, then what a DC of it draws and
 *            reads: GetDC, GetDCEx with DCX_LOCKWINDOWUPDATE (COMCTL32's
 *            drag image asks so), the screen DC; COMCTL32's drag image
 *            itself (ImageList_BeginDrag, DragEnter, DragMove, DragLeave)
 *            over the locked window; the pixels after the lock goes.
 * paste      WM_PASTE and Ctrl+V into an edit when the clipboard holds files
 *            (CF_HDROP) and no text, and when it holds an empty text.
 * drop       WM_DROPFILES posted and sent to a window of this process and to
 *            one of another process (a second copy of this program): the
 *            handle the window gets, what DragQueryFile reads, what is left
 *            of the sender's handle.
 * access     the accessibility features turned on through SystemParametersInfo
 *            with their status indicator: whether ACCSTAT.EXE starts; the
 *            flash SoundSentry gives a window for MessageBeep.
 * events     the WinEvents USER raises by itself, heard by an out-of-context
 *            hook (Magnifier follows the pointer, the focus and the caret
 *            so): the pointer moved, a window shown, focused, its caret
 *            created and moved, the foreground changed.
 * start      the Start menu opened with Ctrl+Esc: its items (a picture,
 *            C:\MEAS\START.BMP).
 * desk       Active Desktop turned on through IActiveDesktop: the desktop's
 *            windows and its list view's colours, styles and region.
 * vxd        Dr. Watson's VxD: written from DRWATSON.EXE's resource, opened,
 *            registered with this program's window as DRWATSON.EXE does;
 *            the record it posts for a fault of a child process (the
 *            registers the child set), the answers of its other controls.
 * watson     DRWATSON.EXE itself started, a child faulting: the windows it
 *            shows, the log it writes (C:\WINDOWS\DRWATSON), a picture.
 *
 * Every line goes into C:\MEAS\SHWALK.TXT and to COM1, the last
 * "MEASURE_DONE".
 */
#include <windows.h>
#include <commctrl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <tlhelp32.h>

#ifndef DCX_USESTYLE
#define DCX_USESTYLE 0x00010000
#endif

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}
void *memcpy(void *d, const void *s, unsigned n)
{
    unsigned char *q = d;
    const unsigned char *r = s;
    while (n--)
        *q++ = *r++;
    return d;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void put(const char *s)
{
    DWORD n;
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, s, lstrlenA(s), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, s, lstrlenA(s), &n, 0);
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

static HINSTANCE instance;

static void pump(DWORD ms)
{
    DWORD end = GetTickCount() + ms;
    MSG m;
    do
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        Sleep(10);
    } while ((int)(end - GetTickCount()) > 0);
}

static LRESULT CALLBACK plain_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_ERASEBKGND)
    {
        RECT r;
        GetClientRect(h, &r);
        FillRect((HDC)w, &r, GetStockObject(WHITE_BRUSH));
        return 1;
    }
    return DefWindowProcA(h, m, w, l);
}

/* ---- lock ---- */

static COLORREF pixel(HDC dc, int x, int y) { return GetPixel(dc, x, y); }

static void locks(void)
{
    HWND w = CreateWindowExA(WS_EX_TOPMOST, "ShWalkPlain", "lock", WS_POPUP | WS_VISIBLE | WS_CLIPCHILDREN, 100, 100,
                             200, 150, 0, 0, instance, 0);
    HDC dc, lock_dc, screen;
    RECT r, box;
    HBRUSH red = CreateSolidBrush(RGB(255, 0, 0)), blue = CreateSolidBrush(RGB(0, 0, 255));
    HIMAGELIST list;
    HBITMAP bits;
    HDC memory;
    int kind;
    HWND child = CreateWindowExA(0, "ShWalkPlain", "", WS_CHILD | WS_VISIBLE, 40, 30, 120, 100, w, 0, instance, 0);
    UpdateWindow(w);
    pump(300);

    /* Which DCs of a WS_CLIPCHILDREN window clip its child. */
    {
        static const struct
        {
            const char *name;
            DWORD flags;
        } cases[] = {{"cache", DCX_CACHE},
                     {"window", DCX_WINDOW | DCX_CACHE},
                     {"usestyle", DCX_CACHE | DCX_USESTYLE},
                     {"window_usestyle", DCX_WINDOW | DCX_CACHE | DCX_USESTYLE},
                     {"clipchildren", DCX_CACHE | DCX_CLIPCHILDREN}};
        int i;
        for (i = 0; i < 5; ++i)
        {
            dc = GetDCEx(w, 0, cases[i].flags);
            kind = GetClipBox(dc, &box);
            addf("lock.clip_%s=%d,%d,%d,%d,%d;child:%08x", cases[i].name, kind, box.left, box.top, box.right,
                 box.bottom, (unsigned)pixel(dc, 60, 50));
            ReleaseDC(w, dc);
            flush();
        }
        dc = GetDC(w);
        kind = GetClipBox(dc, &box);
        addf("lock.clip_getdc=%d,%d,%d,%d,%d", kind, box.left, box.top, box.right, box.bottom);
        ReleaseDC(w, dc);
        dc = GetWindowDC(w);
        kind = GetClipBox(dc, &box);
        addf(";getwindowdc=%d,%d,%d,%d,%d", kind, box.left, box.top, box.right, box.bottom);
        ReleaseDC(w, dc);
        flush();
    }

    addf("lock.lock=%d", LockWindowUpdate(w));
    flush();
    dc = GetDC(w);
    kind = GetClipBox(dc, &box);
    SetRect(&r, 0, 0, 10, 10);
    FillRect(dc, &r, blue);
    addf("lock.getdc=clip:%d,%d,%d,%d,%d;pixel:%08x", kind, box.left, box.top, box.right, box.bottom,
         (unsigned)pixel(dc, 5, 5));
    ReleaseDC(w, dc);
    flush();
    lock_dc = GetDCEx(w, 0, DCX_WINDOW | DCX_CACHE | DCX_LOCKWINDOWUPDATE);
    kind = GetClipBox(lock_dc, &box);
    SetRect(&r, 10, 10, 20, 20);
    FillRect(lock_dc, &r, red);
    addf("lock.lockdc=%d,clip:%d,%d,%d,%d,%d;pixel:%08x,%08x", lock_dc != 0, kind, box.left, box.top, box.right,
         box.bottom, (unsigned)pixel(lock_dc, 15, 15), (unsigned)pixel(lock_dc, 5, 5));
    ReleaseDC(w, lock_dc);
    flush();
    screen = GetDC(0);
    addf("lock.screen=%08x,%08x", (unsigned)pixel(screen, 115, 115), (unsigned)pixel(screen, 105, 105));
    ReleaseDC(0, screen);
    flush();

    /* COMCTL32's drag image: a green square of 16 pixels. */
    list = ImageList_Create(16, 16, ILC_COLOR, 1, 1);
    screen = GetDC(0);
    memory = CreateCompatibleDC(screen);
    bits = CreateCompatibleBitmap(screen, 16, 16);
    ReleaseDC(0, screen);
    SelectObject(memory, bits);
    SetRect(&r, 0, 0, 16, 16);
    {
        HBRUSH green = CreateSolidBrush(RGB(0, 255, 0));
        FillRect(memory, &r, green);
        DeleteObject(green);
    }
    DeleteDC(memory);
    addf("lock.image=%d", ImageList_Add(list, bits, 0));
    DeleteObject(bits);
    addf(",begin:%d", ImageList_BeginDrag(list, 0, 0, 0));
    addf(",enter:%d", ImageList_DragEnter(w, 50, 50));
    pump(100);
    lock_dc = GetDCEx(w, 0, DCX_WINDOW | DCX_CACHE | DCX_LOCKWINDOWUPDATE);
    addf(";at50:%08x,%08x", (unsigned)pixel(lock_dc, 55, 55), (unsigned)pixel(lock_dc, 85, 65));
    ReleaseDC(w, lock_dc);
    addf(",move:%d", ImageList_DragMove(80, 60));
    pump(100);
    lock_dc = GetDCEx(w, 0, DCX_WINDOW | DCX_CACHE | DCX_LOCKWINDOWUPDATE);
    addf(";at80:%08x,%08x", (unsigned)pixel(lock_dc, 55, 55), (unsigned)pixel(lock_dc, 85, 65));
    ReleaseDC(w, lock_dc);
    screen = GetDC(0);
    addf(";screen:%08x", (unsigned)pixel(screen, 185, 165));
    ReleaseDC(0, screen);
    addf(",leave:%d", ImageList_DragLeave(w));
    ImageList_EndDrag();
    lock_dc = GetDCEx(w, 0, DCX_WINDOW | DCX_CACHE | DCX_LOCKWINDOWUPDATE);
    addf(";after:%08x", (unsigned)pixel(lock_dc, 85, 65));
    ReleaseDC(w, lock_dc);
    ImageList_Destroy(list);
    flush();

    addf("lock.unlock=%d", LockWindowUpdate(0));
    pump(300);
    screen = GetDC(0);
    addf(",screen:%08x,%08x,%08x", (unsigned)pixel(screen, 115, 115), (unsigned)pixel(screen, 105, 105),
         (unsigned)pixel(screen, 185, 165));
    ReleaseDC(0, screen);
    flush();
    DeleteObject(red);
    DeleteObject(blue);
    DestroyWindow(w);
}

/* ---- paste ---- */

static HGLOBAL make_drop(const char *name)
{
    int bytes = lstrlenA(name) + 2;
    HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE | GMEM_ZEROINIT, sizeof(DROPFILES) + bytes);
    DROPFILES *d = (DROPFILES *)GlobalLock(h);
    d->pFiles = sizeof(DROPFILES);
    d->pt.x = 7;
    d->pt.y = 9;
    lstrcpyA((char *)(d + 1), name);
    GlobalUnlock(h);
    return h;
}

static void paste_case(HWND edit, const char *name, UINT format, const char *text, int how)
{
    char got[64];
    SetWindowTextA(edit, "hello");
    SendMessageA(edit, EM_SETSEL, 1, 3);
    OpenClipboard(edit);
    EmptyClipboard();
    if (format == CF_HDROP)
        SetClipboardData(CF_HDROP, make_drop("C:\\WINDOWS\\WIN.INI"));
    else if (format == CF_TEXT)
    {
        HGLOBAL h = GlobalAlloc(GMEM_MOVEABLE | GMEM_DDESHARE, lstrlenA(text) + 1);
        lstrcpyA(GlobalLock(h), text);
        GlobalUnlock(h);
        SetClipboardData(CF_TEXT, h);
    }
    CloseClipboard();
    if (how)
        SendMessageA(edit, WM_CHAR, 0x16, 0x2f0001);
    else
        SendMessageA(edit, WM_PASTE, 0, 0);
    GetWindowTextA(edit, got, sizeof got);
    {
        DWORD start = 0, end = 0;
        SendMessageA(edit, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
        addf("paste.%s=%s,sel:%u,%u,text:%d", name, got, (unsigned)start, (unsigned)end,
             IsClipboardFormatAvailable(CF_TEXT));
    }
    flush();
}

static void pastes(void)
{
    HWND edit = CreateWindowExA(0, "EDIT", "", WS_POPUP | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 100, 300, 200, 24,
                                0, 0, instance, 0);
    HWND multi = CreateWindowExA(0, "EDIT", "", WS_POPUP | WS_VISIBLE | WS_BORDER | ES_MULTILINE, 100, 340, 200, 60, 0,
                                 0, instance, 0);
    pump(100);
    paste_case(edit, "files", CF_HDROP, 0, 0);
    paste_case(edit, "files_ctrlv", CF_HDROP, 0, 1);
    paste_case(edit, "empty", CF_TEXT, "", 0);
    paste_case(edit, "text", CF_TEXT, "XY", 0);
    paste_case(edit, "nothing", 0, 0, 0);
    paste_case(multi, "multi_files", CF_HDROP, 0, 0);
    paste_case(multi, "multi_empty", CF_TEXT, "", 0);
    DestroyWindow(edit);
    DestroyWindow(multi);
}

/* ---- drop ---- */

static HGLOBAL posted_drop;
static char drop_text[512];
static int drops_seen;

static void describe_drop(char *text, HDROP h, HGLOBAL posted)
{
    char name[MAX_PATH];
    POINT pt;
    UINT count = DragQueryFileA(h, 0xffffffff, 0, 0);
    BOOL client = DragQueryPoint(h, &pt);
    name[0] = 0;
    if (count)
        DragQueryFileA(h, 0, name, sizeof name);
    wsprintfA(text, "same:%d,size:%u,count:%u,name:%s,point:%d,%d,%d", h == (HDROP)posted,
              (unsigned)GlobalSize((HGLOBAL)h), count, name, (int)pt.x, (int)pt.y, client);
}

static LRESULT CALLBACK drop_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_DROPFILES)
    {
        describe_drop(drop_text, (HDROP)w, posted_drop);
        ++drops_seen;
        DragFinish((HDROP)w);
        return 7;
    }
    return DefWindowProcA(h, m, w, l);
}

/* The other process: a window that takes drops and writes what it read. */
static void drop_target(void)
{
    HWND w = CreateWindowExA(0, "ShWalkDrop", "shwalk drop target", WS_POPUP | WS_VISIBLE, 400, 100, 100, 100, 0, 0,
                             instance, 0);
    HANDLE file = CreateFileA("C:\\MEAS\\SHDROP.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    DWORD end = GetTickCount() + 60000, n;
    MSG m;
    DragAcceptFiles(w, TRUE);
    while ((int)(end - GetTickCount()) > 0 && GetMessageA(&m, 0, 0, 0))
    {
        if (m.message != WM_USER + 5)
            DispatchMessageA(&m);
        if (drops_seen)
        {
            lstrcatA(drop_text, "\r\n");
            WriteFile(file, drop_text, lstrlenA(drop_text), &n, 0);
            drops_seen = 0;
        }
        if (m.message == WM_USER + 5)
            break;
    }
    CloseHandle(file);
    DestroyWindow(w);
}

static void drops(void)
{
    char path[MAX_PATH], command[MAX_PATH + 8];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    HWND own = CreateWindowExA(0, "ShWalkDrop", "own", WS_POPUP | WS_VISIBLE, 100, 450, 50, 50, 0, 0, instance, 0);
    HWND other = 0;
    DWORD end;
    LRESULT r;
    pump(100);

    posted_drop = make_drop("C:\\WINDOWS\\WIN.INI");
    drops_seen = 0;
    addf("drop.own_post=%d", PostMessageA(own, WM_DROPFILES, (WPARAM)posted_drop, 0));
    pump(200);
    addf(",seen:%d,%s", drops_seen, drop_text);
    flush();
    posted_drop = make_drop("C:\\WINDOWS\\WIN.INI");
    drops_seen = 0;
    r = SendMessageA(own, WM_DROPFILES, (WPARAM)posted_drop, 0);
    addf("drop.own_send=%d,seen:%d,%s", (int)r, drops_seen, drop_text);
    flush();

    GetModuleFileNameA(0, path, sizeof path);
    wsprintfA(command, "\"%s\" -droptarget", path);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &si, &pi))
    {
        end = GetTickCount() + 20000;
        while (!(other = FindWindowA("ShWalkDrop", "shwalk drop target")) && (int)(end - GetTickCount()) > 0)
            pump(50);
        pump(300);
        posted_drop = make_drop("C:\\WINDOWS\\WIN.INI");
        addf("drop.other_post=%d", PostMessageA(other, WM_DROPFILES, (WPARAM)posted_drop, 0));
        pump(300);
        addf(",after:size:%u,flags:%x", (unsigned)GlobalSize(posted_drop), (unsigned)GlobalFlags(posted_drop));
        flush();
        posted_drop = make_drop("C:\\WINDOWS\\SYSTEM.INI");
        r = SendMessageA(other, WM_DROPFILES, (WPARAM)posted_drop, 0);
        addf("drop.other_send=%d,after:size:%u,flags:%x", (int)r, (unsigned)GlobalSize(posted_drop),
             (unsigned)GlobalFlags(posted_drop));
        flush();
        pump(300);
        PostMessageA(other, WM_USER + 5, 0, 0);
        WaitForSingleObject(pi.hProcess, 10000);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        {
            HANDLE file = CreateFileA("C:\\MEAS\\SHDROP.TXT", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0,
                                      OPEN_EXISTING, 0, 0);
            char text[1024];
            DWORD n = 0;
            if (file != INVALID_HANDLE_VALUE)
            {
                ReadFile(file, text, sizeof text - 1, &n, 0);
                CloseHandle(file);
            }
            text[n] = 0;
            {
                char *p = text, *start = text;
                for (; *p; ++p)
                    if (*p == '\r' || *p == '\n')
                    {
                        *p = 0;
                        if (*start)
                        {
                            addf("drop.other_seen=%s", start);
                            flush();
                        }
                        start = p + 1;
                    }
            }
        }
    }
    else
    {
        addf("drop.other=no process");
        flush();
    }
    DestroyWindow(own);
}


/* ---- accessibility ---- */

static int accstat_running(void)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 e;
    int found = 0;
    e.dwSize = sizeof e;
    if (snap == INVALID_HANDLE_VALUE)
        return -1;
    if (Process32First(snap, &e))
        do
        {
            const char *name = e.szExeFile, *p;
            for (p = name; *p; ++p)
                if (*p == '\\')
                    name = p + 1;
            if (!lstrcmpiA(name, "ACCSTAT.EXE"))
                found = 1;
        } while (Process32Next(snap, &e));
    CloseHandle(snap);
    return found;
}

static HWND flash_window;
static volatile LONG flash_run, flash_changes, flash_samples;
static DWORD WINAPI flash_sampler(LPVOID unused)
{
    HDC screen = GetDC(0);
    RECT r;
    COLORREF first, last;
    (void)unused;
    GetWindowRect(flash_window, &r);
    first = last = GetPixel(screen, (r.left + r.right) / 2, r.top + 40);
    while (flash_run)
    {
        COLORREF now = GetPixel(screen, (r.left + r.right) / 2, r.top + 40);
        if (now != last)
            ++flash_changes;
        last = now;
        ++flash_samples;
        Sleep(5);
    }
    (void)first;
    ReleaseDC(0, screen);
    return 0;
}

static void accesses(void)
{
    STICKYKEYS sticky, sticky_old;
    MOUSEKEYS mouse, mouse_old;
    FILTERKEYS filter, filter_old;
    SOUNDSENTRY sentry, sentry_old;
    DWORD end;
    int i;
    addf("access.before=%d", accstat_running());
    flush();
    sticky.cbSize = sizeof sticky;
    SystemParametersInfoA(SPI_GETSTICKYKEYS, sizeof sticky, &sticky, 0);
    sticky_old = sticky;
    sticky.dwFlags |= SKF_STICKYKEYSON | SKF_INDICATOR;
    addf("access.sticky=%d,flags:%x", SystemParametersInfoA(SPI_SETSTICKYKEYS, sizeof sticky, &sticky, 0),
         (unsigned)sticky_old.dwFlags);
    for (end = GetTickCount() + 4000, i = 0; (int)(end - GetTickCount()) > 0 && !(i = accstat_running());)
        pump(100);
    addf(",accstat:%d", i);
    SystemParametersInfoA(SPI_SETSTICKYKEYS, sizeof sticky_old, &sticky_old, 0);
    pump(3000);
    addf(",after_off:%d", accstat_running());
    flush();
    mouse.cbSize = sizeof mouse;
    SystemParametersInfoA(SPI_GETMOUSEKEYS, sizeof mouse, &mouse, 0);
    mouse_old = mouse;
    mouse.dwFlags |= MKF_MOUSEKEYSON | MKF_INDICATOR;
    addf("access.mouse=%d,flags:%x", SystemParametersInfoA(SPI_SETMOUSEKEYS, sizeof mouse, &mouse, 0),
         (unsigned)mouse_old.dwFlags);
    for (end = GetTickCount() + 4000, i = 0; (int)(end - GetTickCount()) > 0 && !(i = accstat_running());)
        pump(100);
    addf(",accstat:%d", i);
    mouse.dwFlags &= ~MKF_INDICATOR;
    SystemParametersInfoA(SPI_SETMOUSEKEYS, sizeof mouse, &mouse, 0);
    pump(3000);
    addf(",no_indicator:%d", accstat_running());
    SystemParametersInfoA(SPI_SETMOUSEKEYS, sizeof mouse_old, &mouse_old, 0);
    pump(3000);
    addf(",after_off:%d", accstat_running());
    flush();
    filter.cbSize = sizeof filter;
    SystemParametersInfoA(SPI_GETFILTERKEYS, sizeof filter, &filter, 0);
    filter_old = filter;
    filter.dwFlags |= FKF_FILTERKEYSON | FKF_INDICATOR;
    addf("access.filter=%d,flags:%x", SystemParametersInfoA(SPI_SETFILTERKEYS, sizeof filter, &filter, 0),
         (unsigned)filter_old.dwFlags);
    for (end = GetTickCount() + 4000, i = 0; (int)(end - GetTickCount()) > 0 && !(i = accstat_running());)
        pump(100);
    addf(",accstat:%d", i);
    SystemParametersInfoA(SPI_SETFILTERKEYS, sizeof filter_old, &filter_old, 0);
    pump(3000);
    addf(",after_off:%d", accstat_running());
    flush();

    /* SoundSentry: the window effect for 400 ms, then MessageBeep. */
    flash_window = CreateWindowExA(WS_EX_TOPMOST, "ShWalkPlain", "sentry", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 300, 200,
                                   200, 150, 0, 0, instance, 0);
    SetForegroundWindow(flash_window);
    UpdateWindow(flash_window);
    pump(300);
    sentry.cbSize = sizeof sentry;
    SystemParametersInfoA(SPI_GETSOUNDSENTRY, sizeof sentry, &sentry, 0);
    sentry_old = sentry;
    addf("access.sentry_old=flags:%x,effect:%u,ms:%u", (unsigned)sentry.dwFlags, (unsigned)sentry.iWindowsEffect,
         (unsigned)sentry.iWindowsEffectMSec);
    flush();
    sentry.dwFlags |= SSF_SOUNDSENTRYON;
    sentry.iWindowsEffect = SSWF_WINDOW;
    sentry.iWindowsEffectMSec = 400;
    addf("access.sentry=%d", SystemParametersInfoA(SPI_SETSOUNDSENTRY, sizeof sentry, &sentry, 0));
    {
        static const UINT beeps[] = {MB_OK, MB_ICONASTERISK, 0xffffffff};
        int k;
        for (k = 0; k < 3; ++k)
        {
            HANDLE thread;
            DWORD id, took;
            flash_changes = flash_samples = 0;
            flash_run = 1;
            thread = CreateThread(0, 0, flash_sampler, 0, 0, &id);
            pump(100);
            took = GetTickCount();
            MessageBeep(beeps[k]);
            took = GetTickCount() - took;
            pump(1200);
            flash_run = 0;
            WaitForSingleObject(thread, 2000);
            CloseHandle(thread);
            addf(";beep%x:changes:%d,took:%s", beeps[k], (int)flash_changes, took >= 300 ? "long" : "short");
        }
    }
    SystemParametersInfoA(SPI_SETSOUNDSENTRY, sizeof sentry_old, &sentry_old, 0);
    flush();
    DestroyWindow(flash_window);
}


/* ---- pictures of the screen ---- */

static void shot(const char *path)
{
    HDC screen = GetDC(0), memory = CreateCompatibleDC(screen);
    int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    BITMAPINFOHEADER bi;
    BITMAPFILEHEADER fh;
    HBITMAP bitmap = CreateCompatibleBitmap(screen, w, h);
    DWORD size = ((w * 3 + 3) & ~3) * h, n;
    void *bits = VirtualAlloc(0, size, MEM_COMMIT, PAGE_READWRITE);
    HANDLE file;
    SelectObject(memory, bitmap);
    BitBlt(memory, 0, 0, w, h, screen, 0, 0, SRCCOPY);
    memset(&bi, 0, sizeof bi);
    bi.biSize = sizeof bi;
    bi.biWidth = w;
    bi.biHeight = h;
    bi.biPlanes = 1;
    bi.biBitCount = 24;
    GetDIBits(memory, bitmap, 0, h, bits, (BITMAPINFO *)&bi, DIB_RGB_COLORS);
    memset(&fh, 0, sizeof fh);
    fh.bfType = 0x4d42;
    fh.bfOffBits = sizeof fh + sizeof bi;
    fh.bfSize = fh.bfOffBits + size;
    file = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(file, &fh, sizeof fh, &n, 0);
    WriteFile(file, &bi, sizeof bi, &n, 0);
    WriteFile(file, bits, size, &n, 0);
    CloseHandle(file);
    VirtualFree(bits, 0, MEM_RELEASE);
    DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(0, screen);
}

static void key(BYTE vk, int up) { keybd_event(vk, (BYTE)MapVirtualKeyA(vk, 0), up ? KEYEVENTF_KEYUP : 0, 0); }

/* ---- WinEvents ---- */

typedef HANDLE(WINAPI *SetHook)(DWORD, DWORD, HMODULE, void *, DWORD, DWORD, DWORD);
typedef BOOL(WINAPI *Unhook)(HANDLE);
static HWND event_window, event_edit;
static char event_text[1500];
static int event_count;
static void CALLBACK event_proc(HANDLE hook, DWORD event, HWND hwnd, LONG object, LONG child, DWORD thread, DWORD time)
{
    char piece[64];
    const char *who = !hwnd ? "0" : hwnd == event_window ? "W" : hwnd == event_edit ? "E" : "x";
    (void)hook;
    (void)thread;
    (void)time;
    if (event_count++ > 60)
        return;
    wsprintfA(piece, " %x/%s/%d/%d", (unsigned)event, who, (int)object, (int)child);
    if (lstrlenA(event_text) + lstrlenA(piece) < (int)sizeof event_text - 1)
        lstrcatA(event_text, piece);
}
static void event_flush(const char *name)
{
    pump(300);
    addf("events.%s=%d:%s", name, event_count, event_text);
    flush();
    event_text[0] = 0;
    event_count = 0;
}

static void events(void)
{
    HMODULE user = GetModuleHandleA("USER32");
    SetHook set = (SetHook)GetProcAddress(user, "SetWinEventHook");
    Unhook unhook = (Unhook)GetProcAddress(user, "UnhookWinEvent");
    HANDLE hook;
    if (!set)
    {
        addf("events=none");
        flush();
        return;
    }
    SetCursorPos(600, 500);
    pump(200);
    hook = set(1, 0x7fffffff, 0, (void *)event_proc, 0, 0, 0);
    addf("events.hook=%d", hook != 0);
    flush();
    pump(200);
    event_text[0] = 0;
    event_count = 0;
    SetCursorPos(610, 505);
    event_flush("cursor");
    mouse_event(MOUSEEVENTF_MOVE, 5, 5, 0, 0);
    event_flush("mouse_event");
    event_window = CreateWindowExA(0, "ShWalkPlain", "events", WS_OVERLAPPEDWINDOW, 100, 100, 300, 200, 0, 0, instance, 0);
    event_flush("create");
    event_edit = CreateWindowExA(0, "EDIT", "abc", WS_CHILD | WS_VISIBLE | WS_BORDER, 10, 10, 200, 24, event_window, 0,
                                 instance, 0);
    event_flush("create_child");
    ShowWindow(event_window, SW_SHOW);
    event_flush("show");
    SetForegroundWindow(event_window);
    event_flush("foreground");
    SetFocus(event_edit);
    event_flush("focus");
    SendMessageA(event_edit, EM_SETSEL, 1, 1);
    event_flush("caret_move");
    SendMessageA(event_edit, WM_CHAR, 'x', 1);
    event_flush("typed");
    SetFocus(event_window);
    event_flush("focus_parent");
    CreateCaret(event_window, 0, 2, 16);
    event_flush("caret_create");
    ShowCaret(event_window);
    event_flush("caret_show");
    SetCaretPos(40, 50);
    event_flush("caret_pos");
    DestroyCaret();
    event_flush("caret_destroy");
    MoveWindow(event_window, 120, 110, 300, 200, TRUE);
    event_flush("move");
    SetWindowTextA(event_window, "events 2");
    event_flush("text");
    ShowWindow(event_window, SW_HIDE);
    event_flush("hide");
    DestroyWindow(event_window);
    event_flush("destroy");
    unhook(hook);
    event_window = event_edit = 0;
}

/* ---- the Start menu ---- */

static void starts(void)
{
    {
        HWND w = CreateWindowExA(0, "ShWalkPlain", "region", WS_POPUP, 0, 0, 100, 100, 0, 0, instance, 0);
        HRGN a = CreateRectRgn(0, 0, 10, 10), b = CreateRectRgn(20, 20, 30, 30), got = CreateRectRgn(0, 0, 0, 0);
        RECT box;
        int kind;
        CombineRgn(a, a, b, RGN_OR);
        SetWindowRgn(w, a, FALSE);
        kind = GetWindowRgn(w, got);
        GetRgnBox(got, &box);
        addf("start.network=%d,%d;region:%d,%d,%d,%d,%d", GetSystemMetrics(SM_NETWORK), GetSystemMetrics(SM_SLOWMACHINE),
             kind, (int)box.left, (int)box.top, (int)box.right, (int)box.bottom);
        flush();
        DeleteObject(b);
        DeleteObject(got);
        DestroyWindow(w);
    }
    HWND tray = FindWindowA("Shell_TrayWnd", 0), menu;
    char text[64];
    SetForegroundWindow(tray);
    pump(300);
    key(VK_CONTROL, 0);
    key(VK_ESCAPE, 0);
    key(VK_ESCAPE, 1);
    key(VK_CONTROL, 1);
    pump(1500);
    menu = FindWindowA("BaseBar", 0);
    text[0] = 0;
    addf("start.menu=%d,visible:%d", menu != 0, menu ? IsWindowVisible(menu) : 0);
    {
        RECT r;
        if (menu && GetWindowRect(menu, &r))
            addf(",rect:%d,%d,%d,%d", (int)r.left, (int)r.top, (int)r.right, (int)r.bottom);
    }
    flush();
    shot("C:\\MEAS\\START.BMP");
    key(VK_ESCAPE, 0);
    key(VK_ESCAPE, 1);
    pump(500);
    key(VK_ESCAPE, 0);
    key(VK_ESCAPE, 1);
    pump(500);
}

/* ---- Active Desktop ---- */

static const GUID clsid_active_desktop = {0x75048700, 0xef1f, 0x11d0, {0x98, 0x88, 0x00, 0x60, 0x97, 0xde, 0xac, 0xf9}};
static const GUID iid_active_desktop = {0xf490eb00, 0x1240, 0x11d1, {0x98, 0x88, 0x00, 0x60, 0x97, 0xde, 0xac, 0xf9}};
typedef struct
{
    DWORD size;
    BOOL components, active;
} Options;
typedef HRESULT(WINAPI *Create)(REFCLSID, LPUNKNOWN, DWORD, REFIID, void **);
typedef HRESULT(WINAPI *Init)(void *);

static void desk_tree(const char *name)
{
    HWND progman = FindWindowA("Progman", 0), view = progman ? GetWindow(progman, GW_CHILD) : 0, child;
    addf("desk.%s=", name);
    for (child = view ? GetWindow(view, GW_CHILD) : 0; child; child = GetWindow(child, GW_HWNDNEXT))
    {
        char klass[64];
        GetClassNameA(child, klass, sizeof klass);
        addf("%s:%d;", klass, IsWindowVisible(child));
        if (!lstrcmpA(klass, "SysListView32"))
        {
            HRGN region = CreateRectRgn(0, 0, 0, 0);
            int kind = GetWindowRgn(child, region);
            DeleteObject(region);
            addf("bk:%08x,textbk:%08x,text:%08x,ex:%08x,style:%08x,region:%d;", (unsigned)SendMessageA(child, 0x1000, 0, 0),
                 (unsigned)SendMessageA(child, 0x1025, 0, 0), (unsigned)SendMessageA(child, 0x1023, 0, 0),
                 (unsigned)SendMessageA(child, 0x1037, 0, 0), (unsigned)GetWindowLongA(child, GWL_STYLE), kind);
        }
    }
    flush();
}

static void desks(void)
{
    HMODULE ole = LoadLibraryA("OLE32.DLL");
    Init init = (Init)GetProcAddress(ole, "CoInitialize");
    Create create = (Create)GetProcAddress(ole, "CoCreateInstance");
    void **desktop = 0;
    HRESULT hr;
    Options options, old;
    init(0);
    desk_tree("before");
    hr = create(&clsid_active_desktop, 0, 1, &iid_active_desktop, (void **)&desktop);
    addf("desk.create=%08x", (unsigned)hr);
    if (hr == 0 && desktop)
    {
        void **v = *(void ***)desktop;
        typedef HRESULT(WINAPI * Apply)(void *, DWORD);
        typedef HRESULT(WINAPI * GetOptions)(void *, Options *, DWORD);
        typedef HRESULT(WINAPI * SetOptions)(void *, const Options *, DWORD);
        old.size = sizeof old;
        hr = ((GetOptions)v[10])(desktop, &old, 0);
        addf(",get:%08x,components:%d,active:%d", (unsigned)hr, old.components, old.active);
        options = old;
        options.active = TRUE;
        hr = ((SetOptions)v[11])(desktop, &options, 0);
        addf(",set:%08x", (unsigned)hr);
        hr = ((Apply)v[3])(desktop, 7);
        addf(",apply:%08x", (unsigned)hr);
        flush();
        pump(8000);
        desk_tree("on");
        shot("C:\\MEAS\\DESK.BMP");
        hr = ((SetOptions)v[11])(desktop, &old, 0);
        hr = ((Apply)v[3])(desktop, 7);
        addf("desk.off=%08x", (unsigned)hr);
        flush();
        pump(5000);
        desk_tree("after");
        ((ULONG(WINAPI *)(void *))v[2])(desktop);
    }
    else
        flush();
}

/* ---- Dr. Watson's VxD ---- */

static FARPROC kernel32_ordinal(int ordinal)
{
    BYTE *base = (BYTE *)GetModuleHandleA("KERNEL32");
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_EXPORT_DIRECTORY *e =
        (IMAGE_EXPORT_DIRECTORY *)(base + nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXPORT].VirtualAddress);
    DWORD *functions = (DWORD *)(base + e->AddressOfFunctions);
    return (FARPROC)(base + functions[ordinal - e->Base]);
}

static DWORD *fault_record;
static int faults_seen;
static LRESULT CALLBACK watch_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_USER + 1)
    {
        fault_record = (DWORD *)l;
        ++faults_seen;
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static void fault_child(void)
{
    /* Known registers, then a write into reserved memory (the DOS area at
       address 10h is writable on Windows 9x). */
    static void *target;
    target = VirtualAlloc(0, 0x10000, MEM_RESERVE, PAGE_NOACCESS);
    __asm__ volatile("mov %0, %%edi\n\t"
                     "mov $0x11111111, %%eax\n\t"
                     "mov $0x22222222, %%ebx\n\t"
                     "mov $0x33333333, %%ecx\n\t"
                     "mov $0x44444444, %%edx\n\t"
                     "mov $0x55555555, %%esi\n\t"
                     "movl %%eax, 0x10(%%edi)\n\t" ::"m"(target)
                     : "eax", "ebx", "ecx", "edx", "esi", "edi", "memory");
    ExitProcess(3);
}

static BOOL CALLBACK close_fault_box(HWND h, LPARAM process)
{
    DWORD pid = 0;
    char title[128], text[256];
    GetWindowThreadProcessId(h, &pid);
    if (pid != (DWORD)process || !IsWindowVisible(h))
        return TRUE;
    GetWindowTextA(h, title, sizeof title);
    text[0] = 0;
    GetWindowTextA(GetDlgItem(h, 0x3fc), text, sizeof text);
    addf("vxd.box=%s|%s", title, text);
    flush();
    PostMessageA(h, WM_COMMAND, IDOK, 0);
    PostMessageA(h, WM_CLOSE, 0, 0);
    return TRUE;
}

static void watsons(void)
{
    char path[MAX_PATH], command[MAX_PATH + 8];
    HMODULE exe = LoadLibraryExA("C:\\WINDOWS\\DRWATSON.EXE", 0, LOAD_LIBRARY_AS_DATAFILE);
    HRSRC found = exe ? FindResourceA(exe, MAKEINTRESOURCEA(1), MAKEINTRESOURCEA(20)) : 0;
    HANDLE device;
    DWORD input[6], output[2] = {0, 0}, got = 0, value = 0, answer = 0;
    HWND w;
    BOOL ok;
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    typedef HINSTANCE(WINAPI * Load16)(LPCSTR);
    typedef DWORD(WINAPI * Proc16)(HINSTANCE, LPCSTR);
    typedef void(WINAPI * Free16)(HINSTANCE);
    HINSTANCE kernel16;
    addf("vxd.resource=%d,size:%u", found != 0, found ? (unsigned)SizeofResource(exe, found) : 0);
    if (found)
    {
        HGLOBAL data = LoadResource(exe, found);
        HANDLE file;
        DWORD n;
        GetSystemDirectoryA(path, sizeof path);
        lstrcatA(path, "\\DRWATSON.VXD");
        file = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        if (file != INVALID_HANDLE_VALUE)
        {
            WriteFile(file, LockResource(data), SizeofResource(exe, found), &n, 0);
            CloseHandle(file);
        }
    }
    device = CreateFileA("\\\\.\\DRWATSON.VXD", 0, 0, 0, 0, FILE_FLAG_DELETE_ON_CLOSE, 0);
    addf(",open:%d,error:%u", device != INVALID_HANDLE_VALUE, (unsigned)GetLastError());
    flush();
    if (device == INVALID_HANDLE_VALUE)
        return;
    w = CreateWindowExA(0, "ShWalkWatch", "Watson probe", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, 0, 0, instance, 0);
    kernel16 = ((Load16)kernel32_ordinal(35))("KERNEL");
    input[0] = (DWORD)w;
    input[1] = ((Proc16)kernel32_ordinal(37))(kernel16, (LPCSTR)0x1db);
    input[2] = ((Proc16)kernel32_ordinal(37))(kernel16, (LPCSTR)0x1d7);
    input[3] = ((Proc16)kernel32_ordinal(37))(kernel16, (LPCSTR)0x1ce);
    ((Free16)kernel32_ordinal(36))(kernel16);
    input[4] = (DWORD)GetProcAddress(GetModuleHandleA("KERNEL32"), "GetCommandLineA");
    input[5] = (DWORD)GetProcAddress(GetModuleHandleA("KERNEL32"), "UnhandledExceptionFilter");
    ok = DeviceIoControl(device, 1, input, sizeof input, output, sizeof output, &got, 0);
    addf("vxd.register=%d,got:%u,out:%08x,%08x,in:%08x,%08x,%08x", ok, (unsigned)got, (unsigned)output[0],
         (unsigned)output[1], (unsigned)input[1], (unsigned)input[2], (unsigned)input[3]);
    flush();
    if (output[1] && !IsBadReadPtr((void *)output[1], 0x50))
    {
        DWORD *node = (DWORD *)output[1];
        int i;
        addf("vxd.list=");
        for (i = 0; i < 20; ++i)
            addf("%08x ", (unsigned)node[i]);
        flush();
    }
    value = 0;
    ok = DeviceIoControl(device, 4, 0, 0, &value, 4, &got, 0);
    addf("vxd.ddb=%d,got:%u,%08x", ok, (unsigned)got, (unsigned)value);
    if (value && !IsBadReadPtr((void *)value, 0x50))
    {
        BYTE *p = (BYTE *)value;
        int i;
        addf(",bytes:");
        for (i = 0; i < 0x50; ++i)
            addf("%02x", p[i]);
    }
    flush();
    input[0] = (DWORD)GetProcAddress(GetModuleHandleA("KERNEL32"), "GetCommandLineA");
    answer = 0;
    ok = DeviceIoControl(device, 5, input, 4, &answer, 4, &got, 0);
    addf("vxd.read=%d,got:%u,%08x,%08x", ok, (unsigned)got, (unsigned)answer, (unsigned)*(DWORD *)input[0]);
    flush();

    GetModuleFileNameA(0, path, sizeof path);
    wsprintfA(command, "\"%s\" -fault", path);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    faults_seen = 0;
    if (CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &si, &pi))
    {
        DWORD end = GetTickCount() + 20000;
        while (!faults_seen && (int)(end - GetTickCount()) > 0)
            pump(50);
        addf("vxd.fault=%d,child:%08x,%08x", faults_seen, (unsigned)pi.dwProcessId, (unsigned)pi.dwThreadId);
        flush();
        if (fault_record && !IsBadReadPtr(fault_record, 0xec))
        {
            int i;
            for (i = 0; i < 0x3b; i += 8)
            {
                int j;
                addf("vxd.record+%02x=", i * 4);
                for (j = i; j < i + 8 && j < 0x3b; ++j)
                    addf("%08x ", (unsigned)fault_record[j]);
                flush();
            }
            ok = DeviceIoControl(device, 3, &fault_record, 4, 0, 0, &got, 0);
            addf("vxd.release=%d", ok);
            flush();
        }
        pump(3000);
        EnumWindows(close_fault_box, (LPARAM)pi.dwProcessId);
        addf("vxd.child=%u", (unsigned)WaitForSingleObject(pi.hProcess, 10000));
        {
            DWORD code = 0;
            GetExitCodeProcess(pi.hProcess, &code);
            addf(",exit:%08x", (unsigned)code);
        }
        flush();
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    CloseHandle(device);
    DestroyWindow(w);
}


static BOOL CALLBACK describe_process_window(HWND h, LPARAM process)
{
    DWORD pid = 0;
    char title[128], klass[64];
    HWND child;
    GetWindowThreadProcessId(h, &pid);
    if (pid != (DWORD)process)
        return TRUE;
    GetWindowTextA(h, title, sizeof title);
    GetClassNameA(h, klass, sizeof klass);
    addf("watson.window=%s|%s|visible:%d", klass, title, IsWindowVisible(h));
    for (child = GetWindow(h, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
    {
        char text[160];
        text[0] = 0;
        GetWindowTextA(child, text, sizeof text);
        GetClassNameA(child, klass, sizeof klass);
        if (IsWindowVisible(child))
            addf("|%s:%d:%s", klass, GetDlgCtrlID(child), text);
    }
    flush();
    return TRUE;
}

static void watson_real(void)
{
    char command[MAX_PATH + 8], path[MAX_PATH];
    STARTUPINFOA si;
    PROCESS_INFORMATION doctor, child;
    WIN32_FIND_DATAA found;
    HANDLE find;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(0, "C:\\WINDOWS\\DRWATSON.EXE", 0, 0, FALSE, 0, 0, 0, &si, &doctor))
    {
        addf("watson.start=0");
        flush();
        return;
    }
    pump(5000);
    addf("watson.start=1,running:%u", (unsigned)WaitForSingleObject(doctor.hProcess, 0));
    flush();
    EnumWindows(describe_process_window, (LPARAM)doctor.dwProcessId);
    GetModuleFileNameA(0, path, sizeof path);
    wsprintfA(command, "\"%s\" -fault", path);
    if (CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &si, &child))
    {
        pump(8000);
        addf("watson.child=%u", (unsigned)WaitForSingleObject(child.hProcess, 0));
        flush();
        EnumWindows(describe_process_window, (LPARAM)doctor.dwProcessId);
        EnumWindows(describe_process_window, (LPARAM)child.dwProcessId);
        shot("C:\\MEAS\\WATSON1.BMP");
        /* Close what Dr. Watson shows, then the fault box. */
        {
            HWND h;
            int i;
            for (i = 0; i < 4; ++i)
            {
                h = GetForegroundWindow();
                {
                    char title[128];
                    DWORD pid = 0;
                    GetWindowThreadProcessId(h, &pid);
                    GetWindowTextA(h, title, sizeof title);
                    addf("watson.close%d=%s,doctor:%d,child:%d", i, title, pid == doctor.dwProcessId,
                         pid == child.dwProcessId);
                    flush();
                    if (pid != doctor.dwProcessId && pid != child.dwProcessId)
                        break;
                }
                PostMessageA(h, WM_COMMAND, IDOK, 0);
                PostMessageA(h, WM_COMMAND, IDCANCEL, 0);
                pump(3000);
                if (i == 0)
                    shot("C:\\MEAS\\WATSON2.BMP");
            }
        }
        EnumWindows(close_fault_box, (LPARAM)child.dwProcessId);
        addf("watson.child_end=%u", (unsigned)WaitForSingleObject(child.hProcess, 10000));
        flush();
        CloseHandle(child.hProcess);
        CloseHandle(child.hThread);
    }
    find = FindFirstFileA("C:\\WINDOWS\\DRWATSON\\*.*", &found);
    if (find != INVALID_HANDLE_VALUE)
    {
        do
            if (found.cFileName[0] != '.')
            {
                addf("watson.file=%s,%u", found.cFileName, (unsigned)found.nFileSizeLow);
                flush();
            }
        while (FindNextFileA(find, &found));
        FindClose(find);
    }
    EnumWindows(describe_process_window, (LPARAM)doctor.dwProcessId);
    TerminateProcess(doctor.hProcess, 0);
    CloseHandle(doctor.hProcess);
    CloseHandle(doctor.hThread);
}

void WINAPI mainCRTStartup(void)
{
    const char *command = GetCommandLineA(), *p;
    WNDCLASSA c;
    instance = GetModuleHandleA(0);
    InitCommonControls();
    memset(&c, 0, sizeof c);
    c.hInstance = instance;
    c.hCursor = LoadCursorA(0, IDC_ARROW);
    c.lpfnWndProc = plain_proc;
    c.lpszClassName = "ShWalkPlain";
    RegisterClassA(&c);
    c.lpfnWndProc = drop_proc;
    c.lpszClassName = "ShWalkDrop";
    RegisterClassA(&c);
    c.lpfnWndProc = watch_proc;
    c.lpszClassName = "ShWalkWatch";
    RegisterClassA(&c);
    for (p = command; *p; ++p)
        if (p[0] == ' ' && p[1] == '-')
        {
            if (p[2] == 'f')
                fault_child();
            if (p[2] == 'd')
                drop_target();
            ExitProcess(0);
        }
    CreateDirectoryA("C:\\MEAS", 0);
    out = CreateFileA("C:\\MEAS\\SHWALK.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    put("shwalk.start\r\n");
    locks();
    pastes();
    drops();
    accesses();
    events();
    starts();
    desks();
    watsons();
    watson_real();
    put("MEASURE_DONE\r\n");
    CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    ExitProcess(0);
}
