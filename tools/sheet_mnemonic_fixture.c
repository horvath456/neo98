/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The mnemonics of a property sheet's page (tools/test_sheet_mnemonic_host.py,
 * docs/PROPERTY-SHEET-KEYS.md).
 *
 * A sheet of one page (Apply left in, disabled) whose page holds:
 *   300 "&Name:"        a static, then 202 an edit
 *   301 "&Colors:"      a static, then 201 a drop-down list (CBS_DROPDOWNLIST)
 *   302 "&Font:"        a static, then 200 a drop-down combo box (CBS_DROPDOWN,
 *                       an edit inside)
 *   100 "Ad&vanced..."  a push button
 *   101 "&Browse..."    a push button
 *   102 "Chec&k"        an automatic check box
 *
 * For each place of the focus (the edit, the list, the list dropped down,
 * the combo box's edit, the combo box dropped down, Browse..., the check
 * box) and each key (ALT with V, N, K, F, C, A, X; v and k alone), the
 * keys are pressed with keybd_event and then the line
 *
 *   PLACE.KEY=v:N,b:N,k:N,chk:N,focus:F,drop:L/C,menu:N,text:E/C
 *
 * tells the BN_CLICKEDs of Advanced..., Browse... and the check box, the
 * check box's state, the focus (the control ID, "e200" for the combo box's
 * edit, 0 none), whether list and combo box are dropped down, the
 * WM_SYSCOMMAND SC_KEYMENU the sheet got (DefWindowProc of an ALT key that
 * no control takes; it beeps on a window without a menu) and the text of
 * the edit and the combo box's edit.
 *
 * With C:\SHEETMN\DESK present it then opens Display Properties on its page
 * Settings, puts the focus on the box Colors and presses ALT+V, then ALT+D,
 * and writes desk.KEY=focus:CLASS,windows:TITLES (the focus of RUNDLL32's
 * thread, read with AttachThreadInput, and its visible windows) after each.
 *
 * C:\SHEETMN\RESULT.TXT and COM1 get the lines, the last "MEASURE_DONE"
 * (not when C:\SHEETMN\NODONE exists): the same program measures the real
 * Windows under QEMU.
 */
#include <windows.h>
#include <commctrl.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}
void *memcpy(void *d, const void *s, unsigned n)
{
    unsigned char *q = d;
    const unsigned char *r = s;
    while (n--)
        *q++ = *r++;
    return d;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[600];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}

static HWND sheet, page;
static WNDPROC sheet_procedure;
static int keymenu, clicks[3], step, place, key;

static const struct { const char *name; int control; int drop; } places[] = {
    {"edit", 202, 0},  {"list", 201, 0},   {"listdrop", 201, 1}, {"combo", 200, 0},
    {"combodrop", 200, 1}, {"button", 101, 0}, {"check", 102, 0},
};
static const struct { const char *name; BYTE vk; int alt; } keys[] = {
    {"altv", 'V', 1}, {"altn", 'N', 1}, {"altk", 'K', 1}, {"altf", 'F', 1}, {"altc", 'C', 1},
    {"alta", 'A', 1}, {"altx", 'X', 1}, {"v", 'V', 0},    {"k", 'K', 0},
};
#define PLACES (sizeof places / sizeof *places)
#define KEYS (sizeof keys / sizeof *keys)

static LRESULT CALLBACK sheet_spy(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_SYSCOMMAND && (w & 0xfff0) == SC_KEYMENU)
        ++keymenu;
    return CallWindowProcA(sheet_procedure, h, m, w, l);
}

static void press(BYTE vk, int alt)
{
    UINT scan = MapVirtualKeyA(vk, 0);
    if (alt)
        keybd_event(VK_MENU, 0x38, 0, 0);
    keybd_event(vk, (BYTE)scan, 0, 0);
    keybd_event(vk, (BYTE)scan, KEYEVENTF_KEYUP, 0);
    if (alt)
        keybd_event(VK_MENU, 0x38, KEYEVENTF_KEYUP, 0);
}

static void focus_name(HWND focus, char *text)
{
    if (!focus)
        lstrcpyA(text, "0");
    else if (GetParent(focus) == GetDlgItem(page, 200))
        lstrcpyA(text, "e200");
    else if (GetParent(focus) == page || GetParent(focus) == sheet)
        wsprintfA(text, "%d", GetDlgCtrlID(focus));
    else
    {
        char name[40];
        GetClassNameA(focus, name, sizeof name);
        wsprintfA(text, "other-%s", name);
    }
}

