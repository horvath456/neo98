/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The 32-bit side of the fourth set of entries
 * (tools/test_windows_entries4_host.py):
 *
 * win16      starts tools/windows_entries4_win16_fixture.asm (ENT16.EXE),
 *            closes the boxes it may open and forwards its lines: KERNEL,
 *            TOOLHELP, USER and KEYBOARD entries, a 32-bit program started
 *            by WinExec.
 * drop       starts ENT16.EXE with "d": its window gets a message this
 *            program sends (QuerySendMessage), then it drops files on a
 *            window of this program: a DROPFILESTRUCT of the 16-bit side
 *            posted, sent, outside the client area, and a DROPFILES of the
 *            32-bit shape. This side writes what each WM_DROPFILES brings.
 * msinfo     while that 16-bit program runs with its hooks, and this one
 *            with a hook of its own, System Information exports its report;
 *            the sections "16-bit Modules Loaded" and "System Hooks".
 *
 * Every line goes into C:\ENT32.TXT and to COM1. Under QEMU the last line is
 * MEASURE_DONE.
 */
#include <windows.h>
#include <shellapi.h>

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

/* ---------------------------------------------------------------- boxes */

static volatile LONG watching;
static HWND seen[32];
static int seen_count;
static char child_text[1024];
static BOOL CALLBACK child_found(HWND child, LPARAM parent)
{
    char klass[32], text[300], piece[400];
    if (GetParent(child) != (HWND)parent)
        return TRUE;
    GetClassNameA(child, klass, sizeof klass);
    GetWindowTextA(child, text, sizeof text);
    wsprintfA(piece, "|%s:%d:%s", klass, GetDlgCtrlID(child), text);
    if (lstrlenA(child_text) + lstrlenA(piece) < (int)sizeof child_text - 1)
        lstrcatA(child_text, piece);
    return TRUE;
}
/* A box of another program that is not System Information's own. */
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
    GetWindowTextA(hwnd, title, sizeof title);
    if (!lstrcmpA(title, "Export") || !lstrcmpA(title, "System Information"))
        return TRUE;
    for (i = 0; i < seen_count; ++i)
        if (seen[i] == hwnd)
            return TRUE;
    if (seen_count < 32)
        seen[seen_count++] = hwnd;
    Sleep(300);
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
    static char text[40000];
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
    DeleteFileA("C:\\ENT16.END");
    thread = start_watcher();
    addf("win16.start=%d", WinExec("C:\\ENT16.EXE", SW_SHOWNORMAL) > 31);
    flush();
    addf("win16.end=%d", wait_file("C:\\ENT16.END", 240000));
    flush();
    stop_watcher(thread);
    forward("C:\\ENT16.TXT");
}

/* ----------------------------------------------------------------- drop */

