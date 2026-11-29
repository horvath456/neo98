/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The tooltip of the Start button and the open Start menu
 * (tools/test_start_tip_host.py).
 *
 * The program moves the pointer onto the Start button with mouse_event and
 * waits until the tooltip has had time to appear, then presses the button,
 * and writes after each step how many tooltip windows are visible, how
 * many of them touch the Start button's corner of the screen, and whether
 * the Start menu (the visible BaseBar window, or a #32768 menu on Windows 95)
 * is open:
 *
 *   NAME=tips,close_by,menu
 *   NAME.tip=drawn,class,left,top,width,height
 *
 * The second line is there for a visible tip at the button: whether its
 * colour shows on the screen at most points of it, and which window
 * WindowFromPoint finds at its middle.
 *
 *   hover   two seconds over the button
 *   open    one second after the press
 *   later   two seconds after that
 *   closed  after Esc closed the menu
 *   quick, quick.later
 *           one and three seconds after a press that came at once, with the
 *           pointer just on the button
 *
 * Every line goes into C:\STARTTIP\RESULT.TXT and to COM1, the last
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 * C:\STARTTIP\DONE.TXT marks the end.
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
static void line(const char *text)
{
    DWORD n;
    char row[300];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}

static RECT button;
static int tips, close_by, menu;
static HWND tip;
static BOOL CALLBACK top(HWND h, LPARAM lp)
{
    char name[64];
    RECT r;
    (void)lp;
    if (!IsWindowVisible(h))
        return TRUE;
    GetClassNameA(h, name, sizeof name);
    GetWindowRect(h, &r);
    if (!lstrcmpiA(name, "tooltips_class32"))
    {
        ++tips;
        /* A tip of the Start button stands at its corner of the screen. */
        if (r.left < button.right + 40 && r.bottom > button.top - 60)
        {
            ++close_by;
            tip = h;
        }
    }
    if (!lstrcmpiA(name, "BaseBar") || !lstrcmpA(name, "#32768"))
        ++menu;
    return TRUE;
}
/* Whether the tip is on the screen: the share of a grid of its points that
   shows the colour of tooltips (COLOR_INFOBK) there, in percent, and the
   class of the window WindowFromPoint finds at its middle. */
static void seen(const char *name)
{
    char text[200], klass[64] = "none";
    RECT r;
    HDC screen = GetDC(0);
    const COLORREF back = GetSysColor(COLOR_INFOBK);
    int x, y, hits = 0, points = 0;
    POINT middle;
    HWND at;
    GetWindowRect(tip, &r);
    for (y = 1; y < 4; ++y)
        for (x = 1; x < 8; ++x)
        {
            ++points;
        {
            /* Within a few steps of each channel: a display of 16 bits per
               pixel rounds the colour. */
            const COLORREF at = GetPixel(screen, r.left + (r.right - r.left) * x / 8, r.top + (r.bottom - r.top) * y / 4);
            const int red = GetRValue(at) - GetRValue(back), green = GetGValue(at) - GetGValue(back),
                      blue = GetBValue(at) - GetBValue(back);
            if (red * red + green * green + blue * blue <= 3 * 16 * 16)
                ++hits;
        }
        }
    ReleaseDC(0, screen);
    middle.x = (r.left + r.right) / 2;
    middle.y = (r.top + r.bottom) / 2;
    at = WindowFromPoint(middle);
    if (at)
        GetClassNameA(at, klass, sizeof klass);
    wsprintfA(text, "%s.tip=%d,%s,%d,%d,%d,%d", name, hits * 100 / points >= 50, klass, r.left, r.top,
              r.right - r.left, r.bottom - r.top);
    line(text);
}
static void report(const char *name)
{
    char text[100];
    tips = close_by = menu = 0;
    tip = 0;
    EnumWindows(top, 0);
    wsprintfA(text, "%s=%d,%d,%d", name, tips, close_by, menu);
    line(text);
    if (tip)
        seen(name);
}

void mainCRTStartup(void)
{
    HWND tray, start;
    int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN), x, y;
    char text[100];
    CreateDirectoryA("C:\\STARTTIP", 0);
    out = CreateFileA("C:\\STARTTIP\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    tray = FindWindowA("Shell_TrayWnd", 0);
    start = FindWindowExA(tray, 0, "Button", 0);
    GetWindowRect(start, &button);
    wsprintfA(text, "button=%d,%d", tray != 0, start != 0);
    line(text);
    x = (button.left + button.right) / 2;
    y = (button.top + button.bottom) / 2;
    /* First somewhere else, so that the pointer comes onto the button. */
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, 32768, 32768, 0, 0);
    Sleep(500);
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, ((x - 3) * 65536 + w / 2) / w, (y * 65536 + h / 2) / h, 0, 0);
    Sleep(100);
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, (x * 65536 + w / 2) / w, (y * 65536 + h / 2) / h, 0, 0);
    Sleep(2000);
    report("hover");
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    Sleep(100);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    Sleep(1000);
    report("open");
    Sleep(2000);
    report("later");
    keybd_event(VK_ESCAPE, 1, 0, 0);
    keybd_event(VK_ESCAPE, 1, KEYEVENTF_KEYUP, 0);
    Sleep(300);
    keybd_event(VK_ESCAPE, 1, 0, 0);
    keybd_event(VK_ESCAPE, 1, KEYEVENTF_KEYUP, 0);
    Sleep(1000);
    report("closed");
    /* Away again, and onto the button with a press at once: the tip has
       not shown yet when the menu opens. */
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, 32768, 32768, 0, 0);
    Sleep(2000);
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, (x * 65536 + w / 2) / w, (y * 65536 + h / 2) / h, 0, 0);
    Sleep(100);
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    Sleep(100);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    Sleep(1000);
    report("quick");
    Sleep(2000);
    report("quick.later");
    keybd_event(VK_ESCAPE, 1, 0, 0);
    keybd_event(VK_ESCAPE, 1, KEYEVENTF_KEYUP, 0);
    Sleep(300);
    keybd_event(VK_ESCAPE, 1, 0, 0);
    keybd_event(VK_ESCAPE, 1, KEYEVENTF_KEYUP, 0);
    Sleep(1000);
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, 32768, 32768, 0, 0);
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    /* The end, for a host that waits for it. */
    CloseHandle(CreateFileA("C:\\STARTTIP\\DONE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    ExitProcess(0);
}