static void reset(void)
{
    HWND control = GetDlgItem(page, places[place].control);
    SendDlgItemMessageA(page, 200, CB_SHOWDROPDOWN, FALSE, 0);
    SendDlgItemMessageA(page, 201, CB_SHOWDROPDOWN, FALSE, 0);
    CheckDlgButton(page, 102, BST_UNCHECKED);
    SetDlgItemTextA(page, 202, "");
    SetDlgItemTextA(page, 200, "");
    SetForegroundWindow(sheet);
    SetFocus(control);
    if (places[place].drop)
        SendMessageA(control, CB_SHOWDROPDOWN, TRUE, 0);
    keymenu = clicks[0] = clicks[1] = clicks[2] = 0;
}

static void record(void)
{
    char text[400], focus[40], edit[40], combo[40];
    focus_name(GetFocus(), focus);
    GetDlgItemTextA(page, 202, edit, sizeof edit);
    GetDlgItemTextA(page, 200, combo, sizeof combo);
    wsprintfA(text, "%s.%s=v:%d,b:%d,k:%d,chk:%d,focus:%s,drop:%d/%d,menu:%d,text:%s/%s%s", places[place].name,
              keys[key].name, clicks[0], clicks[1], clicks[2], IsDlgButtonChecked(page, 102), focus,
              (int)SendDlgItemMessageA(page, 201, CB_GETDROPPEDSTATE, 0, 0),
              (int)SendDlgItemMessageA(page, 200, CB_GETDROPPEDSTATE, 0, 0), keymenu, edit, combo,
              GetForegroundWindow() == sheet ? "" : ",background");
    line(text);
}

static INT_PTR CALLBACK page_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m)
    {
    case WM_INITDIALOG:
    {
        static const char *items[] = {"16 Colors", "256 Colors", "High Color"};
        int i;
        page = h;
        for (i = 0; i < 3; ++i)
        {
            SendDlgItemMessageA(h, 201, CB_ADDSTRING, 0, (LPARAM)items[i]);
            SendDlgItemMessageA(h, 200, CB_ADDSTRING, 0, (LPARAM)items[i]);
        }
        SendDlgItemMessageA(h, 201, CB_SETCURSEL, 0, 0);
        SetTimer(h, 1, 1000, 0);
        return TRUE;
    }
    case WM_TIMER:
        if (step == 0)
        {
            /* the sheet is up: watch its WM_SYSCOMMAND, then go at a quicker pace */
            sheet = GetParent(h);
            sheet_procedure = (WNDPROC)SetWindowLongA(sheet, GWL_WNDPROC, (LONG)sheet_spy);
            SetTimer(h, 1, 250, 0);
            step = 1;
            return TRUE;
        }
        if (step == 1)
            reset();
        else if (step == 2)
            press(keys[key].vk, keys[key].alt);
        else
        {
            record();
            step = 0;
            if (++key == KEYS)
            {
                key = 0;
                if (++place == PLACES)
                {
                    KillTimer(h, 1);
                    SendDlgItemMessageA(h, 200, CB_SHOWDROPDOWN, FALSE, 0);
                    SendDlgItemMessageA(h, 201, CB_SHOWDROPDOWN, FALSE, 0);
                    PostMessageA(sheet, PSM_PRESSBUTTON, PSBTN_CANCEL, 0);
                    return TRUE;
                }
            }
        }
        ++step;
        return TRUE;
    case WM_COMMAND:
        if (HIWORD(w) == BN_CLICKED && LOWORD(w) >= 100 && LOWORD(w) <= 102)
            ++clicks[LOWORD(w) - 100];
        return TRUE;
    }
    return FALSE;
}

static WORD template_words[1024];
static WORD *item(WORD *p, DWORD style, short x, short y, short cx, short cy, WORD id, WORD atom, const char *text)
{
    p = (WORD *)(((ULONG_PTR)p + 3) & ~3);
    *(DWORD *)p = style | WS_CHILD | WS_VISIBLE; p += 2;
    *(DWORD *)p = 0; p += 2;
    *p++ = x; *p++ = y; *p++ = cx; *p++ = cy; *p++ = id;
    *p++ = 0xffff; *p++ = atom;
    while (*text) *p++ = (WORD)*text++;
    *p++ = 0;
    *p++ = 0;
    return p;
}

