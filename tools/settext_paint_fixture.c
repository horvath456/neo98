/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SetWindowText and WM_PAINT (tools/test_settext_paint_host.py,
   docs/USER-TIMERS.md).

   Explorer's tray clock is a child window without a frame. Each minute its
   timer sets its text (SetWindowTextA), draws through GetDC and sets the
   timer for the next minute; a WM_PAINT whose BeginPaint clips everything
   makes it kill that timer (a hidden clock does not tick). Windows 98 sends
   no WM_PAINT for the text of a window that shows no text in a frame.

   This program makes such a child, lets its first paint pass, then sets its
   text ten times, 100 ms apart, while it reads its messages, and counts the
   WM_PAINTs it gets and those whose clip box is empty; the same for a
   framed child with WS_BORDER and for the top-level window with a caption
   they are in. Prints SETTEXT PAINT plain=N,EMPTY framed=N,EMPTY
   caption=N,EMPTY with OutputDebugStringA and into C:\SETTEXT.TXT. */
#include <windows.h>

static int paints[3], empty[3];
static HWND plain, framed, top;

static LRESULT CALLBACK child(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_PAINT)
    {
        PAINTSTRUCT ps; RECT box; HDC dc = BeginPaint(h, &ps); int which = h == plain ? 0 : h == framed ? 1 : 2;
        ++paints[which];
        if (GetClipBox(dc, &box) == NULLREGION) ++empty[which];
        EndPaint(h, &ps);
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

static void pump(DWORD milliseconds)
{
    MSG m; DWORD end = GetTickCount() + milliseconds;
    while ((LONG)(GetTickCount() - end) < 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE)) { TranslateMessage(&m); DispatchMessageA(&m); }
        Sleep(10);
    }
}

void mainCRTStartup(void)
{
    WNDCLASSA c; int i; char text[200]; DWORD n; HANDLE f;
    ZeroMemory(&c, sizeof c); c.lpfnWndProc = child; c.lpszClassName = "STCHILD";
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1); c.hCursor = LoadCursorA(0, IDC_ARROW); RegisterClassA(&c);
    c.lpszClassName = "STTOP"; RegisterClassA(&c);
    top = CreateWindowA("STTOP", "SetWindowText", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 300, 160, 0, 0, 0, 0);
    plain = CreateWindowA("STCHILD", "1:00 PM", WS_CHILD | WS_VISIBLE | WS_CLIPSIBLINGS, 10, 10, 61, 20, top, 0, 0, 0);
    framed = CreateWindowA("STCHILD", "1:00 PM", WS_CHILD | WS_VISIBLE | WS_BORDER, 10, 50, 61, 20, top, 0, 0, 0);
    UpdateWindow(top);
    pump(1500);
    for (i = 0; i < 3; ++i) paints[i] = empty[i] = 0;
    for (i = 0; i < 10; ++i)
    {
        wsprintfA(text, "1:%02d PM", i + 1);
        SetWindowTextA(plain, text);
        SetWindowTextA(framed, text);
        SetWindowTextA(top, text);
        pump(100);
    }
    pump(500);
    wsprintfA(text, "SETTEXT PAINT plain=%d,%d framed=%d,%d caption=%d,%d", paints[0], empty[0], paints[1], empty[1], paints[2], empty[2]);
    OutputDebugStringA(text);
    f = CreateFileA("C:\\SETTEXT.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(f, text, lstrlenA(text), &n, 0); CloseHandle(f);
    ExitProcess(0);
}