static HWND drop16;
static int drops_done;
static LRESULT CALLBACK target_procedure(HWND hwnd, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_DROPFILES)
    {
        HDROP h = (HDROP)wparam;
        unsigned char *p;
        char name[MAX_PATH];
        POINT point;
        UINT count, i;
        BOOL client;
        addf("drop32=%s,size=%u,flags=%x,", (DWORD)wparam >> 16 ? "high" : "word", (unsigned)GlobalSize(h),
             (unsigned)GlobalFlags(h));
        p = (unsigned char *)GlobalLock(h);
        addf("lock=%d:", p != 0);
        if (p)
        {
            hex(p, GlobalSize(h) < 24 ? (int)GlobalSize(h) : 24);
            GlobalUnlock(h);
        }
        flush();
        count = DragQueryFileA(h, 0xffffffff, 0, 0);
        addf("drop32.names=%u:", count);
        for (i = 0; i < count && i < 4; ++i)
        {
            UINT n = DragQueryFileA(h, i, name, sizeof name);
            addf(" %u:%s", n, name);
        }
        point.x = point.y = 0x5555;
        client = DragQueryPoint(h, &point);
        addf(",point=%d,%d,client=%d", (int)point.x, (int)point.y, client);
        flush();
        DragFinish(h);
        return 0;
    }
    if (message == WM_USER + 7)
    {
        drops_done = 1;
        return 0;
    }
    return DefWindowProcA(hwnd, message, wparam, lparam);
}
static void drop(void)
{
    WNDCLASSA wc;
    HWND target;
    DWORD end;
    LRESULT r;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = target_procedure;
    wc.hInstance = instance;
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "Ent32Drop";
    RegisterClassA(&wc);
    target = CreateWindowExA(WS_EX_ACCEPTFILES, "Ent32Drop", "Ent32Drop", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 340, 30,
                             300, 200, 0, 0, instance, 0);
    DeleteFileA("C:\\DROP16.END");
    addf("drop.start=%d", WinExec("C:\\ENT16.EXE d", SW_SHOWNORMAL) > 31);
    end = GetTickCount() + 60000;
    while (!(drop16 = FindWindowA("Ent16Drop", 0)) && (int)(end - GetTickCount()) > 0)
        pump(100);
    addf(",window=%d", drop16 != 0);
    flush();
    if (!drop16)
        return;
    pump(1000);
    /* QuerySendMessage in the 16-bit window procedure */
    r = SendMessageA(drop16, WM_USER + 5, 0x1234, 0x56789abc);
    addf("sent=%lx", (unsigned long)r);
    flush();
    PostMessageA(drop16, WM_USER + 6, (WPARAM)target, 0);
    end = GetTickCount() + 60000;
    while (!drops_done && (int)(end - GetTickCount()) > 0)
        pump(100);
    pump(1000);
    addf("drop.done=%d", drops_done);
    flush();
}
static void drop_end(void)
{
    if (!drop16)
        return;
    PostMessageA(drop16, WM_CLOSE, 0, 0);
    addf("drop.end=%d", wait_file("C:\\DROP16.END", 30000));
    flush();
    forward("C:\\DROP16.TXT");
}

/* --------------------------------------------------------------- msinfo */

static LRESULT CALLBACK cbt_hook(int code, WPARAM wparam, LPARAM lparam)
{
    return CallNextHookEx(0, code, wparam, lparam);
}
static HWND msinfo_window;
static BOOL CALLBACK msinfo_found(HWND hwnd, LPARAM process)
{
    DWORD id = 0;
    char title[128];
    GetWindowThreadProcessId(hwnd, &id);
    GetWindowTextA(hwnd, title, sizeof title);
    if (id == (DWORD)process && IsWindowVisible(hwnd) && !GetWindow(hwnd, GW_OWNER) && title[0])
    {
        msinfo_window = hwnd;
        return FALSE;
    }
    return TRUE;
}
static HWND export_dialog;
static BOOL CALLBACK export_found(HWND hwnd, LPARAM process)
{
    DWORD id = 0;
    char klass[32];
    GetWindowThreadProcessId(hwnd, &id);
    GetClassNameA(hwnd, klass, sizeof klass);
    if (id == (DWORD)process && IsWindowVisible(hwnd) && !lstrcmpA(klass, "#32770"))
    {
        export_dialog = hwnd;
        return FALSE;
    }
    return TRUE;
}
/* The field of the file name: the edit 480h of the dialog, or the first
   edit of it. */
