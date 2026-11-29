/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Where a cascading submenu opens when it does not fit to the right of its
 * menu (tools/test_menu_place_host.py). A popup menu with a submenu is
 * tracked near the right edge of the screen, then near the right and the
 * bottom edge; the keys Down, Down and Right open the submenu, and a timer inside
 * the menu loop records the rectangles of the menu windows (#32768). Last,
 * Notepad's Search menu stays open for six seconds for a picture of the
 * text after its tab.
 * C:\MENUPLAC.TXT (and COM1, when it opens) gets name=value lines.
 */
#include <windows.h>

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static HWND frame;
static int step;
static RECT found[4];
static int count;
static const char *prefix;

static void put(const char *name, long value)
{
    char line[120];
    DWORD n;
    wsprintfA(line, "%s.%s=%ld\r\n", prefix, name, value);
    WriteFile(out, line, lstrlenA(line), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, line, lstrlenA(line), &n, 0);
}
static BOOL CALLBACK menus(HWND window, LPARAM unused)
{
    char name[16];
    (void)unused;
    if (GetClassNameA(window, name, sizeof name) && !lstrcmpA(name, "#32768") && IsWindowVisible(window) && count < 4)
        GetWindowRect(window, &found[count++]);
    return TRUE;
}
static void key(BYTE vk)
{
    keybd_event(vk, (BYTE)MapVirtualKeyA(vk, 0), 0, 0);
    keybd_event(vk, (BYTE)MapVirtualKeyA(vk, 0), KEYEVENTF_KEYUP, 0);
}
/* EndMenu is a function of Windows 98's USER32; Windows 95's has none, and a
   program that imports it does not start there. Where it is missing, Escape
   twice ends the menu, as a user would. */
static void end_menu(void)
{
    static BOOL(WINAPI * end)(void);
    static int looked;
    if (!looked)
    {
        looked = 1;
        end = (BOOL(WINAPI *)(void))GetProcAddress(GetModuleHandleA("USER32.DLL"), "EndMenu");
    }
    if (end)
        end();
    else
    {
        key(VK_ESCAPE);
        key(VK_ESCAPE);
    }
}
/* The menu of Notepad's Search: open for a while, so that the test can take
   a picture of it (C:\MENUOPEN.TXT says it is up). */
static void CALLBACK hold(HWND w, UINT m, UINT_PTR id, DWORD t)
{
    (void)w; (void)m; (void)id; (void)t;
    ++step;
    if (step == 3)
    {
        HANDLE f = CreateFileA("C:\\MENUOPEN.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        count = 0;
        EnumWindows(menus, 0);
        put("menus", count);
        if (count)
        {
            put("menu0.left", found[0].left); put("menu0.top", found[0].top);
            put("menu0.right", found[0].right); put("menu0.bottom", found[0].bottom);
        }
        CloseHandle(f);
    }
    if (step == 40)
        end_menu();
}
static void CALLBACK tick(HWND w, UINT m, UINT_PTR id, DWORD t)
{
    (void)w; (void)m; (void)id; (void)t;
    ++step;
    if (step == 2 || step == 3) key(VK_DOWN); /* Refresh, then New */
    if (step == 4) key(VK_RIGHT);
    if (step == 7)
    {
        int i;
        char name[32];
        count = 0;
        EnumWindows(menus, 0);
        put("menus", count);
        for (i = 0; i < count; ++i)
        {
            wsprintfA(name, "menu%d.left", i); put(name, found[i].left);
            wsprintfA(name, "menu%d.top", i); put(name, found[i].top);
            wsprintfA(name, "menu%d.right", i); put(name, found[i].right);
            wsprintfA(name, "menu%d.bottom", i); put(name, found[i].bottom);
        }
        end_menu();
    }
}
static void track(const char *name, int x, int y)
{
    HMENU popup = CreatePopupMenu(), sub = CreatePopupMenu();
    AppendMenuA(sub, MF_STRING, 11, "Folder");
    AppendMenuA(sub, MF_STRING, 12, "Shortcut");
    AppendMenuA(sub, MF_STRING, 13, "Text Document");
    AppendMenuA(sub, MF_STRING, 14, "Bitmap Image");
    AppendMenuA(popup, MF_STRING, 1, "Refresh");
    AppendMenuA(popup, MF_POPUP, (UINT_PTR)sub, "New");
    AppendMenuA(popup, MF_STRING, 2, "Properties");
    prefix = name;
    step = 0;
    put("x", x);
    put("y", y);
    SetTimer(frame, 1, 150, tick);
    TrackPopupMenu(popup, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON, x, y, 0, frame, 0);
    KillTimer(frame, 1);
    DestroyMenu(popup);
}
void mainCRTStartup(void)
{
    WNDCLASSA klass = {0};
    int width = GetSystemMetrics(SM_CXSCREEN), height = GetSystemMetrics(SM_CYSCREEN);
    out = CreateFileA("C:\\MENUPLAC.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    klass.lpfnWndProc = DefWindowProcA;
    klass.hInstance = GetModuleHandleA(0);
    klass.lpszClassName = "MenuPlace";
    klass.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    RegisterClassA(&klass);
    frame = CreateWindowA("MenuPlace", "Menu place", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 20, 20, 300, 200, 0, 0,
                          klass.hInstance, 0);
    SetForegroundWindow(frame);
    prefix = "screen";
    put("width", width);
    put("height", height);
    track("right", width - 120, 60);
    track("corner", width - 120, height - 80);
    track("middle", width / 3, height / 3);
    {
        HMENU popup = CreatePopupMenu();
        AppendMenuA(popup, MF_STRING, 1, "&Find...");
        AppendMenuA(popup, MF_STRING, 2, "Find &Next\tF3");
        prefix = "accel";
        step = 0;
        SetTimer(frame, 1, 150, hold);
        TrackPopupMenu(popup, TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON, 100, 100, 0, frame, 0);
        KillTimer(frame, 1);
        DestroyMenu(popup);
    }
    prefix = "end";
    put("done", 1);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, "MEASURE_DONE\r\n", 14, (DWORD *)&width, 0);
    CloseHandle(out);
    ExitProcess(0);
}