/* Display Properties, page Settings: ALT+V and ALT+D with the focus on Colors. */
static HWND desk_sheet, desk_combo, desk_advanced;
static DWORD desk_thread;
static BOOL CALLBACK find_desk(HWND h, LPARAM l)
{
    char title[80];
    GetWindowTextA(h, title, sizeof title);
    if (IsWindowVisible(h) && !lstrcmpA(title, "Display Properties"))
    {
        desk_sheet = h;
        return FALSE;
    }
    return TRUE;
}
static BOOL CALLBACK find_controls(HWND h, LPARAM l)
{
    char name[40], title[80];
    GetClassNameA(h, name, sizeof name);
    GetWindowTextA(h, title, sizeof title);
    if (!IsWindowVisible(h))
        return TRUE;
    if (!lstrcmpiA(name, "ComboBox") && !desk_combo)
        desk_combo = h;
    if (!lstrcmpiA(name, "Button") && !lstrcmpA(title, "A&dvanced..."))
        desk_advanced = h;
    return TRUE;
}
static char desk_windows[400];
static BOOL CALLBACK list_desk(HWND h, LPARAM l)
{
    char title[80];
    if (!IsWindowVisible(h) || GetWindowThreadProcessId(h, 0) != desk_thread)
        return TRUE;
    GetWindowTextA(h, title, sizeof title);
    if (lstrlenA(desk_windows) + lstrlenA(title) < (int)sizeof desk_windows - 4)
    {
        lstrcatA(desk_windows, "[");
        lstrcatA(desk_windows, title);
        lstrcatA(desk_windows, "]");
    }
    return TRUE;
}
static void wait(int ms)
{
    DWORD end = GetTickCount() + ms;
    MSG msg;
    while ((int)(end - GetTickCount()) > 0)
    {
        while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        Sleep(50);
    }
}
static void desk_state(const char *name)
{
    char text[600], focus_class[40] = "none";
    HWND focus;
    AttachThreadInput(GetCurrentThreadId(), desk_thread, TRUE);
    focus = GetFocus();
    AttachThreadInput(GetCurrentThreadId(), desk_thread, FALSE);
    if (focus)
        GetClassNameA(focus, focus_class, sizeof focus_class);
    desk_windows[0] = 0;
    EnumWindows(list_desk, 0);
    wsprintfA(text, "desk.%s=focus:%s%s,windows:%s", name, focus_class,
              focus && focus == desk_combo ? "(colors)" : focus && focus == desk_advanced ? "(advanced)" : "",
              desk_windows);
    line(text);
}
static void close_others(void)
{
    /* every visible window of RUNDLL32 but Display Properties gets Cancel */
    HWND h;
    for (h = GetTopWindow(0); h; h = GetWindow(h, GW_HWNDNEXT))
        if (h != desk_sheet && IsWindowVisible(h) && GetWindowThreadProcessId(h, 0) == desk_thread)
        {
            PostMessageA(h, WM_COMMAND, IDCANCEL, 0);
            break;
        }
    wait(1500);
}
static void desk(void)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char command[] = "RUNDLL32.EXE SHELL32.DLL,Control_RunDLL DESK.CPL,,3";
    int i;
    ZeroMemory(&si, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &si, &pi))
    {
        line("desk.start=0");
        return;
    }
    for (i = 0; i < 100 && !desk_sheet; ++i)
    {
        wait(200);
        EnumWindows(find_desk, 0);
    }
    if (!desk_sheet)
    {
        line("desk.start=nosheet");
        return;
    }
    wait(2000);
    desk_thread = GetWindowThreadProcessId(desk_sheet, 0);
    EnumChildWindows(desk_sheet, find_controls, 0);
    {
        char text[80];
        DWORD process = 0, thread;
        BOOL attached;
        /* The calls first: the order of arguments is the compiler's. */
        thread = GetWindowThreadProcessId(desk_sheet, &process);
        attached = AttachThreadInput(GetCurrentThreadId(), desk_thread, TRUE);
        wsprintfA(text, "desk.start=1,colors:%d,advanced:%d,thread:%d,process:%d,attach:%d", desk_combo != 0,
                  desk_advanced != 0, desk_thread != 0, thread == desk_thread,
                  process == pi.dwProcessId, attached);
        AttachThreadInput(GetCurrentThreadId(), desk_thread, FALSE);
        line(text);
    }
    AttachThreadInput(GetCurrentThreadId(), desk_thread, TRUE);
    SetForegroundWindow(desk_sheet);
    SetFocus(desk_combo);
    AttachThreadInput(GetCurrentThreadId(), desk_thread, FALSE);
    wait(500);
    desk_state("before");
    press('V', 1);
    wait(2500);
    desk_state("altv");
    close_others();
    AttachThreadInput(GetCurrentThreadId(), desk_thread, TRUE);
    SetForegroundWindow(desk_sheet);
    SetFocus(desk_combo);
    AttachThreadInput(GetCurrentThreadId(), desk_thread, FALSE);
    wait(500);
    press('D', 1);
    wait(4000);
    desk_state("altd");
    close_others();
    PostMessageA(desk_sheet, WM_COMMAND, IDCANCEL, 0);
    WaitForSingleObject(pi.hProcess, 15000);
    CloseHandle(pi.hProcess);
    CloseHandle(pi.hThread);
}

