/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Enter in a dialog and in a property sheet: which command it sends, and
 * the default IDs the dialogs answer (tools/test_dialog_enter_host.py,
 * docs/PROPERTY-SHEET-KEYS.md).
 *
 * A property sheet with one page; the page holds a push button (100) and a
 * check box (101):
 *
 *   sheet.focus=SHEETDEF,PAGEDEF,STYLE    the focus on the page's button:
 *                                         DM_GETDEFID of sheet and page, the
 *                                         button's style (low byte)
 *   sheet.enter=SHEETDEF,PAGEDEF,STYLE,CLICKS   after Enter on the button
 *   sheet.check=SHEETDEF,PAGEDEF,STYLE    the focus on the check box
 *   sheet.checkenter=CLICKS,APPLY         after Enter on the check box: the
 *                                         presses of the page's button and
 *                                         whether the sheet applied (OK)
 *   sheet.pageset=SHEETDEF,PAGEDEF        DM_SETDEFID(100) sent to the page
 *
 * A dialog with a check box (101) that has the focus, Enter each time:
 *
 *   dialog.missing=COMMANDS     DM_SETDEFID(119), no control 119
 *   dialog.hidden=COMMANDS      DM_SETDEFID(100), a push button 100 hidden
 *   dialog.disabled=COMMANDS    DM_SETDEFID(100), the button disabled
 *
 * COMMANDS: the WM_COMMANDs the dialog heard, ID:NOTIFY:CONTROL (CONTROL 1
 * the button, 0 none), or "none".
 *
 * C:\DLGENTER\RESULT.TXT and COM1 get the lines, the last on COM1
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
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

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[300];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}

static void enter(HWND h)
{
    PostMessageA(h, WM_KEYDOWN, VK_RETURN, 0x001c0001);
    PostMessageA(h, WM_KEYUP, VK_RETURN, 0xc01c0001);
}

/* ---- the property sheet ---- */
static int clicked, step, applied;
static HWND page;
static INT_PTR CALLBACK page_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    char text[200];
    HWND sheet = GetParent(h), button = GetDlgItem(h, 100), check = GetDlgItem(h, 101);
    switch (m)
    {
    case WM_INITDIALOG:
        page = h;
        SetTimer(h, 1, 400, 0);
        return TRUE;
    case WM_TIMER:
        switch (step++)
        {
        case 0:
            SetFocus(button);
            wsprintfA(text, "sheet.focus=%08lx,%08lx,%02lx", (DWORD)SendMessageA(sheet, DM_GETDEFID, 0, 0),
                      (DWORD)SendMessageA(h, DM_GETDEFID, 0, 0), (DWORD)GetWindowLongA(button, GWL_STYLE) & 0xff);
            line(text);
            enter(button);
            break;
        case 1:
            wsprintfA(text, "sheet.enter=%08lx,%08lx,%02lx,%d", (DWORD)SendMessageA(sheet, DM_GETDEFID, 0, 0),
                      (DWORD)SendMessageA(h, DM_GETDEFID, 0, 0), (DWORD)GetWindowLongA(button, GWL_STYLE) & 0xff,
                      clicked);
            line(text);
            SetFocus(check);
            wsprintfA(text, "sheet.check=%08lx,%08lx,%02lx", (DWORD)SendMessageA(sheet, DM_GETDEFID, 0, 0),
                      (DWORD)SendMessageA(h, DM_GETDEFID, 0, 0), (DWORD)GetWindowLongA(button, GWL_STYLE) & 0xff);
            line(text);
            enter(check);
            break;
        case 2:
            wsprintfA(text, "sheet.checkenter=%d,%d", clicked, applied);
            line(text);
            SendMessageA(h, DM_SETDEFID, 100, 0);
            wsprintfA(text, "sheet.pageset=%08lx,%08lx", (DWORD)SendMessageA(sheet, DM_GETDEFID, 0, 0),
                      (DWORD)SendMessageA(h, DM_GETDEFID, 0, 0));
            line(text);
            break;
        default:
            KillTimer(h, 1);
            PostMessageA(sheet, PSM_PRESSBUTTON, PSBTN_CANCEL, 0);
            break;
        }
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(w) == 100 && HIWORD(w) == BN_CLICKED)
            ++clicked;
        return TRUE;
    case WM_NOTIFY:
        if (((NMHDR *)l)->code == PSN_APPLY)
        {
            KillTimer(h, 1);
            applied = 1;
            if (step < 3)
            {
                char text2[60];
                wsprintfA(text2, "sheet.checkenter=%d,%d", clicked, applied);
                line(text2);
                step = 3;
            }
        }
        return FALSE;
    }
    return FALSE;
}

