/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * \\.\enable, the device of the accessibility VxD that ACCSTAT.EXE, the
 * status indicators of StickyKeys, MouseKeys and FilterKeys, reads
 * (tools/test_enable_vxd_host.py, docs/ACCESSIBILITY.md).
 *
 * ACCSTAT opens the device, registers its window and a message
 * ("AccessStatusChange") with control code 104h, asks the state with 103h
 * and then lives on the messages the VxD posts: wParam 0 the features that
 * are on, 1 the modifiers StickyKeys holds, 2 the button MouseKeys clicks
 * and the buttons it holds. This program does what ACCSTAT does and writes
 * what it gets while the features go on and off and keys are pressed:
 *
 *   open.NAME=handle or error    the names the device opens by
 *   STEP=msgs:W/L ...;q103:ok,returned,first,second;accstat:A;tray:T
 *     msgs     the AccessStatusChange messages since the step before,
 *              wParam/lParam in hex
 *     q103     control code 103h with an output of 8 bytes
 *     accstat  1 when ACCSTAT.EXE runs
 *     tray     the width of the taskbar's notification area, -1 without one
 *
 * A step that needs keys writes "KEYS name..." (QEMU's key names) to COM1
 * and creates C:\ENVXD\Kn.REQ, n counting from 1: the measuring tool or the
 * script of the test presses them. The step then waits until its messages
 * stop coming, at most six seconds. "SHOT name" and C:\ENVXD\name.SHT ask for a
 * picture of the screen.
 *
 * Every line goes into C:\ENVXD\RESULT.TXT and to COM1, the last
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 */
#include <windows.h>
#include <tlhelp32.h>

void *memset(void *p, int c, size_t n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE, device = INVALID_HANDLE_VALUE;
static HWND window;
static UINT status_message;
static char text[1024];
static int key_requests;

static void put(HANDLE where, const char *row)
{
    DWORD n;
    if (where != INVALID_HANDLE_VALUE)
        WriteFile(where, row, lstrlenA(row), &n, 0);
}
static void line(const char *row)
{
    put(out, row);
    put(out, "\r\n");
    put(serial, row);
    put(serial, "\r\n");
}
static void serial_only(const char *row)
{
    put(serial, row);
    put(serial, "\r\n");
}

/* The messages of the VxD, in the order they came. */
static struct
{
    WPARAM w;
    LPARAM l;
} got[64];
static int got_count, got_total;
static DWORD last_message;

static LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (status_message && m == status_message)
    {
        if (got_count < 64)
        {
            got[got_count].w = wp;
            got[got_count].l = lp;
            ++got_count;
        }
        ++got_total;
        last_message = GetTickCount();
        return 0;
    }
    return DefWindowProcA(w, m, wp, lp);
}

static void pump(DWORD ms)
{
    DWORD end = GetTickCount() + ms;
    MSG msg;
    for (;;)
    {
        while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if ((int)(end - GetTickCount()) <= 0)
            break;
        MsgWaitForMultipleObjects(0, 0, FALSE, 50, QS_ALLINPUT);
    }
}

/* Until the messages stop: a second without one after the first, at most
 * `limit` milliseconds. */
static void settle(DWORD limit)
{
    DWORD begin = GetTickCount();
    int seen = got_total;
    while ((int)(GetTickCount() - begin) < (int)limit)
    {
        pump(100);
        if (got_total != seen && GetTickCount() - last_message >= 1000)
            break;
    }
}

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

/* Up to `ms` for ACCSTAT to appear (want 1) or to go (want 0). */
static int accstat_wait(int want, DWORD ms)
{
    DWORD end = GetTickCount() + ms;
    int now = accstat_running();
    while (now != want && (int)(end - GetTickCount()) > 0)
    {
        pump(200);
        now = accstat_running();
    }
    return now;
}

static int tray_width(void)
{
    HWND bar = FindWindowA("Shell_TrayWnd", 0), notify = bar ? FindWindowExA(bar, 0, "TrayNotifyWnd", 0) : 0;
    RECT r;
    if (!notify || !GetWindowRect(notify, &r))
        return -1;
    return r.right - r.left;
}

static void query(char *at)
{
    DWORD value[2] = {0xeeeeeeee, 0xeeeeeeee}, returned = 0xeeee;
    BOOL ok;
    if (device == INVALID_HANDLE_VALUE)
    {
        lstrcpyA(at, "q103:none");
        return;
    }
    ok = DeviceIoControl(device, 0x103, value, 8, value, 8, &returned, 0);
    wsprintfA(at, "q103:%d,%lu,%lx,%lx", ok ? 1 : 0, returned, value[0], value[1]);
}

/* One line: the messages since the last line, the state, ACCSTAT. */
static void report(const char *step, int accstat)
{
    int i;
    char *p;
    wsprintfA(text, "%s=msgs:", step);
    p = text + lstrlenA(text);
    for (i = 0; i < got_count; ++i)
    {
        wsprintfA(p, "%s%lx/%lx", i ? " " : "", (unsigned long)got[i].w, (unsigned long)got[i].l);
        p += lstrlenA(p);
    }
    if (got_total > got_count)
    {
        wsprintfA(p, " +%d", got_total - got_count);
        p += lstrlenA(p);
    }
    got_count = got_total = 0;
    lstrcpyA(p, ";");
    p += 1;
    query(p);
    p += lstrlenA(p);
    wsprintfA(p, ";accstat:%d;tray:%d", accstat, tray_width());
    line(text);
}

static void keys(const char *step, const char *names)
{
    char request[64];
    HANDLE file;
    SetForegroundWindow(window);
    pump(200);
    wsprintfA(text, "KEYS %s", names);
    serial_only(text);
    wsprintfA(request, "C:\\ENVXD\\K%d.REQ", ++key_requests);
    file = CreateFileA(request, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    settle(6000);
    report(step, accstat_running());
}

static void shot(const char *name)
{
    char request[64];
    HANDLE file;
    wsprintfA(text, "SHOT %s", name);
    serial_only(text);
    wsprintfA(request, "C:\\ENVXD\\%s.SHT", name);
    file = CreateFileA(request, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    pump(2000);
}

static void opens(const char *name)
{
    char path[64];
    HANDLE h;
    wsprintfA(path, "\\\\.\\%s", name);
    h = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_READONLY, 0);
    if (h == INVALID_HANDLE_VALUE)
        wsprintfA(text, "open.%s=error %lu", name, GetLastError());
    else
    {
        wsprintfA(text, "open.%s=1", name);
        CloseHandle(h);
    }
    line(text);
}

static void registration(int on, const char *step)
{
    DWORD in[3], result[3] = {0xeeeeeeee, 0xeeeeeeee, 0xeeeeeeee}, returned = 0xeeee;
    BOOL ok;
    in[0] = on;
    in[1] = (DWORD)(ULONG_PTR)window;
    in[2] = status_message;
    ok = DeviceIoControl(device, 0x104, in, 12, result, 12, &returned, 0);
    wsprintfA(text, "%s=%d,%lu,%lx,%s,%s", step, ok ? 1 : 0, returned, result[0],
              result[1] == in[1] ? "window" : "other", result[2] == in[2] ? "message" : "other");
    line(text);
}

/* Every code from 100h to 10Fh with 12 bytes of zeros in and 16 bytes out,
 * last of all: a code may do what nobody asked for. */
static void codes(void)
{
    DWORD code;
    for (code = 0x100; code <= 0x10f; ++code)
    {
        DWORD in[3] = {0, 0, 0}, result[4] = {0xeeeeeeee, 0xeeeeeeee, 0xeeeeeeee, 0xeeeeeeee}, returned = 0xeeee;
        BOOL ok;
        if (code == 0x104)
            continue;
        SetLastError(0);
        ok = DeviceIoControl(device, code, in, 12, result, 16, &returned, 0);
        wsprintfA(text, "code%lx=%d,%lu,%lu,%lx,%lx,%lx,%lx", code, ok ? 1 : 0, ok ? 0 : GetLastError(), returned,
                  result[0], result[1], result[2], result[3]);
        line(text);
    }
}

void mainCRTStartup(void)
{
    WNDCLASSA wc;
    STICKYKEYS sticky, sticky_old;
    MOUSEKEYS mouse, mouse_old;
    FILTERKEYS filter, filter_old;
    DWORD returned = 0, small[2] = {0xeeeeeeee, 0xeeeeeeee};
    BOOL ok;
    CreateDirectoryA("C:\\ENVXD", 0);
    out = CreateFileA("C:\\ENVXD\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    line("envxd.start");

    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = procedure;
    wc.hInstance = GetModuleHandleA(0);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "EnableVxdTest";
    RegisterClassA(&wc);
    window = CreateWindowExA(0, "EnableVxdTest", "EnableVxdTest", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 200,
                             0, 0, wc.hInstance, 0);
    status_message = RegisterWindowMessageA("AccessStatusChange");
    SetForegroundWindow(window);
    pump(500);

    sticky.cbSize = sizeof sticky;
    SystemParametersInfoA(SPI_GETSTICKYKEYS, sizeof sticky, &sticky, 0);
    sticky_old = sticky;
    mouse.cbSize = sizeof mouse;
    SystemParametersInfoA(SPI_GETMOUSEKEYS, sizeof mouse, &mouse, 0);
    mouse_old = mouse;
    filter.cbSize = sizeof filter;
    SystemParametersInfoA(SPI_GETFILTERKEYS, sizeof filter, &filter, 0);
    filter_old = filter;
    wsprintfA(text, "flags=sticky:%lx,mouse:%lx,filter:%lx,numlock:%d", sticky.dwFlags, mouse.dwFlags, filter.dwFlags,
              GetKeyState(VK_NUMLOCK) & 1);
    line(text);

    opens("enable");
    opens("ENABLE");
    opens("ENABLE.VXD");
    opens("ENABLE2");
    device = CreateFileA("\\\\.\\enable", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_READONLY, 0);
    if (device == INVALID_HANDLE_VALUE)
    {
        line("MEASURE_DONE");
        ExitProcess(0);
    }
    returned = 0xeeee;
    ok = DeviceIoControl(device, 0x103, 0, 0, small, 4, &returned, 0);
    wsprintfA(text, "short103=%d,%lu,%lu,%lx,%lx", ok ? 1 : 0, ok ? 0 : GetLastError(), returned, small[0], small[1]);
    line(text);
    report("start", accstat_running());
    registration(1, "register");

    /* StickyKeys on, without and then with its indicator. */
    sticky.dwFlags = (sticky_old.dwFlags | SKF_STICKYKEYSON | SKF_TRISTATE) & ~(SKF_INDICATOR | SKF_HOTKEYACTIVE);
    SystemParametersInfoA(SPI_SETSTICKYKEYS, sizeof sticky, &sticky, 0);
    settle(3000);
    report("sticky.on", accstat_running());
    sticky.dwFlags |= SKF_INDICATOR;
    SystemParametersInfoA(SPI_SETSTICKYKEYS, sizeof sticky, &sticky, 0);
    settle(3000);
    report("sticky.indicator", accstat_wait(1, 6000));
    shot("sticky");
    keys("sticky.shift", "shift");
    shot("shift");
    keys("sticky.shift2", "shift");
    shot("locked");
    keys("sticky.shift3", "shift");
    keys("sticky.rshift", "shift_r");
    keys("sticky.a", "a");
    keys("sticky.ctrl", "ctrl");
    keys("sticky.alt", "alt");
    keys("sticky.ctrl_alt_a", "a");
    keys("sticky.rctrl", "ctrl_r");
    keys("sticky.rctrl_a", "a");
    keys("sticky.ralt", "alt_r");
    keys("sticky.ralt_a", "a");
    sticky.dwFlags &= ~SKF_STICKYKEYSON;
    SystemParametersInfoA(SPI_SETSTICKYKEYS, sizeof sticky, &sticky, 0);
    settle(3000);
    report("sticky.off", accstat_wait(0, 3000));
    pump(20000);
    report("sticky.later", accstat_running());

    /* MouseKeys with its indicator: the buttons and Num Lock. */
    mouse.dwFlags = (mouse_old.dwFlags | MKF_MOUSEKEYSON | MKF_INDICATOR) & ~MKF_HOTKEYACTIVE;
    SystemParametersInfoA(SPI_SETMOUSEKEYS, sizeof mouse, &mouse, 0);
    settle(3000);
    wsprintfA(text, "mouse.numlock=%d", GetKeyState(VK_NUMLOCK) & 1);
    line(text);
    report("mouse.on", accstat_wait(1, 6000));
    shot("mouse");
    keys("mouse.right", "kp_subtract");
    keys("mouse.both", "kp_multiply");
    keys("mouse.left", "kp_divide");
    keys("mouse.hold", "kp_0");
    shot("held");
    keys("mouse.release", "kp_decimal");
    keys("mouse.right2", "kp_subtract");
    keys("mouse.hold_right", "kp_0");
    keys("mouse.release_right", "kp_decimal");
    keys("mouse.left2", "kp_divide");
    keys("mouse.numlock", "num_lock");
    shot("numlock");
    keys("mouse.numlock2", "num_lock");
    mouse.dwFlags &= ~MKF_INDICATOR;
    SystemParametersInfoA(SPI_SETMOUSEKEYS, sizeof mouse, &mouse, 0);
    settle(3000);
    report("mouse.no_indicator", accstat_wait(0, 3000));
    mouse.dwFlags &= ~MKF_MOUSEKEYSON;
    SystemParametersInfoA(SPI_SETMOUSEKEYS, sizeof mouse, &mouse, 0);
    settle(3000);
    report("mouse.off", accstat_wait(0, 3000));

    /* FilterKeys with its indicator. */
    filter.dwFlags = (filter_old.dwFlags | FKF_FILTERKEYSON | FKF_INDICATOR) & ~FKF_HOTKEYACTIVE;
    SystemParametersInfoA(SPI_SETFILTERKEYS, sizeof filter, &filter, 0);
    settle(3000);
    report("filter.on", accstat_wait(1, 6000));
    shot("filter");
    filter.dwFlags &= ~FKF_FILTERKEYSON;
    SystemParametersInfoA(SPI_SETFILTERKEYS, sizeof filter, &filter, 0);
    settle(3000);
    report("filter.off", accstat_wait(0, 3000));
    pump(20000);
    report("filter.later", accstat_running());

    /* The hot key of StickyKeys: Shift five times. */
    sticky.dwFlags = (sticky_old.dwFlags | SKF_HOTKEYACTIVE | SKF_INDICATOR) & ~SKF_STICKYKEYSON;
    SystemParametersInfoA(SPI_SETSTICKYKEYS, sizeof sticky, &sticky, 0);
    settle(2000);
    report("hotkey.ready", accstat_running());
    keys("hotkey.on", "shift shift shift shift shift");
    report("hotkey.accstat", accstat_wait(1, 6000));
    keys("hotkey.off", "shift shift shift shift shift");
    report("hotkey.later", accstat_wait(0, 6000));

    /* Without the registration no message comes. */
    registration(0, "unregister");
    sticky.dwFlags = (sticky_old.dwFlags | SKF_STICKYKEYSON | SKF_INDICATOR) & ~SKF_HOTKEYACTIVE;
    SystemParametersInfoA(SPI_SETSTICKYKEYS, sizeof sticky, &sticky, 0);
    settle(3000);
    report("unregistered.on", accstat_wait(1, 6000));
    keys("unregistered.shift", "shift");
    sticky.dwFlags &= ~SKF_STICKYKEYSON;
    SystemParametersInfoA(SPI_SETSTICKYKEYS, sizeof sticky, &sticky, 0);
    settle(3000);
    report("unregistered.off", accstat_wait(0, 3000));

    SystemParametersInfoA(SPI_SETSTICKYKEYS, sizeof sticky_old, &sticky_old, 0);
    SystemParametersInfoA(SPI_SETMOUSEKEYS, sizeof mouse_old, &mouse_old, 0);
    SystemParametersInfoA(SPI_SETFILTERKEYS, sizeof filter_old, &filter_old, 0);
    pump(1000);
    codes();
    CloseHandle(device);
    {
        HANDLE end = CreateFileA("C:\\ENVXD\\END.REQ", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        if (end != INVALID_HANDLE_VALUE)
            CloseHandle(end);
    }
    line("MEASURE_DONE");
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    ExitProcess(0);
}
