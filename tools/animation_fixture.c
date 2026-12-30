/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The animations of "Animate windows, menus and lists"
   (tools/test_animation_host.py).

   ANIMATE.EXE switches the animations on (SPI_SETANIMATION and the menu
   animation of the preferences mask) and then off, and in each pass:

     - answers what DrawAnimatedRects answers for IDANI_OPEN, IDANI_CLOSE
       and IDANI_CAPTION and how long each takes;
     - samples the screen from a second thread while the caption flies from
       150,120-450,320 to 10,570-170,590: every change of the box that
       differs from the screen before, with its time;
     - samples the screen while TrackPopupMenu opens a menu of eight items
       at 310,210, and ends the menu with WM_CANCELMODE.

   C:\ANIMATE.TXT gets "pass on|off", "rects idani=N r=R took=MS" and
   "frame caption|menu t=MS box=L,T,R,B count=N" lines, the box inclusive,
   -1 when the screen is as before. */
#include <windows.h>
#include <stdarg.h>

#ifndef SPI_SETMENUANIMATION
#define SPI_SETMENUANIMATION 0x1003
#endif

static HANDLE out = INVALID_HANDLE_VALUE;
static HWND owner;
static volatile LONG stop;
static RECT area;
static const char *label;

static void say(const char *format, ...)
{
    char text[300];
    DWORD n;
    va_list list;
    va_start(list, format);
    wvsprintfA(text, format, list);
    va_end(list);
    lstrcatA(text, "\r\n");
    WriteFile(out, text, lstrlenA(text), &n, 0);
}
static void rest(DWORD ms)
{
    MSG m;
    DWORD until = GetTickCount() + ms;
    while ((long)(until - GetTickCount()) > 0)
    {
        /* The time may be over by now: a negative wait would never end. */
        long left = (long)(until - GetTickCount());
        MsgWaitForMultipleObjects(0, 0, FALSE, left > 0 ? left : 0, QS_ALLINPUT);
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    }
}
typedef struct { int w, h, stride; BYTE *bits; HBITMAP bmp; HDC dc; HGDIOBJ old; } Cap;
static int cap_init(Cap *c, int w, int h)
{
    BITMAPINFO info;
    ZeroMemory(&info, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = w;
    info.bmiHeader.biHeight = -h;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 24;
    c->w = w; c->h = h; c->stride = (w * 3 + 3) & ~3;
    c->dc = CreateCompatibleDC(0);
    c->bmp = CreateDIBSection(c->dc, &info, DIB_RGB_COLORS, (void **)&c->bits, 0, 0);
    if (!c->bmp || !c->bits) return 0;
    c->old = SelectObject(c->dc, c->bmp);
    return 1;
}
static void cap_free(Cap *c)
{
    SelectObject(c->dc, c->old);
    DeleteDC(c->dc);
    DeleteObject(c->bmp);
}
static void cap_take(Cap *c)
{
    HDC screen = GetDC(0);
    BitBlt(c->dc, 0, 0, c->w, c->h, screen, area.left, area.top, SRCCOPY);
    ReleaseDC(0, screen);
    GdiFlush();
}
static DWORD WINAPI sampler(LPVOID unused)
{
    Cap reference, frame;
    int w = area.right - area.left, h = area.bottom - area.top;
    RECT last = {-2, -2, -2, -2};
    DWORD start = GetTickCount();
    (void)unused;
    if (!cap_init(&reference, w, h) || !cap_init(&frame, w, h)) return 0;
    cap_take(&reference);
    while (!stop && GetTickCount() - start < 3000)
    {
        int x, y, count = 0;
        RECT box = {9999, 9999, -1, -1};
        cap_take(&frame);
        for (y = 0; y < h; ++y)
        {
            const BYTE *a = reference.bits + y * reference.stride, *b = frame.bits + y * frame.stride;
            for (x = 0; x < w; ++x, a += 3, b += 3)
                if (a[0] != b[0] || a[1] != b[1] || a[2] != b[2])
                {
                    ++count;
                    if (x < box.left) box.left = x;
                    if (y < box.top) box.top = y;
                    if (x > box.right) box.right = x;
                    if (y > box.bottom) box.bottom = y;
                }
        }
        if (!count) box.left = box.top = box.right = box.bottom = -1 - area.left;
        if (box.left != last.left || box.top != last.top || box.right != last.right || box.bottom != last.bottom)
        {
            say("frame %s t=%lu box=%ld,%ld,%ld,%ld count=%d", label, GetTickCount() - start,
                count ? box.left + area.left : -1, count ? box.top + area.top : -1,
                count ? box.right + area.left : -1, count ? box.bottom + area.top : -1, count);
            last = box;
        }
        Sleep(1);
    }
    cap_free(&reference);
    cap_free(&frame);
    return 0;
}
static HANDLE sample(const char *name, int l, int t, int r, int b)
{
    DWORD id;
    HANDLE thread;
    area.left = l; area.top = t; area.right = r; area.bottom = b;
    label = name;
    stop = 0;
    thread = CreateThread(0, 0, sampler, 0, 0, &id);
    Sleep(150);
    return thread;
}
static void finish(HANDLE thread)
{
    while (MsgWaitForMultipleObjects(1, &thread, FALSE, 50, QS_ALLINPUT) != WAIT_OBJECT_0)
    {
        MSG m;
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&m);
    }
    CloseHandle(thread);
}
static DWORD WINAPI cancel_later(LPVOID unused)
{
    HWND menu;
    int tries;
    (void)unused;
    Sleep(900);
    stop = 1;
    SendMessageA(owner, WM_CANCELMODE, 0, 0);
    for (tries = 0; tries < 20; ++tries)
    {
        Sleep(100);
        menu = FindWindowA("#32768", 0);
        if (!menu || !IsWindowVisible(menu)) break;
        SendMessageA(owner, WM_CANCELMODE, 0, 0);
    }
    return 0;
}
static LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    return DefWindowProcA(w, m, wp, lp);
}

