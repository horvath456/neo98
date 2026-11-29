/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * A hook of the session that opens the system menu of the MS-DOS window
 * with TrackPopupMenu in the window's own process, as a shell's hook does
 * it (tools/dos_menu_keys_fixture.c, tools/test_dos_menu_keys_host.py).
 * WH_GETMESSAGE sees the message "MeasDosMenu" posted to the window, opens
 * the menu there (TPM_RETURNCMD), writes the command it returned into
 * C:\MENUHK.TXT and lets the message pass as WM_NULL.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HINSTANCE self;
static HHOOK getmsg;

static void note(const char *text)
{
    DWORD n;
    HANDLE f = CreateFileA("C:\\MENUHK.TXT", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_ALWAYS, 0, 0);
    if (f == INVALID_HANDLE_VALUE)
        return;
    SetFilePointer(f, 0, 0, FILE_END);
    WriteFile(f, text, lstrlenA(text), &n, 0);
    CloseHandle(f);
}

__declspec(dllexport) LRESULT CALLBACK GetMsgProc(int code, WPARAM w, LPARAM l)
{
    static UINT message;
    MSG *m = (MSG *)l;
    if (!message)
        message = RegisterWindowMessageA("MeasDosMenu");
    if (code >= 0 && w == PM_REMOVE && m && m->message == message && m->hwnd)
    {
        char text[64];
        HWND h = m->hwnd;
        UINT chosen;
        m->message = WM_NULL;
        chosen = (UINT)TrackPopupMenu(GetSystemMenu(h, FALSE), TPM_RETURNCMD, 40, 60, 0, h, 0);
        wsprintfA(text, "menu=%x\r\n", chosen);
        note(text);
    }
    return CallNextHookEx(getmsg, code, w, l);
}

__declspec(dllexport) void Install(void)
{
    getmsg = SetWindowsHookExA(WH_GETMESSAGE, GetMsgProc, self, 0);
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID unused)
{
    (void)unused;
    if (reason == DLL_PROCESS_ATTACH)
        self = h;
    return TRUE;
}
