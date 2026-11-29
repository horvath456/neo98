/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The drop-down list of a combo box (tools/test_combo_list_host.py). Windows
 * makes the list of CBS_DROPDOWN and CBS_DROPDOWNLIST a child window of the
 * desktop (WS_CHILD, GetParent answers the desktop window), so a press on it
 * never activates anything. MFC relies on it: before it dispatches a press,
 * AfxCancelModes closes the drop-down of the combo box that has the focus
 * unless the window pressed is that combo box or such a child of the
 * desktop (WordPad's font size, Imaging's zoom). The fixture writes the
 * list's style and relations, then drops a list, presses an item with the
 * mouse and runs MFC's test before every message it dispatches. C:\COMBOLST.TXT
 * (and COM1, when it opens) gets name=value lines.
 */
#include <windows.h>

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static HWND found_list;
static int selected_ok, cancelled;

static void put(const char *name, DWORD value)
{
    char line[120];
    DWORD n;
    wsprintfA(line, "%s=%lx\r\n", name, value);
    WriteFile(out, line, lstrlenA(line), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, line, lstrlenA(line), &n, 0);
}

static BOOL CALLBACK find_list(HWND window, LPARAM unused)
{
    char name[32];
    (void)unused;
    if (GetClassNameA(window, name, sizeof name) && !lstrcmpiA(name, "ComboLBox") && !found_list)
        found_list = window;
    return TRUE;
}

static LRESULT CALLBACK frame_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_COMMAND && HIWORD(wp) == CBN_SELENDOK)
        selected_ok++;
    return DefWindowProcA(w, message, wp, lp);
}

/* MFC 4.2's AfxCancelModes, run on every press before it is dispatched. */
static void cancel_modes(HWND receiver)
{
    HWND cancel = GetFocus();
    char name[16];
    if (!cancel || cancel == receiver)
        return;
    if (!(GetClassNameA(cancel, name, sizeof name) && !lstrcmpiA(name, "ComboBox") &&
          (GetWindowLongA(cancel, GWL_STYLE) & 3) == CBS_DROPDOWNLIST))
    {
        cancel = GetParent(cancel);
        if (cancel == receiver)
            return;
        if (!(cancel && GetClassNameA(cancel, name, sizeof name) && !lstrcmpiA(name, "ComboBox") &&
              (GetWindowLongA(cancel, GWL_STYLE) & 3) == CBS_DROPDOWN))
            return;
    }
    if (receiver && (GetWindowLongA(receiver, GWL_STYLE) & WS_CHILD) && GetParent(receiver) == GetDesktopWindow())
        return;
    cancelled++;
    SendMessageA(cancel, CB_SHOWDROPDOWN, FALSE, 0);
}

static void pump(DWORD milliseconds)
{
    MSG m;
    DWORD until = GetTickCount() + milliseconds;
    while ((int)(until - GetTickCount()) > 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            if (m.message == WM_LBUTTONDOWN || m.message == WM_NCLBUTTONDOWN)
                cancel_modes(m.hwnd);
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        Sleep(10);
    }
}

static void relations(const char *prefix, HWND list, HWND combo, HWND frame)
{
    char name[64];
    DWORD style = GetWindowLongA(list, GWL_STYLE);
    HWND parent = GetParent(list), owner = GetWindow(list, GW_OWNER);
    wsprintfA(name, "%s.found", prefix); put(name, list != 0);
    wsprintfA(name, "%s.style", prefix); put(name, style & 0xffff0000);
    wsprintfA(name, "%s.exstyle", prefix); put(name, GetWindowLongA(list, GWL_EXSTYLE));
    wsprintfA(name, "%s.parent", prefix);
    put(name, parent == GetDesktopWindow() ? 1 : parent == combo ? 2 : parent == frame ? 3 : parent ? 4 : 0);
    wsprintfA(name, "%s.owner", prefix);
    put(name, owner == combo ? 2 : owner == frame ? 3 : owner ? 4 : 0);
    wsprintfA(name, "%s.ischild_frame", prefix); put(name, IsChild(frame, list) != 0);
    wsprintfA(name, "%s.ischild_combo", prefix); put(name, IsChild(combo, list) != 0);
}