void mainCRTStartup(void)
{
    INITCOMMONCONTROLSEX icc = {sizeof icc, ICC_WIN95_CLASSES};
    PROPSHEETPAGEA psp;
    PROPSHEETHEADERA psh;
    HPROPSHEETPAGE pages[1];
    WORD *p = template_words;
    CreateDirectoryA("C:\\SHEETMN", 0);
    out = CreateFileA("C:\\SHEETMN\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    InitCommonControlsEx(&icc);

    *(DWORD *)p = DS_CONTROL | WS_CHILD | DS_SETFONT | DS_3DLOOK; p += 2;
    *(DWORD *)p = 0; p += 2;
    *p++ = 9; *p++ = 0; *p++ = 0; *p++ = 220; *p++ = 120;
    *p++ = 0; *p++ = 0; *p++ = 0;
    *p++ = 8;
    {
        const char *face = "MS Sans Serif";
        while (*face) *p++ = (WORD)*face++;
        *p++ = 0;
    }
    p = item(p, SS_LEFT, 5, 7, 40, 10, 300, 0x82, "&Name:");
    p = item(p, ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 50, 5, 100, 12, 202, 0x81, "");
    p = item(p, SS_LEFT, 5, 24, 40, 10, 301, 0x82, "&Colors:");
    p = item(p, CBS_DROPDOWNLIST | WS_VSCROLL | WS_TABSTOP, 50, 22, 100, 60, 201, 0x85, "");
    p = item(p, SS_LEFT, 5, 41, 40, 10, 302, 0x82, "&Font:");
    p = item(p, CBS_DROPDOWN | CBS_AUTOHSCROLL | WS_VSCROLL | WS_TABSTOP, 50, 39, 100, 60, 200, 0x85, "");
    p = item(p, BS_PUSHBUTTON | WS_TABSTOP, 5, 60, 60, 14, 100, 0x80, "Ad&vanced...");
    p = item(p, BS_PUSHBUTTON | WS_TABSTOP, 70, 60, 60, 14, 101, 0x80, "&Browse...");
    p = item(p, BS_AUTOCHECKBOX | WS_TABSTOP, 5, 80, 60, 12, 102, 0x80, "Chec&k");
    ZeroMemory(&psp, sizeof psp);
    psp.dwSize = sizeof psp;
    psp.dwFlags = PSP_DLGINDIRECT;
    psp.pResource = (LPCDLGTEMPLATEA)template_words;
    psp.pfnDlgProc = page_proc;
    psp.pszTitle = "Page";
    pages[0] = CreatePropertySheetPageA(&psp);
    ZeroMemory(&psh, sizeof psh);
    psh.dwSize = sizeof psh;
    psh.pszCaption = "Sheet Mnemonic";
    psh.nPages = 1;
    psh.phpage = pages;
    PropertySheetA(&psh);
    if (GetFileAttributesA("C:\\SHEETMN\\DESK") != (DWORD)-1)
        desk();
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE && GetFileAttributesA("C:\\SHEETMN\\NODONE") == (DWORD)-1)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    ExitProcess(0);
}