void mainCRTStartup(void)
{
    WNDCLASSA k = {0};
    int pass, i;
    out = CreateFileA("C:\\ANIMATE.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    k.lpfnWndProc = procedure;
    k.hInstance = GetModuleHandleA(0);
    k.hCursor = LoadCursorA(0, IDC_ARROW);
    k.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    k.lpszClassName = "Animate";
    RegisterClassA(&k);
    owner = CreateWindowA("Animate", "Animate", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 480, 400, 0, 0, k.hInstance, 0);
    SetCursorPos(790, 590);
    rest(1000);
    for (pass = 1; pass >= 0; --pass)
    {
        ANIMATIONINFO info = {sizeof info, pass};
        RECT from = {150, 120, 450, 320}, to = {10, 570, 170, 590};
        HMENU popup = CreatePopupMenu();
        HANDLE thread, later;
        DWORD id;
        SystemParametersInfoA(SPI_SETANIMATION, sizeof info, &info, 0);
        SystemParametersInfoA(SPI_SETMENUANIMATION, 0, (void *)(INT_PTR)pass, 0);
        say("pass %s", pass ? "on" : "off");
        for (i = 1; i <= 3; ++i)
        {
            DWORD start = GetTickCount();
            int r = DrawAnimatedRects(owner, i, &from, &to);
            say("rects idani=%d r=%d took=%lu", i, r, GetTickCount() - start);
            rest(200);
        }
        thread = sample("caption", 0, 100, 470, 600);
        DrawAnimatedRects(owner, 3, &from, &to);
        rest(300);
        stop = 1;
        finish(thread);
        rest(300);
        for (i = 0; i < 8; ++i)
        {
            char text[24];
            wsprintfA(text, "Menu item number %d", i + 1);
            AppendMenuA(popup, MF_STRING, 100 + i, text);
        }
        SetForegroundWindow(owner);
        thread = sample("menu", 300, 200, 560, 420);
        later = CreateThread(0, 0, cancel_later, 0, 0, &id);
        TrackPopupMenu(popup, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD, 310, 210, 0, owner, 0);
        WaitForSingleObject(later, 5000);
        CloseHandle(later);
        finish(thread);
        DestroyMenu(popup);
        rest(300);
    }
    CloseHandle(out);
    ExitProcess(0);
}