void mainCRTStartup(void)
{
    WNDCLASSA klass = {0};
    HWND frame, combo, list;
    RECT r;
    int i;
    char text[16];
    out = CreateFileA("C:\\COMBOLST.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    klass.lpfnWndProc = frame_procedure;
    klass.hInstance = GetModuleHandleA(0);
    klass.lpszClassName = "ComboListFrame";
    klass.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    klass.hCursor = LoadCursorA(0, IDC_ARROW);
    RegisterClassA(&klass);
    frame = CreateWindowA("ComboListFrame", "Combo list", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 40, 40, 360, 300, 0, 0,
                          klass.hInstance, 0);
    combo = CreateWindowA("COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_DROPDOWN | WS_VSCROLL, 20, 20, 160, 200, frame,
                          (HMENU)100, klass.hInstance, 0);
    for (i = 0; i < 8; ++i)
    {
        wsprintfA(text, "Item %d", i);
        SendMessageA(combo, CB_ADDSTRING, 0, (LPARAM)text);
    }
    SendMessageA(combo, CB_SETCURSEL, 0, 0);
    SetForegroundWindow(frame);
    SetFocus(combo);
    pump(300);

    found_list = 0;
    EnumThreadWindows(GetCurrentThreadId(), find_list, 0);
    list = found_list;
    relations("dropdown", list, combo, frame);

    /* The CBS_SIMPLE list is the combo's own child. */
    {
        HWND simple = CreateWindowA("COMBOBOX", "", WS_CHILD | WS_VISIBLE | CBS_SIMPLE, 200, 20, 120, 120, frame,
                                    (HMENU)101, klass.hInstance, 0);
        relations("simple", FindWindowExA(simple, 0, "ComboLBox", 0), simple, frame);
        DestroyWindow(simple);
    }

    SendMessageA(combo, CB_SHOWDROPDOWN, TRUE, 0);
    pump(300);
    put("dropped", SendMessageA(combo, CB_GETDROPPEDSTATE, 0, 0));
    put("dropped.visible", IsWindowVisible(list) != 0);
    put("dropped.exstyle", GetWindowLongA(list, GWL_EXSTYLE));
    put("dropped.top", GetTopWindow(0) == list);
    put("dropped.findwindow", FindWindowA("ComboLBox", 0) == list);
    put("dropped.active", GetActiveWindow() == frame);
    put("dropped.mouseactivate",
        SendMessageA(list, WM_MOUSEACTIVATE, (WPARAM)frame, MAKELPARAM(HTCLIENT, WM_LBUTTONDOWN)));

    /* Press item 3 with the mouse while the list is open. */
    SendMessageA(list, LB_GETITEMRECT, 3, (LPARAM)&r);
    MapWindowPoints(list, 0, (POINT *)&r, 2);
    SetCursorPos((r.left + r.right) / 2, (r.top + r.bottom) / 2);
    pump(200);
    mouse_event(MOUSEEVENTF_LEFTDOWN, 0, 0, 0, 0);
    pump(200);
    mouse_event(MOUSEEVENTF_LEFTUP, 0, 0, 0, 0);
    pump(500);
    put("click.cancelled", cancelled);
    put("click.selection", SendMessageA(combo, CB_GETCURSEL, 0, 0));
    put("click.selendok", selected_ok);
    put("click.dropped", SendMessageA(combo, CB_GETDROPPEDSTATE, 0, 0));
    put("click.active", GetActiveWindow() == frame);
    put("click.foreground", GetForegroundWindow() == frame);
    put("done", 1);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, "MEASURE_DONE\r\n", 14, (DWORD *)&i, 0);
    CloseHandle(out);
    DestroyWindow(frame);
    ExitProcess(0);
}
