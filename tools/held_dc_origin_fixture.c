// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Andreas Horvath
// A DC the program holds, with an origin or a map mode of its own, while the
// visible region of its window changes. USER makes the region anew in device
// units; the origin of the program has no part in it.
// tools/test_held_dc_origin_host.py. One line per check in C:\HELDDC.TXT.
#include <windows.h>

static HWND board, cover;
static HANDLE file;
static HDC screen;
static int owned;

static void line(const char *text, int okay)
{
    char out[160];
    DWORD done;
    wsprintfA(out, "%s %s\r\n", okay ? "ok" : "FAIL", text);
    WriteFile(file, out, lstrlenA(out), &done, 0);
}
static void fill(HDC dc, int left, int top, int right, int bottom, COLORREF color)
{
    RECT r = {left, top, right, bottom};
    HBRUSH brush = CreateSolidBrush(color);
    FillRect(dc, &r, brush);
    DeleteObject(brush);
}
static LRESULT CALLBACK procedure(HWND h, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_ERASEBKGND) return 1;
    if (message == WM_PAINT)
    {
        PAINTSTRUCT paint;
        HDC dc = BeginPaint(h, &paint);
        // The own DC still has the map mode of the test.
        if (owned) fill(dc, -4000, -4000, 4000, 4000, RGB(0, 0, 255));
        else fill(dc, 0, 0, 2000, 2000, board && h != board ? RGB(255, 0, 0) : RGB(0, 128, 0));
        EndPaint(h, &paint);
        return 0;
    }
    return DefWindowProcA(h, message, wp, lp);
}
static HWND window(const char *name, UINT style, int x, int y, int width, int height)
{
    WNDCLASSA c = {0};
    HWND h;
    c.style = style;
    c.lpfnWndProc = procedure;
    c.hInstance = GetModuleHandleA(0);
    c.lpszClassName = name;
    RegisterClassA(&c);
    h = CreateWindowExA(WS_EX_TOPMOST, name, name, WS_POPUP | WS_VISIBLE, x, y, width, height, 0, 0, c.hInstance, 0);
    UpdateWindow(h);
    return h;
}
static int is(int x, int y, COLORREF color) { return GetPixel(screen, x, y) == color; }
// The cover is whole, and `color` stands right beside all four sides of it.
static int around(int left, int top, int right, int bottom, COLORREF color)
{
    const COLORREF red = RGB(255, 0, 0);
    return is(left, top, red) && is(right - 1, top, red) && is(left, bottom - 1, red) &&
           is(right - 1, bottom - 1, red) && is(left - 1, top, color) && is(left, top - 1, color) &&
           is(right, bottom - 1, color) && is(right - 1, bottom, color);
}

void WINAPI mainCRTStartup(void)
{
    HDC dc;
    HRGN region;
    RECT r;
    file = CreateFileA("C:\\HELDDC.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    screen = GetDC(0);
    board = window("HeldBoard", 0, 100, 100, 300, 200);
    dc = GetDC(board);
    SetViewportOrgEx(dc, 10, 14, 0);
    cover = window("HeldCover", 0, 160, 140, 100, 60);
    fill(dc, -10, -14, 290, 186, RGB(0, 0, 255));
    line("a window appears above a held DC with its viewport at 10,14", around(160, 140, 260, 200, RGB(0, 0, 255)));
    SetWindowPos(cover, 0, 200, 170, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    UpdateWindow(cover);
    fill(dc, -10, -14, 290, 186, RGB(255, 255, 0));
    line("the window above moves", around(200, 170, 300, 230, RGB(255, 255, 0)));
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, 1, 1, 0);
    SetViewportExtEx(dc, 2, 2, 0);
    SetWindowPos(cover, 0, 180, 150, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    UpdateWindow(cover);
    fill(dc, -5, -7, 145, 93, RGB(0, 255, 255));
    line("the same with two pixels for a logical unit", around(180, 150, 280, 210, RGB(0, 255, 255)));
    ReleaseDC(board, dc);

    // A region taken out of the DC (screen coordinates) stays out of it.
    fill(screen, 110, 110, 130, 130, RGB(0, 0, 0));
    region = CreateRectRgn(110, 110, 130, 130);
    dc = GetDCEx(board, region, DCX_CACHE | DCX_CLIPSIBLINGS | DCX_EXCLUDERGN);
    SetViewportOrgEx(dc, 10, 14, 0);
    SetWindowPos(cover, 0, 200, 170, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    UpdateWindow(cover);
    fill(dc, -10, -14, 290, 186, RGB(255, 0, 255));
    line("a region taken out with DCX_EXCLUDERGN stays in its place", is(110, 110, 0) && is(129, 129, 0) &&
         is(109, 110, RGB(255, 0, 255)) && is(130, 129, RGB(255, 0, 255)));
    ReleaseDC(board, dc);
    DestroyWindow(cover);
    DestroyWindow(board);
    board = 0;

    // CS_OWNDC keeps the map mode from paint to paint.
    board = window("HeldOwn", CS_OWNDC, 100, 100, 300, 200);
    dc = GetDC(board);
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, 1, 1, 0);
    SetViewportExtEx(dc, 2, 2, 0);
    SetViewportOrgEx(dc, 30, 20, 0);
    ReleaseDC(board, dc);
    owned = 1;
    SetRect(&r, 40, 50, 80, 90);
    InvalidateRect(board, &r, FALSE);
    UpdateWindow(board);
    line("BeginPaint of an own DC with a map mode paints the update region",
         is(140, 150, RGB(0, 0, 255)) && is(179, 189, RGB(0, 0, 255)) && is(139, 150, RGB(0, 128, 0)) &&
         is(140, 149, RGB(0, 128, 0)) && is(180, 189, RGB(0, 128, 0)) && is(179, 190, RGB(0, 128, 0)));
    line("end", 1);
    CloseHandle(file);
    ExitProcess(0);
}
