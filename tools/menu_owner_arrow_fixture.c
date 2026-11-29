/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A popup menu with owner-drawn items that open submenus
   (tools/test_menu_owner_arrow_host.py).

   MENUARROW.EXE opens the window "MenuArrow" and, on a key, TrackPopupMenu
   at 200,150 with four items, the same as the measurement in Windows 98:

     an owner-drawn item with a submenu, 120 by 22, which the owner fills
     with teal (0,128,128) and nothing else
     "Plain item"
     "Text submenu", an item with a submenu
     an owner-drawn item with a submenu, greyed, filled with teal too

   Keys: M opens the menu; while it is open the test presses Down, which
   selects the first item, and Escape. G sets COLOR_MENU, COLOR_3DFACE and
   COLOR_3DLIGHT to green, blue and red first, so the frame of the popup
   shows which colour each ring has. C opens the menu and has a second
   thread send WM_CANCELMODE to the owner after a second; the title then
   says "MenuArrow cancel returned=N exitloops=N". Q ends the program.

   C:\MENUARROW.TXT gets one line per WM_DRAWITEM: the item, its state and
   the text and background colours USER put into the DC, and the window
   and client rectangles of the popup ("popup L,T,R,B client X,Y"). */
#include <windows.h>

static HWND owner;
static HANDLE out = INVALID_HANDLE_VALUE;
static int exit_loops;

static void line(const char *text)
{
    DWORD n;
    WriteFile(out, text, lstrlenA(text), &n, 0);
    WriteFile(out, "\r\n", 2, &n, 0);
}
static DWORD WINAPI cancel_later(LPVOID unused)
{
    (void)unused;
    Sleep(1000);
    SendMessageA(owner, WM_CANCELMODE, 0, 0);
    return 0;
}
static HMENU popup_menu(void)
{
    HMENU popup = CreatePopupMenu(), sub = CreatePopupMenu(), sub2 = CreatePopupMenu(), sub3 = CreatePopupMenu();
    AppendMenuA(sub, MF_STRING, 10, "Inside");
    AppendMenuA(sub2, MF_STRING, 12, "Inside two");
    AppendMenuA(sub3, MF_STRING, 14, "Inside three");
    AppendMenuA(popup, MF_OWNERDRAW | MF_POPUP, (UINT_PTR)sub, (LPCSTR)1);
    AppendMenuA(popup, MF_STRING, 11, "Plain item");
    AppendMenuA(popup, MF_STRING | MF_POPUP, (UINT_PTR)sub2, "Text submenu");
    AppendMenuA(popup, MF_OWNERDRAW | MF_POPUP | MF_GRAYED, (UINT_PTR)sub3, (LPCSTR)2);
    return popup;
}
static void track(int cancel)
{
    HMENU popup = popup_menu();
    HANDLE thread = 0;
    DWORD id, result;
    char text[80];
    exit_loops = 0;
    if (cancel) thread = CreateThread(0, 0, cancel_later, 0, 0, &id);
    result = TrackPopupMenu(popup, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RETURNCMD, 200, 150, 0, owner, 0);
    if (thread)
    {
        WaitForSingleObject(thread, 5000);
        CloseHandle(thread);
        wsprintfA(text, "MenuArrow cancel returned=%lu exitloops=%d", result, exit_loops);
        SetWindowTextA(owner, text);
        line(text);
    }
    else
        SetWindowTextA(owner, "MenuArrow closed");
    DestroyMenu(popup);
}
static LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_MEASUREITEM)
    {
        MEASUREITEMSTRUCT *mi = (MEASUREITEMSTRUCT *)lp;
        mi->itemWidth = 120;
        mi->itemHeight = 22;
        return TRUE;
    }
    if (m == WM_DRAWITEM)
    {
        DRAWITEMSTRUCT *di = (DRAWITEMSTRUCT *)lp;
        HBRUSH teal = CreateSolidBrush(RGB(0, 128, 128));
        HWND menu = WindowFromDC(di->hDC);
        RECT r = {0};
        POINT origin = {0, 0};
        char text[160];
        if (!menu) menu = FindWindowA("#32768", 0);
        if (menu)
        {
            GetWindowRect(menu, &r);
            ClientToScreen(menu, &origin);
        }
        wsprintfA(text, "draw item=%lu state=%u text=%06lx back=%06lx rect=%ld,%ld,%ld,%ld popup %ld,%ld,%ld,%ld client %ld,%ld",
                  (unsigned long)di->itemData, di->itemState, GetTextColor(di->hDC), GetBkColor(di->hDC),
                  di->rcItem.left, di->rcItem.top, di->rcItem.right, di->rcItem.bottom, r.left, r.top, r.right,
                  r.bottom, origin.x - r.left, origin.y - r.top);
        line(text);
        FillRect(di->hDC, &di->rcItem, teal);
        DeleteObject(teal);
        return TRUE;
    }
    if (m == WM_EXITMENULOOP) ++exit_loops;
    if (m == WM_CHAR)
    {
        switch (wp | 0x20)
        {
        case 'g':
        {
            int elements[3] = {COLOR_MENU, COLOR_BTNFACE, COLOR_3DLIGHT};
            COLORREF colours[3] = {RGB(0, 255, 0), RGB(0, 0, 255), RGB(255, 0, 0)};
            SetSysColors(3, elements, colours);
        }
            /* fall through */
        case 'm':
            SetWindowTextA(w, "MenuArrow open");
            track(0);
            break;
        case 'c':
            SetWindowTextA(w, "MenuArrow open");
            track(1);
            break;
        case 'q':
            DestroyWindow(w);
            break;
        }
        return 0;
    }
    if (m == WM_DESTROY)
    {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(w, m, wp, lp);
}

void mainCRTStartup(void)
{
    WNDCLASSA k = {0};
    MSG message;
    out = CreateFileA("C:\\MENUARROW.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    k.lpfnWndProc = procedure;
    k.hInstance = GetModuleHandleA(0);
    k.hCursor = LoadCursorA(0, IDC_ARROW);
    k.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    k.lpszClassName = "MenuArrow";
    RegisterClassA(&k);
    owner = CreateWindowA("MenuArrow", "MenuArrow ready", WS_POPUP | WS_VISIBLE, 0, 0, 640, 480, 0, 0, k.hInstance, 0);
    SetForegroundWindow(owner);
    SetFocus(owner);
    while (GetMessageA(&message, 0, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
    CloseHandle(out);
    ExitProcess(0);
}
