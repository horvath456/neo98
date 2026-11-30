/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The default button of a property sheet when its pages change
 * (tools/test_sheet_default_host.py, docs/PROPERTY-SHEET-KEYS.md).
 *
 * A sheet of three pages:
 *   A  a list box (200), a push button D1h, a check box (202); the page sends
 *      itself DM_SETDEFID(D1h) at WM_INITDIALOG, as the Network applet's
 *      Configuration page does
 *   B  an edit (300) holding "abc", a push button (301), a check box (302)
 *   C  a push button (400) first, an edit (401); the page answers
 *      PSN_QUERYINITIALFOCUS with its edit
 *
 * Each state line is NAME=SHEET,OK,A,B,FOCUS: DM_GETDEFID of the sheet, the
 * low byte of the OK button's style, DM_GETDEFID of pages A and B, the
 * control ID of the focus window (3020h the tab). The steps:
 *
 *   init        in A's WM_INITDIALOG, after its DM_SETDEFID(D1h)
 *   start       the sheet shown; qif: the PSN_QUERYINITIALFOCUS A heard
 *               (count, whether lParam was the list box)
 *   aset        A sends itself DM_SETDEFID(D1h) again
 *   cursel      the focus on A's list box, PSM_SETCURSEL to B; then sel:
 *               EM_GETSEL of B's edit, qifb: what B heard
 *   enter1      Enter on the focus: the WM_COMMANDs the sheet's window
 *               got (ID:NOTIFY:CONTROL, CONTROL o the OK button, 0 none, c
 *               another) and "apply" for a PSN_APPLY (refused, the sheet
 *               stays open)
 *   back        PSM_SETCURSEL to A, A's DM_SETDEFID(D1h), the focus on the
 *               tab
 *   tabsel      PSM_SETCURSEL to B with the focus on the tab
 *   enter2      Enter on the focus
 *   editfocus   SetFocus on B's edit
 *   enter3      Enter on it
 *   back2       PSM_SETCURSEL to A, then A's DM_SETDEFID(D1h)
 *   tabclick    a click (posted button messages) on the tab of B
 *   editclick   a click on B's edit
 *   enter4      Enter on it
 *   pagec       PSM_SETCURSEL to C (the focus on B's edit); C's
 *               DM_GETDEFID and what C heard
 *   afocus      PSM_SETCURSEL to A, SetFocus on its push button D1h
 *   acheck      then SetFocus on its check box
 *
 * Then a dialog with a dialog inside (DS_CONTROL, WS_CHILD; a push button
 * 150 and a check box 151), no property sheet; NAME=OUTER,INNER,FOCUS:
 *
 *   nested.init       the inner dialog sends itself DM_SETDEFID(150)
 *   nested.focus      SetFocus on the inner push button
 *   nested.check      SetFocus on the inner check box
 *   nested.outer      DM_SETDEFID(2) to the outer dialog
 *   nested.enter      Enter on the inner check box: the outer dialog's
 *                     WM_COMMANDs, as enter1
 *
 * C:\SHEETDEF\RESULT.TXT and COM1 get the lines, the last "MEASURE_DONE"
 * (not when C:\SHEETDEF\NODONE exists): the same program measures the real
 * Windows under QEMU.
 */
#include <windows.h>
#include <commctrl.h>

#ifndef PSN_QUERYINITIALFOCUS
#define PSN_QUERYINITIALFOCUS (PSN_FIRST - 13)
#endif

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
    char row[400];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}

static HWND sheet, page_a, page_b, page_c;
static WNDPROC sheet_procedure;
static char commands[200];
static int step, qif_a, qif_a_list, qif_b, qif_b_edit, qif_c, qif_c_button;

static void note(const char *piece)
{
    if (lstrlenA(commands) + lstrlenA(piece) < (int)sizeof commands - 2)
        lstrcatA(commands, piece);
}

static void enter(HWND h)
{
    PostMessageA(h, WM_KEYDOWN, VK_RETURN, 0x001c0001);
    PostMessageA(h, WM_KEYUP, VK_RETURN, 0xc01c0001);
}
static void click(HWND h, int x, int y)
{
    PostMessageA(h, WM_LBUTTONDOWN, MK_LBUTTON, MAKELPARAM(x, y));
    PostMessageA(h, WM_LBUTTONUP, 0, MAKELPARAM(x, y));
}

