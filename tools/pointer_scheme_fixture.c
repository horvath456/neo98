/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The pointer scheme of the Mouse applet (tools/test_pointer_scheme_host.py).

   POINTER.EXE opens the window "PointerScheme" at 0,0, 400 by 300. Its left
   half has the class cursor, LoadCursor(NULL, IDC_ARROW); its right half is
   a child window that sets LoadCursor(NULL, IDC_WAIT) on WM_SETCURSOR. Both
   handles are loaded
   once, before anything changes, so the pointer shows the scheme through
   the handles a program already holds. Keys:

     S  stores Arrow = C:\RED.CUR and Wait = C:\TWO.ANI under
        HKCU\Control Panel\Cursors and calls SPI_SETCURSORS with
        SPIF_SENDCHANGE, as the Pointers page does
     Y  SetSystemCursor(LoadCursorFromFile("C:\YELLOW.CUR"), OCR_NORMAL)
     R  deletes both values and calls SPI_SETCURSORS: the originals again
     Q  ends the program

   After each key the title says what happened: "PointerScheme S r=1
   changes=1 action=87 same=1" (the answer, the WM_SETTINGCHANGE that came
   and its wParam, whether LoadCursor still hands out the handles loaded at
   the start and GetCursor answers one of them). C:\POINTER.TXT gets the same
   lines, and after each of them, and once at the start, what DrawIconEx
   draws for those handles: "drawn S arrow=ff0000 wait1=0000ff", the pixel
   at 5,5 of the arrow and of step 1 of the wait cursor. On Windows 98 the
   handles draw the cursors of the scheme. */
#include <windows.h>

#ifndef SPI_SETCURSORS
#define SPI_SETCURSORS 87
#endif

static HCURSOR arrow, wait;
static int changes, action;
static HANDLE out = INVALID_HANDLE_VALUE;

static void note(HWND window, const char *text)
{
    DWORD n;
    SetWindowTextA(window, text);
    WriteFile(out, text, lstrlenA(text), &n, 0);
    WriteFile(out, "\r\n", 2, &n, 0);
}
static void store(const char *name, const char *value)
{
    HKEY key;
    if (RegCreateKeyA(HKEY_CURRENT_USER, "Control Panel\\Cursors", &key)) return;
    if (value) RegSetValueExA(key, name, 0, REG_SZ, (const BYTE *)value, lstrlenA(value) + 1);
    else RegDeleteValueA(key, name);
    RegCloseKey(key);
}
/* What DrawIconEx makes of the arrow handle loaded at the start, on grey:
   the pixel at 5,5 as rrggbb, and of the wait handle at step 1. */
static void drawn(char key)
{
    HDC screen = GetDC(0), dc = CreateCompatibleDC(screen);
    HBITMAP bitmap = CreateCompatibleBitmap(screen, 32, 32);
    HGDIOBJ old = SelectObject(dc, bitmap);
    RECT all = {0, 0, 32, 32};
    COLORREF a, w;
    char text[80];
    DWORD n;
    FillRect(dc, &all, (HBRUSH)GetStockObject(GRAY_BRUSH));
    DrawIconEx(dc, 0, 0, arrow, 0, 0, 0, 0, DI_NORMAL);
    a = GetPixel(dc, 5, 5);
    FillRect(dc, &all, (HBRUSH)GetStockObject(GRAY_BRUSH));
    DrawIconEx(dc, 0, 0, wait, 0, 0, 1, 0, DI_NORMAL);
    w = GetPixel(dc, 5, 5);
    wsprintfA(text, "drawn %c arrow=%02x%02x%02x wait1=%02x%02x%02x\r\n", key, GetRValue(a), GetGValue(a),
              GetBValue(a), GetRValue(w), GetGValue(w), GetBValue(w));
    WriteFile(out, text, lstrlenA(text), &n, 0);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(0, screen);
}
static void answer(HWND window, char key, int result)
{
    char text[120];
    HCURSOR shown = GetCursor();
    wsprintfA(text, "PointerScheme %c r=%d changes=%d action=%d same=%d", key, result, changes, action,
              LoadCursorA(0, IDC_ARROW) == arrow && LoadCursorA(0, IDC_WAIT) == wait &&
                  (shown == arrow || shown == wait));
    note(window, text);
    drawn(key);
}
static LRESULT CALLBACK busy(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_SETCURSOR && LOWORD(lp) == HTCLIENT)
    {
        SetCursor(wait);
        return TRUE;
    }
    return DefWindowProcA(window, message, wp, lp);
}
static LRESULT CALLBACK procedure(HWND window, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_SETTINGCHANGE)
    {
        ++changes;
        action = (int)wp;
    }
    if (message == WM_CHAR)
    {
        int result = -1;
        changes = action = 0;
        switch (wp | 0x20)
        {
        case 's':
            store("Arrow", "C:\\RED.CUR");
            store("Wait", "C:\\TWO.ANI");
            result = SystemParametersInfoA(SPI_SETCURSORS, 0, 0, SPIF_SENDCHANGE);
            break;
        case 'y':
            result = SetSystemCursor(LoadCursorFromFileA("C:\\YELLOW.CUR"), 32512);
            break;
        case 'r':
            store("Arrow", 0);
            store("Wait", 0);
            result = SystemParametersInfoA(SPI_SETCURSORS, 0, 0, SPIF_SENDCHANGE);
            break;
        case 'q':
            DestroyWindow(window);
            return 0;
        default:
            return 0;
        }
        answer(window, (char)(wp & ~0x20), result);
        return 0;
    }
    if (message == WM_DESTROY)
    {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(window, message, wp, lp);
}

void mainCRTStartup(void)
{
    WNDCLASSA k = {0};
    MSG m;
    HWND window;
    out = CreateFileA("C:\\POINTER.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    arrow = LoadCursorA(0, IDC_ARROW);
    wait = LoadCursorA(0, IDC_WAIT);
    drawn('-');
    k.lpfnWndProc = procedure;
    k.hInstance = GetModuleHandleA(0);
    k.hCursor = arrow;
    k.hbrBackground = (HBRUSH)GetStockObject(GRAY_BRUSH);
    k.lpszClassName = "PointerScheme";
    RegisterClassA(&k);
    k.lpfnWndProc = busy;
    k.lpszClassName = "PointerSchemeBusy";
    RegisterClassA(&k);
    window = CreateWindowA("PointerScheme", "PointerScheme ready", WS_POPUP | WS_VISIBLE, 0, 0, 400, 300, 0, 0,
                           k.hInstance, 0);
    CreateWindowA("PointerSchemeBusy", "", WS_CHILD | WS_VISIBLE, 200, 0, 200, 300, window, 0, k.hInstance, 0);
    SetForegroundWindow(window);
    SetFocus(window);
    while (GetMessageA(&m, 0, 0, 0) > 0)
    {
        TranslateMessage(&m);
        DispatchMessageA(&m);
    }
    CloseHandle(out);
    ExitProcess(0);
}
