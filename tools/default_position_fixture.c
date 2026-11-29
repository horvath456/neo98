/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Where CreateWindowEx puts a window of the top level that asks for
 * CW_USEDEFAULT (tools/test_default_position_host.py).
 *
 * USER keeps one counter of default windows (in Windows 98 one for each
 * monitor). A window gets the work area less one row of minimized windows
 * at the corner they are arranged from, moved down and right by the counter
 * times the size of a caption button and a sizing frame, three quarters of
 * that area wide and high; the counter goes back to zero once that step is
 * more than a quarter of the area. The fixture first makes default windows
 * until one lands on the corner of the area, so that every later line
 * starts from the same counter, and writes the rectangle of each window it
 * makes as left,top,width,height:
 *
 *   metrics=  screen, work area, caption button, frame, minimized spacing,
 *             arrangement
 *   cascade=  eight default windows in a row
 *   xonly=    x default, the size given; cxonly= the place given, cx
 *             default; yonly=, cyonly= only y or cy default
 *   popup=, popupframe=, child=, styleless=  other styles
 *   count=    which windows move the counter on: one hidden, one visible,
 *             one owned, a pop-up, a child, one at a place of its own,
 *             each followed by a default window
 *   wrap=     a window at a place of its own when the next step would not
 *             fit, then a default window
 *   work.N=   the cascade in other work areas (SPI_SETWORKAREA)
 *   arrange.N= the first windows with minimized windows arranged from
 *             other corners, and with other spacing
 *   align=    a class with CS_BYTEALIGNCLIENT
 *   keep=     default places for large windows (kept on the screen)
 *   start.M=  a second process started with STARTUPINFO's position or
 *             size (STARTF_USEPOSITION, STARTF_USESIZE): its windows
 *   mode.WxH= the cascade at another screen size, if the display offers it
 *
 * Every line goes into C:\DEFPOS\RESULT.TXT and to COM1, the last on COM1
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 * C:\DEFPOS\DONE.TXT marks the end.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static char line[1024];
static void put(const char *s)
{
    DWORD n;
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, s, lstrlenA(s), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, s, lstrlenA(s), &n, 0);
}
static void addf(const char *format, ...)
{
    char piece[256];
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
static const char klass[] = "DefPos", aligned[] = "DefPosAligned";
#define DEF CW_USEDEFAULT

static LRESULT CALLBACK procedure(HWND h, UINT m, WPARAM w, LPARAM l)
{
    return DefWindowProcA(h, m, w, l);
}

/* Makes a window, writes its rectangle (with a comma before it unless it is
 * the first of the line) and destroys it unless asked to keep it. */
static HWND make_in(const char *name, DWORD style, int x, int y, int cx, int cy, HWND parent, int keep)
{
    RECT r;
    HWND h = CreateWindowExA(0, name, "w", style, x, y, cx, cy, parent, 0, instance, 0);
    if (line[0] && line[lstrlenA(line) - 1] != '=')
        addf(";");
    if (!h)
    {
        addf("none");
        return 0;
    }
    GetWindowRect(h, &r);
    addf("%d,%d,%d,%d", r.left, r.top, r.right - r.left, r.bottom - r.top);
    if (!keep)
    {
        DestroyWindow(h);
        return 0;
    }
    return h;
}
static HWND make(DWORD style, int x, int y, int cx, int cy)
{
    return make_in(klass, style, x, y, cx, cy, 0, 0);
}

/* Default windows until one lands left of the one before, back at the
 * corner of the area: the counter is then 1. Writes how many it took. */
static void sync(const char *label)
{
    RECT r;
    int n, before = 0;
    for (n = 1; n <= 40; ++n)
    {
        HWND h = CreateWindowExA(0, klass, "s", WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF, 0, 0, instance, 0);
        if (!h)
            break;
        GetWindowRect(h, &r);
        DestroyWindow(h);
        if (n > 1 && r.left < before)
            break;
        before = r.left;
    }
    if (label)
    {
        addf("%s=%d", label, n);
        flush();
    }
}

static void cascade(const char *label, int count)
{
    int i;
    sync(0);
    addf("%s=", label);
    for (i = 0; i < count; ++i)
        make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();
}

static void metrics(const char *label)
{
    RECT work;
    MINIMIZEDMETRICS mm;
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    mm.cbSize = sizeof mm;
    SystemParametersInfoA(SPI_GETMINIMIZEDMETRICS, sizeof mm, &mm, 0);
    addf("%s=%d,%d,work=%d,%d,%d,%d,size=%d,%d,frame=%d,%d,min=%d,%d,arrange=%d,mm=%d,%d,%d", label,
         GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN), work.left, work.top, work.right, work.bottom,
         GetSystemMetrics(SM_CXSIZE), GetSystemMetrics(SM_CYSIZE), GetSystemMetrics(SM_CXFRAME),
         GetSystemMetrics(SM_CYFRAME), GetSystemMetrics(SM_CXMINSPACING), GetSystemMetrics(SM_CYMINSPACING),
         GetSystemMetrics(SM_ARRANGE), mm.iWidth, mm.iHorzGap, mm.iVertGap);
    flush();
}