static DWORD defid(HWND h)
{
    return h ? (DWORD)SendMessageA(h, DM_GETDEFID, 0, 0) : 0;
}
static void state(const char *name)
{
    char text[200];
    HWND ok = GetDlgItem(sheet, IDOK), focus = GetFocus();
    wsprintfA(text, "%s=%08lx,%02lx,%08lx,%08lx,%x", name, defid(sheet),
              ok ? (DWORD)GetWindowLongA(ok, GWL_STYLE) & 0xff : 0xffUL, defid(page_a), defid(page_b),
              focus ? (unsigned)GetDlgCtrlID(focus) : 0u);
    line(text);
}
static void commands_line(const char *name)
{
    char text[260];
    wsprintfA(text, "%s=%s", name, commands[0] ? commands : "none");
    line(text);
    commands[0] = 0;
}

static LRESULT CALLBACK sheet_spy(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (m == WM_COMMAND)
    {
        char one[40];
        wsprintfA(one, " %x:%x:%c", LOWORD(w), HIWORD(w), !l ? '0' : (HWND)l == GetDlgItem(h, IDOK) ? 'o' : 'c');
        note(one);
    }
    return CallWindowProcA(sheet_procedure, h, m, w, l);
}

static void tab_click(int index)
{
    HWND tab = PropSheet_GetTabControl(sheet);
    RECT r;
    if (tab && SendMessageA(tab, TCM_GETITEMRECT, index, (LPARAM)&r))
        click(tab, (r.left + r.right) / 2, (r.top + r.bottom) / 2);
}

static void timer(void)
{
    char text[200];
    HWND edit = page_b ? GetDlgItem(page_b, 300) : 0;
    switch (step++)
    {
    case 0:
        state("start");
        wsprintfA(text, "qif=%d,%d", qif_a, qif_a_list);
        line(text);
        SendMessageA(page_a, DM_SETDEFID, 0xd1, 0);
        state("aset");
        break;
    case 1:
        SetFocus(GetDlgItem(page_a, 200));
        SendMessageA(sheet, PSM_SETCURSEL, 1, 0);
        edit = GetDlgItem(page_b, 300);
        state("cursel");
        {
            DWORD from = 0, to = 0;
            SendMessageA(edit, EM_GETSEL, (WPARAM)&from, (LPARAM)&to);
            wsprintfA(text, "sel=%lu-%lu,qifb=%d,%d", from, to, qif_b, qif_b_edit);
            line(text);
        }
        commands[0] = 0;
        enter(GetFocus());
        break;
    case 2:
        commands_line("enter1");
        SendMessageA(sheet, PSM_SETCURSEL, 0, 0);
        SendMessageA(page_a, DM_SETDEFID, 0xd1, 0);
        SetFocus(PropSheet_GetTabControl(sheet));
        state("back");
        SendMessageA(sheet, PSM_SETCURSEL, 1, 0);
        state("tabsel");
        enter(GetFocus());
        break;
    case 3:
        commands_line("enter2");
        SetFocus(edit);
        state("editfocus");
        enter(edit);
        break;
    case 4:
        commands_line("enter3");
        SendMessageA(sheet, PSM_SETCURSEL, 0, 0);
        SendMessageA(page_a, DM_SETDEFID, 0xd1, 0);
        state("back2");
        tab_click(1);
        break;
    case 5:
        state("tabclick");
        click(edit, 4, 4);
        break;
    case 6:
        state("editclick");
        enter(GetFocus());
        break;
    case 7:
        commands_line("enter4");
        SendMessageA(sheet, PSM_SETCURSEL, 2, 0);
        {
            HWND focus = GetFocus();
            wsprintfA(text, "pagec=%08lx,%08lx,%x,qifc=%d,%d", defid(sheet), defid(page_c),
                      focus ? (unsigned)GetDlgCtrlID(focus) : 0u, qif_c, qif_c_button);
            line(text);
        }
        break;
    case 8:
        SendMessageA(sheet, PSM_SETCURSEL, 0, 0);
        SetFocus(GetDlgItem(page_a, 0xd1));
        state("afocus");
        SetFocus(GetDlgItem(page_a, 202));
        state("acheck");
        break;
    default:
        KillTimer(page_a, 1);
        PostMessageA(sheet, PSM_PRESSBUTTON, PSBTN_CANCEL, 0);
        break;
    }
}

