/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A window that writes down the keys it gets: C:\KEYS.TXT has a line for each
   WM_KEYDOWN (d), WM_KEYUP (u) and WM_CHAR (c) with the key or the character
   and, for the first two, the scan code with 100h for an extended key. Escape
   ends it. tools/test_send_keys_host.py */
#include <windows.h>

static char text[4096];
static int length;

static LRESULT CALLBACK procedure(HWND hwnd, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_KEYDOWN && wp == VK_ESCAPE)
    {
        DWORD written = 0;
        HANDLE file = CreateFileA("C:\\KEYS.TXT", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
        WriteFile(file, text, length, &written, NULL);
        CloseHandle(file);
        DestroyWindow(hwnd);
        return 0;
    }
    if ((message == WM_KEYDOWN || message == WM_KEYUP) && length < 4000)
        length += wsprintfA(text + length, "%c%x/%x\r\n", message == WM_KEYDOWN ? 'd' : 'u', wp, (lp >> 16) & 0x1ff);
    if (message == WM_CHAR && length < 4000)
        length += wsprintfA(text + length, "c%x\r\n", wp);
    if (message == WM_DESTROY)
    {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(hwnd, message, wp, lp);
}

void mainCRTStartup(void)
{
    WNDCLASSA wc = {0};
    wc.lpfnWndProc = procedure;
    wc.hInstance = GetModuleHandleA(NULL);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "SendKeys";
    RegisterClassA(&wc);
    HWND hwnd = CreateWindowA("SendKeys", "SendKeys", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 300, 200, NULL, NULL,
                              wc.hInstance, NULL);
    SetFocus(hwnd);
    MSG msg;
    while (GetMessageA(&msg, NULL, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    ExitProcess(0);
}
