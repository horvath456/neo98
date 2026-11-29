/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The update regions a top-level window leaves when it is destroyed over a
 * window with a child that has a child of its own, the scene of
 * tools/test_exposed_child_native.cpp: a root popup at 50,50 (260x220), its
 * child at 20,20 (180x150), with WS_CLIPCHILDREN or without, and that one's
 * child at 20,20 (100x50); the covering popup at 80,80 (130x80). The windows
 * (topmost) are painted and validated first, then the cover is destroyed and, before
 * any message is dispatched, each window says whether the screen point
 * 110,110 (inside the innermost child) and 55,55 (the root alone, outside the
 * cover) are in its update region.
 *
 * One line per scene: "clip=C root=R parent=P child=K root55=O". The lines go
 * to COM1, the last is MEASURE_DONE: the program measures the real Windows
 * under QEMU, as the first program after the start of Windows.
 */
#include <windows.h>

static HANDLE serial = INVALID_HANDLE_VALUE;
static void put(const char *s)
{
    DWORD n;
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, s, lstrlenA(s), &n, 0);
}

static void pump(void)
{
    MSG msg;
    while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
        DispatchMessageA(&msg);
}

void *memset(void *to, int value, unsigned count)
{
    unsigned char *p = to;
    while (count--)
        *p++ = (unsigned char)value;
    return to;
}

static int debt(HWND h, int x, int y)
{
    HRGN region = CreateRectRgn(0, 0, 0, 0);
    POINT p;
    int in;
    p.x = x;
    p.y = y;
    GetUpdateRgn(h, region, FALSE);
    ScreenToClient(h, &p);
    in = PtInRegion(region, p.x, p.y) ? 1 : 0;
    DeleteObject(region);
    return in;
}

static HWND window(HWND owner, int x, int y, int w, int h, DWORD extra)
{
    /* Topmost: no window of the shell (the Welcome box of the first
     * logon) may cover the scene. */
    return CreateWindowExA(owner ? 0 : WS_EX_TOPMOST, "Exposure", "", (owner ? WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS : WS_POPUP | WS_VISIBLE) | extra,
                           x, y, w, h, owner, 0, GetModuleHandleA(0), 0);
}

static void scene(int clip)
{
    char line[128];
    HWND root = window(0, 50, 50, 260, 220, 0);
    HWND parent = window(root, 20, 20, 180, 150, clip ? WS_CLIPCHILDREN : 0);
    HWND child = window(parent, 20, 20, 100, 50, 0);
    HWND cover;
    UpdateWindow(root);
    pump();
    cover = window(0, 80, 80, 130, 80, 0);
    UpdateWindow(cover);
    pump();
    ValidateRect(root, 0);
    ValidateRect(parent, 0);
    ValidateRect(child, 0);
    DestroyWindow(cover);
    wsprintfA(line, "clip=%d root=%d parent=%d child=%d root55=%d\r\n", clip, debt(root, 110, 110),
              debt(parent, 110, 110), debt(child, 110, 110), debt(root, 55, 55));
    put(line);
    DestroyWindow(root);
    pump();
}

void mainCRTStartup(void)
{
    WNDCLASSA wc;
    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = DefWindowProcA;
    wc.hInstance = GetModuleHandleA(0);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "Exposure";
    RegisterClassA(&wc);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    /* Let the shell finish its start before the scenes. */
    Sleep(5000);
    pump();
    scene(0);
    scene(1);
    put("MEASURE_DONE\r\n");
    ExitProcess(0);
}