static HWND file_edit;
static BOOL CALLBACK edit_found(HWND hwnd, LPARAM unused)
{
    char klass[32];
    (void)unused;
    GetClassNameA(hwnd, klass, sizeof klass);
    if (lstrcmpiA(klass, "Edit"))
        return TRUE;
    if (!file_edit || GetDlgCtrlID(hwnd) == 0x480)
        file_edit = hwnd;
    return TRUE;
}
static void section(const char *text, const char *head, const char *prefix)
{
    const char *p = text, *q;
    int inside = 0, count = 0;
    char row[600];
    while (*p)
    {
        int n;
        q = p;
        while (*q && *q != '\r' && *q != '\n')
            ++q;
        n = (int)(q - p) < (int)sizeof row - 1 ? (int)(q - p) : (int)sizeof row - 1;
        memcpy(row, p, n);
        row[n] = 0;
        if (row[0] == '[')
            inside = !lstrcmpA(row, head);
        else if (inside && row[0])
        {
            int i;
            for (i = 0; row[i]; ++i)
                if (row[i] == '\t')
                    row[i] = '|';
            addf("%s %s", prefix, row);
            flush();
            ++count;
        }
        p = q;
        while (*p == '\r' || *p == '\n')
            ++p;
    }
    addf("%s.count=%d", prefix, count);
    flush();
}
static void msinfo(void)
{
    static char text[400000];
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    HHOOK hook = SetWindowsHookExA(WH_CBT, cbt_hook, 0, GetCurrentThreadId());
    DWORD end, size = 0, stable = 0;
    HANDLE f;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    DeleteFileA("C:\\MSI.TXT");
    static char command[] = "\"C:\\Program Files\\Common Files\\Microsoft Shared\\MSINFO\\MSINFO32.EXE\"";
    if (!CreateProcessA("C:\\Program Files\\Common Files\\Microsoft Shared\\MSINFO\\MSINFO32.EXE", command, 0, 0, FALSE, 0,
                        0, "C:\\Program Files\\Common Files\\Microsoft Shared\\MSINFO", &si, &pi))
    {
        addf("msinfo.start=0");
        flush();
        UnhookWindowsHookEx(hook);
        return;
    }
    WaitForInputIdle(pi.hProcess, 60000);
    end = GetTickCount() + 120000;
    while (!msinfo_window && (int)(end - GetTickCount()) > 0)
    {
        EnumWindows(msinfo_found, (LPARAM)pi.dwProcessId);
        pump(200);
    }
    addf("msinfo.window=%d", msinfo_window != 0);
    flush();
    pump(20000);
    PostMessageA(msinfo_window, WM_COMMAND, 32771, 0); /* File > Export */
    end = GetTickCount() + 60000;
    while (!export_dialog && (int)(end - GetTickCount()) > 0)
    {
        EnumWindows(export_found, (LPARAM)pi.dwProcessId);
        pump(200);
    }
    addf("msinfo.export=%d", export_dialog != 0);
    flush();
    if (export_dialog)
    {
        HWND edit, button;
        pump(3000);
        file_edit = 0;
        EnumChildWindows(export_dialog, edit_found, 0);
        edit = file_edit;
        button = GetDlgItem(export_dialog, IDOK);
        addf("msinfo.edit=%d,button=%d", edit != 0, button != 0);
        flush();
        SendMessageA(edit, WM_SETTEXT, 0, (LPARAM) "C:\\MSI.TXT");
        pump(500);
        if (button)
            SendMessageA(button, BM_CLICK, 0, 0);
        else
            PostMessageA(export_dialog, WM_COMMAND, IDOK, 0);
        /* the report grows while it is written: wait until it is the same
           size for ten seconds */
        end = GetTickCount() + 600000;
        while ((int)(end - GetTickCount()) > 0)
        {
            WIN32_FILE_ATTRIBUTE_DATA a;
            pump(1000);
            if (!GetFileAttributesExA("C:\\MSI.TXT", GetFileExInfoStandard, &a))
                continue;
            if (a.nFileSizeLow && a.nFileSizeLow == size)
            {
                if (++stable >= 10)
                    break;
            }
            else
                stable = 0;
            size = a.nFileSizeLow;
        }
    }
    f = CreateFileA("C:\\MSI.TXT", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    size = 0;
    if (f != INVALID_HANDLE_VALUE)
    {
        ReadFile(f, text, sizeof text - 1, &size, 0);
        CloseHandle(f);
    }
    text[size] = 0;
    addf("msinfo.report=%d", size > 0);
    flush();
    section(text, "[16-bit Modules Loaded]", "msi16");
    section(text, "[System Hooks]", "msihook");
    PostMessageA(msinfo_window, WM_CLOSE, 0, 0);
    WaitForSingleObject(pi.hProcess, 30000);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    UnhookWindowsHookEx(hook);
}

void WINAPI mainCRTStartup(void)
{
    instance = GetModuleHandleA(0);
    InitializeCriticalSection(&lock);
    out = CreateFileA("C:\\ENT32.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (GetFileAttributesA("C:\\ENT16.NOWAIT") == (DWORD)-1)
    {
        /* The shell starts the program early. */
        const DWORD end = GetTickCount() + 60000;
        while (!FindWindowA("Shell_TrayWnd", 0) && (int)(end - GetTickCount()) > 0)
            pump(200);
        pump(5000);
    }
    if (GetFileAttributesA("C:\\ENT16.SKIP16") == (DWORD)-1)
        win16();
    drop();
    if (GetFileAttributesA("C:\\ENT16.NOMSINFO") == (DWORD)-1)
        msinfo();
    drop_end();
    put("DONE32\r\n");
    CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
        CloseHandle(serial);
    }
    ExitProcess(0);
}