static INT_PTR CALLBACK page_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m)
    {
    case WM_INITDIALOG:
        if (GetDlgItem(h, 200))
        {
            page_a = h;
            sheet = GetParent(h);
            sheet_procedure = (WNDPROC)SetWindowLongA(sheet, GWL_WNDPROC, (LONG)sheet_spy);
            SendMessageA(GetDlgItem(h, 200), LB_ADDSTRING, 0, (LPARAM) "Client");
            SendMessageA(h, DM_SETDEFID, 0xd1, 0);
            state("init");
            SetTimer(h, 1, 400, 0);
        }
        else if (GetDlgItem(h, 300))
        {
            page_b = h;
            SetDlgItemTextA(h, 300, "abc");
        }
        else
            page_c = h;
        return TRUE;
    case WM_TIMER:
        if (h == page_a)
            timer();
        return TRUE;
    case WM_NOTIFY:
    {
        NMHDR *n = (NMHDR *)l;
        if (n->code == PSN_QUERYINITIALFOCUS)
        {
            PSHNOTIFY *p = (PSHNOTIFY *)l;
            if (h == page_a)
            {
                ++qif_a;
                qif_a_list = (HWND)p->lParam == GetDlgItem(h, 200);
            }
            else if (h == page_b)
            {
                ++qif_b;
                qif_b_edit = (HWND)p->lParam == GetDlgItem(h, 300);
            }
            else
            {
                ++qif_c;
                qif_c_button = (HWND)p->lParam == GetDlgItem(h, 400);
                SetWindowLongA(h, DWL_MSGRESULT, (LONG)GetDlgItem(h, 401));
                return TRUE;
            }
        }
        if (n->code == PSN_APPLY && h == page_a)
        {
            note(" apply");
            SetWindowLongA(h, DWL_MSGRESULT, PSNRET_INVALID_NOCHANGEPAGE);
            return TRUE;
        }
        return FALSE;
    }
    }
    return FALSE;
}

static WORD template_a[256], template_b[256], template_c[256];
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
static WORD *header(WORD *p, WORD count)
{
    *(DWORD *)p = DS_CONTROL | WS_CHILD | DS_SETFONT;
    p += 2;
    *(DWORD *)p = 0;
    p += 2;
    *p++ = count;
    *p++ = 0;
    *p++ = 0;
    *p++ = 200;
    *p++ = 110;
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

/* ---- a dialog inside a dialog ---- */
static HWND outer, inner;
static WORD template_outer[256], template_inner[256];
static void nested_state(const char *name)
{
    char text[120];
    HWND focus = GetFocus();
    wsprintfA(text, "nested.%s=%08lx,%08lx,%x", name, defid(outer), defid(inner),
              focus ? (unsigned)GetDlgCtrlID(focus) : 0u);
    line(text);
}
static INT_PTR CALLBACK inner_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)h, (void)m, (void)w, (void)l;
    return FALSE;
}
static INT_PTR CALLBACK outer_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    (void)l;
    switch (m)
    {
    case WM_INITDIALOG:
        outer = h;
        inner = CreateDialogIndirectParamA(GetModuleHandleA(0), (LPCDLGTEMPLATEA)template_inner, h, inner_proc, 0);
        SetWindowPos(inner, 0, 10, 40, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_SHOWWINDOW);
        SendMessageA(inner, DM_SETDEFID, 150, 0);
        step = 0;
        SetTimer(h, 1, 300, 0);
        return TRUE;
    case WM_TIMER:
        switch (step++)
        {
        case 0:
            nested_state("init");
            SetFocus(GetDlgItem(inner, 150));
            nested_state("focus");
            SetFocus(GetDlgItem(inner, 151));
            nested_state("check");
            SendMessageA(h, DM_SETDEFID, 2, 0);
            nested_state("outer");
            commands[0] = 0;
            enter(GetDlgItem(inner, 151));
            break;
        default:
            commands_line("nested.enter");
            KillTimer(h, 1);
            EndDialog(h, 0);
            break;
        }
        return TRUE;
    case WM_COMMAND:
    {
        char one[40];
        wsprintfA(one, " %x:%x:%c", LOWORD(w), HIWORD(w), !l ? '0' : 'c');
        note(one);
        return TRUE;
    }
    }
    return FALSE;
}
static void nested(void)
{
    WORD *p = template_outer;
    /* the outer dialog: OK (1) and Cancel (2) */
    *(DWORD *)p = WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE | DS_MODALFRAME | DS_SETFONT;
    p += 2;
    *(DWORD *)p = WS_EX_CONTROLPARENT;
    p += 2;
    *p++ = 2;
    *p++ = 20;
    *p++ = 20;
    *p++ = 220;
    *p++ = 120;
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
    p = item(p, BS_DEFPUSHBUTTON | WS_TABSTOP, 10, 10, 50, 14, IDOK, 0x80, "OK");
    item(p, BS_PUSHBUTTON | WS_TABSTOP, 70, 10, 50, 14, IDCANCEL, 0x80, "Cancel");
    p = header(template_inner, 2);
    p = item(p, BS_PUSHBUTTON | WS_TABSTOP, 10, 10, 80, 14, 150, 0x80, "Inner");
    item(p, BS_AUTOCHECKBOX | WS_TABSTOP, 10, 30, 80, 14, 151, 0x80, "Check");
    DialogBoxIndirectParamA(GetModuleHandleA(0), (LPCDLGTEMPLATEA)template_outer, 0, outer_proc, 0);
}