/* The second process: its windows under the STARTUPINFO it was given. */
static void child(const char *mode)
{
    char path[MAX_PATH];
    STARTUPINFOA info;
    HWND kept = 0;
    lstrcpyA(path, "C:\\DEFPOS\\CHILD.TXT");
    out = CreateFileA(path, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    GetStartupInfoA(&info);
    addf("start.%s=flags=%lx,%ld,%ld,%ld,%ld,show=%d,", mode, info.dwFlags, info.dwX, info.dwY, info.dwXSize,
         info.dwYSize, info.wShowWindow);
    if (!lstrcmpA(mode, "explicit"))
    {
        /* A window at its own place first, cx default; then default ones. */
        make(WS_OVERLAPPEDWINDOW, 5, 6, DEF, DEF);
        make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
        make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    }
    else if (!lstrcmpA(mode, "popup"))
    {
        /* A pop-up and a child first: does either take the place? */
        kept = make(WS_POPUP | WS_CAPTION, DEF, DEF, DEF, DEF);
        make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
        make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    }
    else if (!lstrcmpA(mode, "xonly"))
    {
        /* x default with a size given, then cx default. */
        make(WS_OVERLAPPEDWINDOW, DEF, DEF, 200, 150);
        make(WS_OVERLAPPEDWINDOW, 7, 8, DEF, DEF);
        make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    }
    else
    {
        make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
        make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
        make(WS_OVERLAPPEDWINDOW | WS_VISIBLE, DEF, DEF, DEF, DEF);
    }
    (void)kept;
    flush();
    CloseHandle(out);
}

static void start(const char *mode, DWORD flags, int x, int y, int cx, int cy)
{
    char command[MAX_PATH + 32], text[1024];
    STARTUPINFOA info;
    PROCESS_INFORMATION process;
    HANDLE file;
    DWORD n = 0;
    GetModuleFileNameA(0, command, MAX_PATH);
    lstrcatA(command, " child ");
    lstrcatA(command, mode);
    memset(&info, 0, sizeof info);
    info.cb = sizeof info;
    info.dwFlags = flags;
    info.dwX = x;
    info.dwY = y;
    info.dwXSize = cx;
    info.dwYSize = cy;
    info.wShowWindow = SW_SHOWNORMAL;
    DeleteFileA("C:\\DEFPOS\\CHILD.TXT");
    sync(0);
    if (!CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &info, &process))
    {
        addf("start.%s=failed,%lu", mode, GetLastError());
        flush();
        return;
    }
    WaitForSingleObject(process.hProcess, 20000);
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    file = CreateFileA("C:\\DEFPOS\\CHILD.TXT", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING,
                       0, 0);
    if (file == INVALID_HANDLE_VALUE || !ReadFile(file, text, sizeof text - 1, &n, 0) || !n)
    {
        addf("start.%s=nothing", mode);
        flush();
    }
    else
    {
        text[n] = 0;
        put(text);
    }
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
    /* The counter after the child's windows. */
    addf("start.%s.after=", mode);
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();
}

static void work_area(const char *label, int left, int top, int right, int bottom)
{
    RECT r = {left, top, right, bottom}, now;
    SystemParametersInfoA(SPI_SETWORKAREA, 0, &r, 0);
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &now, 0);
    addf("%s.area=%d,%d,%d,%d", label, now.left, now.top, now.right, now.bottom);
    flush();
    cascade(label, 7);
}

static void arrange(const char *label, int arrangement, int width, int horizontal, int vertical)
{
    MINIMIZEDMETRICS mm, old;
    old.cbSize = mm.cbSize = sizeof mm;
    SystemParametersInfoA(SPI_GETMINIMIZEDMETRICS, sizeof old, &old, 0);
    mm = old;
    mm.iArrange = arrangement;
    if (width)
        mm.iWidth = width;
    mm.iHorzGap = horizontal;
    mm.iVertGap = vertical;
    SystemParametersInfoA(SPI_SETMINIMIZEDMETRICS, sizeof mm, &mm, 0);
    addf("%s.metrics=%d,%d,%d", label, GetSystemMetrics(SM_ARRANGE), GetSystemMetrics(SM_CXMINSPACING),
         GetSystemMetrics(SM_CYMINSPACING));
    flush();
    cascade(label, 2);
    SystemParametersInfoA(SPI_SETMINIMIZEDMETRICS, sizeof old, &old, 0);
}

