/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Enter on a push button of a property sheet's page
   (tools/test_sheet_enter_host.py, docs/PROPERTY-SHEET-KEYS.md).

   A property sheet with one page; the page holds a push button (id 100) and
   a check box (id 101). Once the sheet is up, the page puts the focus on the
   button and posts it WM_KEYDOWN and WM_KEYUP of Enter; the sheet's message
   loop hands them to IsDialogMessage of the sheet, which sends WM_COMMAND
   with the button's ID to the sheet, and the sheet passes it to its page.
   Then the same with the focus on the check box: Enter is the sheet's
   default button (OK) and ends the sheet. Prints SHEET ENTER first=N
   (presses after the first Enter), the default IDs of sheet and page and
   the button's style then, and button=N ok=N result=N at the end, with
   OutputDebugStringA and into C:\SHEETENT.TXT. */
#include <windows.h>
#include <commctrl.h>

static int clicked, step, ended_ok, first;
static DWORD sheet_def, page_def, button_style;
static HWND page;

static INT_PTR CALLBACK page_proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m)
    {
    case WM_INITDIALOG:
        page = h;
        SetTimer(h, 1, 300, 0);
        return TRUE;
    case WM_TIMER:
        if (step == 0)
        {
            HWND button = GetDlgItem(h, 100);
            SetFocus(button);
            PostMessageA(button, WM_KEYDOWN, VK_RETURN, 0x001c0001);
            PostMessageA(button, WM_KEYUP, VK_RETURN, 0xc01c0001);
        }
        else if (step == 1)
        {
            HWND check = GetDlgItem(h, 101);
            /* what the first Enter left: the presses so far, the default
               IDs of sheet and page, the button's style */
            first = clicked;
            sheet_def = (DWORD)SendMessageA(GetParent(h), DM_GETDEFID, 0, 0);
            page_def = (DWORD)SendMessageA(h, DM_GETDEFID, 0, 0);
            button_style = (DWORD)GetWindowLongA(GetDlgItem(h, 100), GWL_STYLE) & 0xff;
            SetFocus(check);
            PostMessageA(check, WM_KEYDOWN, VK_RETURN, 0x001c0001);
            PostMessageA(check, WM_KEYUP, VK_RETURN, 0xc01c0001);
        }
        else
        {
            KillTimer(h, 1);
            PostMessageA(GetParent(h), PSM_PRESSBUTTON, PSBTN_CANCEL, 0);
        }
        ++step;
        return TRUE;
    case WM_COMMAND:
        if (LOWORD(w) == 100 && HIWORD(w) == BN_CLICKED) ++clicked;
        return TRUE;
    case WM_NOTIFY:
        if (((NMHDR *)l)->code == PSN_APPLY) { KillTimer(h, 1); ended_ok = 1; }
        return FALSE;
    }
    return FALSE;
}

/* The page's template: a dialog with DS_CONTROL, a push button and a check
   box, built in memory. */
static WORD template_words[256];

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

void mainCRTStartup(void)
{
    PROPSHEETPAGEA psp; PROPSHEETHEADERA psh; HPROPSHEETPAGE pages[1];
    WORD *p = template_words; char text[200]; DWORD n; HANDLE f; INT_PTR result;
    INITCOMMONCONTROLSEX icc = {sizeof icc, ICC_WIN95_CLASSES};
    InitCommonControlsEx(&icc);
    *(DWORD *)p = DS_CONTROL | WS_CHILD | DS_SETFONT; p += 2;
    *(DWORD *)p = 0; p += 2;
    *p++ = 2; *p++ = 0; *p++ = 0; *p++ = 200; *p++ = 100;
    *p++ = 0; *p++ = 0; *p++ = 0;
    *p++ = 8; { const char *face = "MS Sans Serif"; while (*face) *p++ = (WORD)*face++; *p++ = 0; }
    p = item(p, BS_PUSHBUTTON | WS_TABSTOP, 10, 10, 80, 14, 100, 0x80, "Button");
    p = item(p, BS_AUTOCHECKBOX | WS_TABSTOP, 10, 40, 80, 14, 101, 0x80, "Check");
    ZeroMemory(&psp, sizeof psp);
    psp.dwSize = sizeof psp; psp.dwFlags = PSP_DLGINDIRECT; psp.pResource = (LPCDLGTEMPLATEA)template_words;
    psp.pfnDlgProc = page_proc; psp.pszTitle = "Page";
    pages[0] = CreatePropertySheetPageA(&psp);
    ZeroMemory(&psh, sizeof psh);
    psh.dwSize = sizeof psh; psh.dwFlags = PSH_NOAPPLYNOW; psh.pszCaption = "Sheet Enter";
    psh.nPages = 1; psh.phpage = pages;
    result = PropertySheetA(&psh);
    wsprintfA(text, "SHEET ENTER first=%d sheetdef=%08x pagedef=%08x style=%02x button=%d ok=%d result=%d",
              first, sheet_def, page_def, button_style, clicked, ended_ok, (int)result);
    OutputDebugStringA(text);
    f = CreateFileA("C:\\SHEETENT.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(f, text, lstrlenA(text), &n, 0); CloseHandle(f);
    ExitProcess(0);
}
