/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * A caption repainted under a CS_SAVEBITS popup (tools/test_savebits_caption_host.py).
 * The window "A" is active; a popup with CS_SAVEBITS covers part of its
 * caption without taking the activation (the Start menu dropping from a
 * taskbar at the top of the screen over a window). Then the window "C"
 * takes the activation, so A paints its caption inactive, clipped by the
 * popup, and the popup goes. Its saved pixels show A's caption as it was
 * when the popup came, active; Windows 98 drops them where A has painted
 * since, and A's caption is inactive also where the popup was.
 *
 * C's title says how far it is: "shown", "inactive", "hidden" (a new title
 * on A would paint its caption anew, under the popup as well).
 */
#include <windows.h>

static HWND a, c, popup;
static int stage;

static LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_TIMER && w == a)
    {
        ++stage;
        if (stage == 1)
        {
            SetWindowPos(popup, HWND_TOPMOST, 100, 30, 220, 120, SWP_NOACTIVATE | SWP_SHOWWINDOW);
            SetWindowTextA(c, "shown");
        }
        else if (stage == 2)
        {
            SetForegroundWindow(c);
            SetWindowTextA(c, "inactive");
        }
        else if (stage == 3)
        {
            ShowWindow(popup, SW_HIDE);
            SetWindowTextA(c, "hidden");
            KillTimer(a, 1);
        }
        return 0;
    }
    if (m == WM_PAINT && w == popup)
    {
        PAINTSTRUCT p;
        HDC dc = BeginPaint(w, &p);
        RECT r;
        GetClientRect(w, &r);
        FillRect(dc, &r, (HBRUSH)GetStockObject(WHITE_BRUSH));
        EndPaint(w, &p);
        return 0;
    }
    if (m == WM_DESTROY && w == a)
    {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(w, m, wp, lp);
}

void mainCRTStartup(void)
{
    WNDCLASSA k = {0};
    MSG m;
    k.lpfnWndProc = procedure;
    k.hInstance = GetModuleHandleA(0);
    k.hCursor = LoadCursorA(0, (LPCSTR)IDC_ARROW);
    k.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    k.lpszClassName = "SAVEBITS_CAPTION";
    RegisterClassA(&k);
    k.style = CS_SAVEBITS;
    k.lpszClassName = "SAVEBITS_CAPTION_POPUP";
    RegisterClassA(&k);
    c = CreateWindowExA(0, "SAVEBITS_CAPTION", "other", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 480, 360, 260, 160, 0, 0,
                        k.hInstance, 0);
    a = CreateWindowExA(0, "SAVEBITS_CAPTION", "start", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 400, 260, 0, 0,
                        k.hInstance, 0);
    popup = CreateWindowExA(WS_EX_TOOLWINDOW, "SAVEBITS_CAPTION_POPUP", "", WS_POPUP | WS_BORDER, 100, 30, 220, 120, 0,
                            0, k.hInstance, 0);
    SetForegroundWindow(a);
    SetTimer(a, 1, 1500, 0);
    while (GetMessageA(&m, 0, 0, 0) > 0)
    {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    ExitProcess(0);
}