static void screen_mode(int width, int height)
{
    DEVMODEA mode, old;
    char label[32];
    LONG result;
    memset(&old, 0, sizeof old);
    old.dmSize = sizeof old;
    EnumDisplaySettingsA(0, ENUM_CURRENT_SETTINGS, &old);
    memset(&mode, 0, sizeof mode);
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = width;
    mode.dmPelsHeight = height;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT;
    result = ChangeDisplaySettingsA(&mode, 0);
    wsprintfA(label, "mode.%dx%d", width, height);
    if (result != DISP_CHANGE_SUCCESSFUL)
    {
        addf("%s=refused,%ld", label, result);
        flush();
        return;
    }
    Sleep(1500);
    metrics(label);
    cascade(label, 9);
    ChangeDisplaySettingsA(0, 0);
    Sleep(1500);
}

/* Under a shell, the programs it starts with the desktop make windows of
 * their own, and every one of the top level moves the counter on: wait
 * until the number of windows of the top level has stayed the same for four
 * seconds (one minute at most). */
static int counted;
static BOOL CALLBACK count_window(HWND h, LPARAM lp)
{
    (void)h, (void)lp;
    ++counted;
    return TRUE;
}
static void settle(void)
{
    int i, before = -1, still = 0;
    for (i = 0; i < 30 && !FindWindowA("Shell_TrayWnd", 0); ++i)
        Sleep(100);
    if (!FindWindowA("Shell_TrayWnd", 0))
        return;
    for (i = 0; i < 120 && still < 8; ++i)
    {
        counted = 0;
        EnumWindows(count_window, 0);
        still = counted == before ? still + 1 : 0;
        before = counted;
        Sleep(500);
    }
}

