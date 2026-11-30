/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * C:\SIZEHK.DLL of tools/dos_window_fixture.c: a hook of every thread that
 * writes the sizes WINOLDAP's MS-DOS windows (class "tty") are asked for and
 * take into C:\SIZEHK.TXT, one line a message: "b" before the window's
 * procedure, "a" after it, the message, and its rectangle
 * (WM_WINDOWPOSCHANGING and WM_WINDOWPOSCHANGED: flags, place and size;
 * WM_SIZING: the edge and the rectangle; WM_GETMINMAXINFO: the largest size
 * and the tracking limits; WM_SIZE: the client size). Install() sets the
 * hooks; the DLL is loaded into each thread they run in. Built for a
 * measurement as the other fixtures are, as a DLL:
 *
 *   i686-w64-mingw32-gcc -Os -march=pentium -mno-sse -mno-mmx -ffreestanding
 *       -fno-builtin -nostartfiles -nostdlib -shared -Wl,-e,_DllMain@12
 *       tools/dos_size_hook_fixture.c -luser32 -lkernel32 -o SIZEHK.DLL
 */
#include <windows.h>

static HINSTANCE self;
static HHOOK before, after;

static int put(char *to, const char *text)
{
    int n = 0;
    while (text[n])
    {
        to[n] = text[n];
        ++n;
    }
    return n;
}
static void note(char when, HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    char klass[8], text[160];
    int n = 0;
    HANDLE f;
    DWORD done;
    if (m != WM_WINDOWPOSCHANGING && m != WM_WINDOWPOSCHANGED && m != WM_SIZING && m != WM_GETMINMAXINFO &&
        m != WM_SIZE && m != WM_ENTERSIZEMOVE && m != WM_EXITSIZEMOVE)
        return;
    if (!GetClassNameA(w, klass, sizeof klass) || lstrcmpA(klass, "tty"))
        return;
    n += wsprintfA(text + n, "%c %04x", when, m);
    if ((m == WM_WINDOWPOSCHANGING || m == WM_WINDOWPOSCHANGED) && lp)
    {
        const WINDOWPOS *p = (const WINDOWPOS *)lp;
        n += wsprintfA(text + n, " f%x %d,%d %dx%d", p->flags, p->x, p->y, p->cx, p->cy);
    }
    else if (m == WM_SIZING && lp)
    {
        const RECT *r = (const RECT *)lp;
        n += wsprintfA(text + n, " e%d %d,%d %dx%d", (int)wp, r->left, r->top, r->right - r->left, r->bottom - r->top);
    }
    else if (m == WM_GETMINMAXINFO && lp)
    {
        const MINMAXINFO *i = (const MINMAXINFO *)lp;
        n += wsprintfA(text + n, " max %dx%d at %d,%d track %dx%d-%dx%d", i->ptMaxSize.x, i->ptMaxSize.y,
                       i->ptMaxPosition.x, i->ptMaxPosition.y, i->ptMinTrackSize.x, i->ptMinTrackSize.y,
                       i->ptMaxTrackSize.x, i->ptMaxTrackSize.y);
    }
    else if (m == WM_SIZE)
        n += wsprintfA(text + n, " t%d %dx%d", (int)wp, LOWORD(lp), HIWORD(lp));
    n += put(text + n, "\r\n");
    f = CreateFileA("C:\\SIZEHK.TXT", GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_ALWAYS, 0, 0);
    if (f == INVALID_HANDLE_VALUE)
        return;
    SetFilePointer(f, 0, 0, FILE_END);
    WriteFile(f, text, n, &done, 0);
    CloseHandle(f);
}
static LRESULT CALLBACK hook_before(int code, WPARAM wp, LPARAM lp)
{
    if (code >= 0)
    {
        const CWPSTRUCT *c = (const CWPSTRUCT *)lp;
        note('b', c->hwnd, c->message, c->wParam, c->lParam);
    }
    return CallNextHookEx(before, code, wp, lp);
}
static LRESULT CALLBACK hook_after(int code, WPARAM wp, LPARAM lp)
{
    if (code >= 0)
    {
        const CWPRETSTRUCT *c = (const CWPRETSTRUCT *)lp;
        note('a', c->hwnd, c->message, c->wParam, c->lParam);
    }
    return CallNextHookEx(after, code, wp, lp);
}
__declspec(dllexport) void Install(void)
{
    before = SetWindowsHookExA(WH_CALLWNDPROC, hook_before, self, 0);
    after = SetWindowsHookExA(WH_CALLWNDPROCRET, hook_after, self, 0);
}
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID unused)
{
    (void)unused;
    if (reason == DLL_PROCESS_ATTACH)
        self = instance;
    return TRUE;
}