static HPROPSHEETPAGE page(WORD *words, const char *title)
{
    PROPSHEETPAGEA psp;
    ZeroMemory(&psp, sizeof psp);
    psp.dwSize = sizeof psp;
    psp.dwFlags = PSP_DLGINDIRECT | PSP_USETITLE;
    psp.pResource = (LPCDLGTEMPLATEA)words;
    psp.pfnDlgProc = page_proc;
    psp.pszTitle = title;
    return CreatePropertySheetPageA(&psp);
}

void mainCRTStartup(void)
{
    INITCOMMONCONTROLSEX icc = {sizeof icc, ICC_WIN95_CLASSES};
    PROPSHEETHEADERA psh;
    HPROPSHEETPAGE pages[3];
    WORD *p;
    CreateDirectoryA("C:\\SHEETDEF", 0);
    out = CreateFileA("C:\\SHEETDEF\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    InitCommonControlsEx(&icc);

    p = header(template_a, 3);
    p = item(p, LBS_NOTIFY | WS_BORDER | WS_VSCROLL | WS_TABSTOP, 10, 10, 120, 40, 200, 0x83, "");
    p = item(p, BS_PUSHBUTTON | WS_TABSTOP, 10, 60, 80, 14, 0xd1, 0x80, "Properties");
    item(p, BS_AUTOCHECKBOX | WS_TABSTOP, 10, 80, 80, 14, 202, 0x80, "Check");
    p = header(template_b, 3);
    p = item(p, ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 10, 10, 120, 14, 300, 0x81, "");
    p = item(p, BS_PUSHBUTTON | WS_TABSTOP, 10, 40, 80, 14, 301, 0x80, "Button");
    item(p, BS_AUTOCHECKBOX | WS_TABSTOP, 10, 60, 80, 14, 302, 0x80, "Check");
    p = header(template_c, 2);
    p = item(p, BS_PUSHBUTTON | WS_TABSTOP, 10, 10, 80, 14, 400, 0x80, "First");
    item(p, ES_AUTOHSCROLL | WS_BORDER | WS_TABSTOP, 10, 40, 120, 14, 401, 0x81, "");
    pages[0] = page(template_a, "Configuration");
    pages[1] = page(template_b, "Identification");
    pages[2] = page(template_c, "Third");
    ZeroMemory(&psh, sizeof psh);
    psh.dwSize = sizeof psh;
    psh.dwFlags = PSH_NOAPPLYNOW;
    psh.pszCaption = "Sheet Default";
    psh.nPages = 3;
    psh.phpage = pages;
    PropertySheetA(&psh);
    nested();
    line("done=1");
    if (serial != INVALID_HANDLE_VALUE && GetFileAttributesA("C:\\SHEETDEF\\NODONE") == (DWORD)-1)
    {
        DWORD n;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    ExitProcess(0);
}