static void run(void)
{
    RECT work;
    HWND keep, owner;
    WNDCLASSA wc;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = procedure;
    wc.hInstance = instance;
    wc.lpszClassName = klass;
    RegisterClassA(&wc);
    wc.style = CS_BYTEALIGNCLIENT;
    wc.lpszClassName = aligned;
    RegisterClassA(&wc);

    settle();
    metrics("metrics");
    sync("sync");
    cascade("cascade", 8);

    sync(0);
    addf("xonly=");
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, 300, 200);
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, 300, 200);
    flush();
    sync(0);
    addf("cxonly=");
    make(WS_OVERLAPPEDWINDOW, 100, 50, DEF, DEF);
    make(WS_OVERLAPPEDWINDOW, 100, 50, DEF, 120);
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();
    sync(0);
    addf("yonly=");
    make(WS_OVERLAPPEDWINDOW, 100, DEF, 300, 200);
    make(WS_OVERLAPPEDWINDOW, DEF, 120, DEF, 130);
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();
    sync(0);
    addf("cyonly=");
    make(WS_OVERLAPPEDWINDOW, 100, 50, 300, DEF);
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();

    sync(0);
    keep = CreateWindowExA(0, klass, "parent", WS_OVERLAPPEDWINDOW, 10, 10, 300, 200, 0, 0, instance, 0);
    addf("popup=");
    make(WS_POPUP | WS_CAPTION, DEF, DEF, DEF, DEF);
    make(WS_POPUP, DEF, DEF, DEF, DEF);
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();
    addf("popupframe=");
    make(WS_POPUP | WS_CAPTION | WS_THICKFRAME, DEF, DEF, DEF, DEF);
    make(WS_POPUP | WS_CAPTION, DEF, 40, DEF, 50);
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();
    addf("child=");
    make_in(klass, WS_CHILD, DEF, DEF, DEF, DEF, keep, 0);
    make_in(klass, WS_CHILD, DEF, 30, DEF, 40, keep, 0);
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();
    sync(0);
    addf("styleless=");
    make(0, DEF, DEF, DEF, DEF);
    make(WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, DEF, DEF, DEF, DEF);
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();

    /* Which windows count: each followed by a default window. */
    sync(0);
    addf("count=");
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    owner = make(WS_OVERLAPPEDWINDOW | WS_VISIBLE, DEF, DEF, DEF, DEF);
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();
    sync(0);
    owner = CreateWindowExA(0, klass, "owner", WS_OVERLAPPEDWINDOW, 0, 0, 200, 100, 0, 0, instance, 0);
    addf("count.owned=");
    make_in(klass, WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF, owner, 0);
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();
    sync(0);
    addf("count.other=");
    make(WS_POPUP | WS_CAPTION, DEF, DEF, DEF, DEF);
    make_in(klass, WS_CHILD, DEF, DEF, DEF, DEF, keep, 0);
    make(WS_OVERLAPPEDWINDOW, 33, 44, 200, 100);
    make(WS_OVERLAPPEDWINDOW, 33, 44, DEF, DEF);
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();
    sync(0);
    addf("count.dialog=");
    {
        HWND box = CreateWindowExA(WS_EX_DLGMODALFRAME, "#32770", "box", WS_POPUP | WS_CAPTION, DEF, DEF, DEF,
                                   DEF, 0, 0, instance, 0);
        RECT r;
        if (box)
        {
            GetWindowRect(box, &r);
            addf("%d,%d,%d,%d", r.left, r.top, r.right - r.left, r.bottom - r.top);
            DestroyWindow(box);
        }
        else
            addf("none");
    }
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();
    DestroyWindow(owner);
    DestroyWindow(keep);

    /* The window at a place of its own when the next step would not fit. */
    SystemParametersInfoA(SPI_GETWORKAREA, 0, &work, 0);
    sync(0);
    addf("wrap=");
    {
        int i;
        for (i = 0; i < 4; ++i)
            make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
        make(WS_OVERLAPPEDWINDOW, 33, 44, 200, 100);
        make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    }
    flush();
    sync(0);
    addf("wrap.early=");
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    make(WS_OVERLAPPEDWINDOW, 33, 44, 200, 100);
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF);
    flush();

    /* Other work areas, among them one higher than wide. */
    work_area("work.small", work.left, work.top, work.right, (work.top + work.bottom) / 2 + 40);
    work_area("work.inset", work.left + 100, work.top + 50, work.right - 40, work.bottom - 30);
    work_area("work.upright", work.left, work.top, work.left + 300, work.bottom);
    work_area("work.top", work.left, work.top + 40, work.right, work.bottom);
    {
        RECT r = work;
        SystemParametersInfoA(SPI_SETWORKAREA, 0, &r, 0);
    }
    metrics("metrics.restored");

    arrange("arrange.topleft", ARW_TOPLEFT | ARW_HIDE, 0, 0, 0);
    arrange("arrange.bottomright", ARW_BOTTOMRIGHT | ARW_HIDE, 0, 0, 0);
    arrange("arrange.leftup", ARW_BOTTOMLEFT | ARW_UP | ARW_HIDE, 0, 0, 0);
    arrange("arrange.rightup", ARW_BOTTOMRIGHT | ARW_UP | ARW_HIDE, 0, 0, 0);
    arrange("arrange.gap", ARW_BOTTOMLEFT | ARW_HIDE, 120, 10, 30);
    metrics("metrics.arranged");

    cascade("align.plain", 4);
    sync(0);
    addf("align=");
    {
        int i;
        for (i = 0; i < 4; ++i)
            make_in(aligned, WS_OVERLAPPEDWINDOW, DEF, DEF, DEF, DEF, 0, 0);
    }
    flush();

    sync(0);
    addf("keep=");
    {
        int i;
        for (i = 0; i < 4; ++i)
            make(WS_OVERLAPPEDWINDOW, DEF, DEF, work.right - work.left - 40, work.bottom - work.top - 30);
    }
    make(WS_OVERLAPPEDWINDOW, DEF, DEF, work.right - work.left + 50, 60);
    flush();

    start("plain", 0, 0, 0, 0, 0);
    start("position", STARTF_USEPOSITION, 100, 80, 0, 0);
    start("size", STARTF_USESIZE, 0, 0, 300, 200);
    start("both", STARTF_USEPOSITION | STARTF_USESIZE, 100, 80, 300, 200);
    start("explicit", STARTF_USEPOSITION | STARTF_USESIZE, 100, 80, 300, 200);
    start("popup", STARTF_USEPOSITION | STARTF_USESIZE, 100, 80, 300, 200);
    start("xonly", STARTF_USEPOSITION | STARTF_USESIZE, 100, 80, 300, 200);
    start("far", STARTF_USEPOSITION | STARTF_USESIZE, 500, 400, 300, 200);

    screen_mode(800, 600);
    screen_mode(1024, 768);
    metrics("metrics.end");
}

void WINAPI mainCRTStartup(void)
{
    const char *command = GetCommandLineA(), *p;
    instance = GetModuleHandleA(0);
    for (p = command; *p; ++p)
        if (p[0] == ' ' && p[1] == 'c' && p[2] == 'h' && p[3] == 'i' && p[4] == 'l' && p[5] == 'd' && p[6] == ' ')
        {
            WNDCLASSA wc;
            memset(&wc, 0, sizeof wc);
            wc.lpfnWndProc = procedure;
            wc.hInstance = instance;
            wc.lpszClassName = klass;
            RegisterClassA(&wc);
            child(p + 7);
            ExitProcess(0);
        }
    CreateDirectoryA("C:\\DEFPOS", 0);
    out = CreateFileA("C:\\DEFPOS\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    run();
    put("done\r\n");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
        CloseHandle(serial);
    }
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    {
        HANDLE done = CreateFileA("C:\\DEFPOS\\DONE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        if (done != INVALID_HANDLE_VALUE)
            CloseHandle(done);
    }
    ExitProcess(0);
}