static WORD template_words[512];
static WORD *item(WORD *p, DWORD style, short x, short y, short cx, short cy, WORD id, WORD atom, const char *text)
{
    p = (WORD *)(((ULONG_PTR)p + 3) & ~3);
    *(DWORD *)p = style | WS_CHILD | WS_VISIBLE;
    p += 2;
    *(DWORD *)p = 0;
    p += 2;
    *p++ = x;
    *p++ = y;
    *p++ = cx;
    *p++ = cy;
    *p++ = id;
    *p++ = 0xffff;
    *p++ = atom;
    while (*text)
        *p++ = (WORD)*text++;
    *p++ = 0;
    *p++ = 0;
    return p;
}
static WORD *header(WORD *p, DWORD style, short cx, short cy, WORD count)
{
    *(DWORD *)p = style | DS_SETFONT;
    p += 2;
    *(DWORD *)p = 0;
    p += 2;
    *p++ = count;
    *p++ = 0;
    *p++ = 0;
    *p++ = cx;
    *p++ = cy;
    *p++ = 0;
    *p++ = 0;
    *p++ = 0;
    *p++ = 8;
    {
        const char *face = "MS Sans Serif";
        while (*face)
            *p++ = (WORD)*face++;
        *p++ = 0;
    }
    return p;
}

static void sheet(void)
{
    PROPSHEETPAGEA psp;
    PROPSHEETHEADERA psh;
    HPROPSHEETPAGE pages[1];
    WORD *p = header(template_words, DS_CONTROL | WS_CHILD, 200, 100, 2);
    p = item(p, BS_PUSHBUTTON | WS_TABSTOP, 10, 10, 80, 14, 100, 0x80, "Button");
    item(p, BS_AUTOCHECKBOX | WS_TABSTOP, 10, 40, 80, 14, 101, 0x80, "Check");
    ZeroMemory(&psp, sizeof psp);
    psp.dwSize = sizeof psp;
    psp.dwFlags = PSP_DLGINDIRECT;
    psp.pResource = (LPCDLGTEMPLATEA)template_words;
    psp.pfnDlgProc = page_proc;
    psp.pszTitle = "Page";
    pages[0] = CreatePropertySheetPageA(&psp);
    ZeroMemory(&psh, sizeof psh);
    psh.dwSize = sizeof psh;
    psh.dwFlags = PSH_NOAPPLYNOW;
    psh.pszCaption = "Dialog Enter";
    psh.nPages = 1;
    psh.phpage = pages;
    PropertySheetA(&psh);
}

/* ---- the dialog ---- */
static char commands[200];
static int dialog_case;
static INT_PTR CALLBACK dialog_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    HWND button = GetDlgItem(h, 100), check = GetDlgItem(h, 101);
    switch (m)
    {
    case WM_INITDIALOG:
        commands[0] = 0;
        if (dialog_case == 0)
            SendMessageA(h, DM_SETDEFID, 119, 0);
        else
        {
            SendMessageA(h, DM_SETDEFID, 100, 0);
            if (dialog_case == 1)
                ShowWindow(button, SW_HIDE);
            else
                EnableWindow(button, FALSE);
        }
        SetTimer(h, 1, 400, 0);
        SetFocus(check);
        return FALSE;
    case WM_TIMER:
        if (w == 1)
        {
            KillTimer(h, 1);
            SetFocus(check);
            enter(check);
            SetTimer(h, 2, 600, 0);
        }
        else
        {
            KillTimer(h, 2);
            EndDialog(h, 0);
        }
        return TRUE;
    case WM_COMMAND:
        if (lstrlenA(commands) < 150)
        {
            char one[40];
            wsprintfA(one, "%s%u:%u:%d", commands[0] ? " " : "", LOWORD(w), HIWORD(w),
                      !l ? 0 : (HWND)l == button ? 1 : 2);
            lstrcatA(commands, one);
        }
        return TRUE;
    }
    return FALSE;
}
static void dialog(int which, const char *name)
{
    char text[260];
    WORD *p = header(template_words, WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE | DS_MODALFRAME, 160, 80, 2);
    p = item(p, BS_PUSHBUTTON | WS_TABSTOP, 10, 10, 60, 14, 100, 0x80, "Button");
    item(p, BS_AUTOCHECKBOX | WS_TABSTOP, 10, 40, 60, 14, 101, 0x80, "Check");
    dialog_case = which;
    DialogBoxIndirectParamA(GetModuleHandleA(0), (LPCDLGTEMPLATEA)template_words, 0, dialog_proc, 0);
    wsprintfA(text, "dialog.%s=%s", name, commands[0] ? commands : "none");
    line(text);
}

void mainCRTStartup(void)
{
    INITCOMMONCONTROLSEX icc = {sizeof icc, ICC_WIN95_CLASSES};
    CreateDirectoryA("C:\\DLGENTER", 0);
    out = CreateFileA("C:\\DLGENTER\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    InitCommonControlsEx(&icc);
    sheet();
    dialog(0, "missing");
    dialog(1, "hidden");
    dialog(2, "disabled");
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    ExitProcess(0);
}
