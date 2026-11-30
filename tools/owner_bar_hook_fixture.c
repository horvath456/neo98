/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * OWNBARHK.DLL, the hooks of another process for tools/owner_bar_fixture.c
 * (tools/test_owner_bar_host.py, docs/FRAME-PAINT.md).
 *
 * The host process of tools/owner_bar_fixture.c sets WH_CBT, WH_CALLWNDPROC
 * and WH_GETMESSAGE for every thread of the session out of this DLL, as a
 * shell that restyles the windows of other programs does. Windows loads it
 * into every process whose thread the hooks reach. Each procedure counts
 * what it sees, per process, in the named mapping "OwnBarCounts": the
 * messages WH_CALLWNDPROC passes (all of them, the WM_DRAWITEM and
 * WM_MEASUREITEM of menus, WM_NCPAINT), the messages WH_GETMESSAGE passes,
 * and the WH_CBT calls.
 *
 * With the word "adopt" set in the mapping the DLL also does what such a
 * shell does to the program it restyles: at HCBT_ACTIVATE of a top-level
 * window with a menu it puts a procedure of its own in front of the window
 * and of its first child that is an edit control, turns the text items of
 * the menu bar into owner-drawn ones, draws them itself (WM_MEASUREITEM
 * with a window DC, WM_DRAWITEM with DrawText) and calls DrawMenuBar.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

typedef struct
{
    DWORD process;
    LONG calls, draws, measures, ncpaints, gets, cbts;
    LONG length;
    char log[244];
} Counts;
typedef struct
{
    LONG adopt;
    HHOOK cbt, call, get;
    Counts slot[16];
} Shared;

static Shared *shared;
static Counts *mine;

static Counts *slot(void)
{
    int i;
    DWORD id = GetCurrentProcessId();
    if (!shared)
    {
        HANDLE map = OpenFileMappingA(FILE_MAP_WRITE, FALSE, "OwnBarCounts");
        if (map) shared = (Shared *)MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, sizeof(Shared));
        if (!shared) return 0;
    }
    if (mine && mine->process == id) return mine;
    for (i = 0; i < 16; ++i)
        if (shared->slot[i].process == id) return mine = &shared->slot[i];
    for (i = 0; i < 16; ++i)
        if (!shared->slot[i].process || shared->slot[i].process == ~0u)
        {
            shared->slot[i].process = id;
            return mine = &shared->slot[i];
        }
    return 0;
}

/* ---- adopt: a menu bar the DLL draws ---- */
static HWND adopted, adopted_edit;
static WNDPROC adopted_original, edit_original;
static char texts[16][64];
static int text_count;

static LRESULT CALLBACK edit_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    return CallWindowProcA(edit_original, w, message, wp, lp);
}
static LRESULT CALLBACK adopted_procedure(HWND w, UINT message, WPARAM wp, LPARAM lp)
{
    if (message == WM_MEASUREITEM && ((MEASUREITEMSTRUCT *)lp)->CtlType == ODT_MENU)
    {
        MEASUREITEMSTRUCT *m = (MEASUREITEMSTRUCT *)lp;
        HDC dc = GetDC(w);
        SIZE size;
        const char *text = m->itemData < 16 ? texts[m->itemData] : "?";
        GetTextExtentPoint32A(dc, text, lstrlenA(text), &size);
        ReleaseDC(w, dc);
        m->itemWidth = size.cx + 12;
        m->itemHeight = GetSystemMetrics(SM_CYMENU) - 1;
        return TRUE;
    }
    if (message == WM_DRAWITEM && ((DRAWITEMSTRUCT *)lp)->CtlType == ODT_MENU)
    {
        DRAWITEMSTRUCT *d = (DRAWITEMSTRUCT *)lp;
        const char *text = d->itemData < 16 ? texts[d->itemData] : "?";
        HBRUSH brush = CreateSolidBrush(GetSysColor(d->itemState & ODS_SELECTED ? COLOR_HIGHLIGHT : COLOR_MENU));
        FillRect(d->hDC, &d->rcItem, brush);
        DeleteObject(brush);
        SetBkMode(d->hDC, TRANSPARENT);
        SetTextColor(d->hDC, GetSysColor(d->itemState & ODS_SELECTED ? COLOR_HIGHLIGHTTEXT : COLOR_MENUTEXT));
        DrawTextA(d->hDC, text, -1, &d->rcItem, DT_SINGLELINE | DT_VCENTER | DT_CENTER);
        return TRUE;
    }
    return CallWindowProcA(adopted_original, w, message, wp, lp);
}
static void adopt(HWND w)
{
    HMENU menu = GetMenu(w);
    HWND child;
    int i, count;
    char name[32];
    if (adopted || !menu || (GetWindowLongA(w, GWL_STYLE) & WS_CHILD)) return;
    adopted = w;
    adopted_original = (WNDPROC)SetWindowLongA(w, GWL_WNDPROC, (LONG)adopted_procedure);
    for (child = GetWindow(w, GW_CHILD); child; child = GetWindow(child, GW_HWNDNEXT))
    {
        GetClassNameA(child, name, sizeof name);
        if (!lstrcmpiA(name, "Edit"))
        {
            adopted_edit = child;
            edit_original = (WNDPROC)SetWindowLongA(child, GWL_WNDPROC, (LONG)edit_procedure);
            break;
        }
    }
    count = GetMenuItemCount(menu);
    for (i = 0; i < count && text_count < 16; ++i)
    {
        MENUITEMINFOA item;
        ZeroMemory(&item, sizeof item);
        item.cbSize = sizeof item;
        item.fMask = MIIM_TYPE;
        item.dwTypeData = texts[text_count];
        item.cch = sizeof texts[0];
        if (!GetMenuItemInfoA(menu, i, TRUE, &item) || (item.fType & (MFT_BITMAP | MFT_OWNERDRAW | MFT_SEPARATOR)))
            continue;
        item.fMask = MIIM_TYPE | MIIM_DATA;
        item.fType = (item.fType & (MFT_RIGHTJUSTIFY | MFT_MENUBREAK | MFT_MENUBARBREAK)) | MFT_OWNERDRAW;
        item.dwItemData = text_count++;
        item.dwTypeData = 0;
        item.cch = 0;
        SetMenuItemInfoA(menu, i, TRUE, &item);
    }
    DrawMenuBar(w);
}

/* The order of the frame's messages of the program the DLL adopted: A1 A0
   WM_NCACTIVATE of its window, P(1) or P(l,t,r,b) its WM_NCPAINT with the
   box of the region in window coordinates, p the WM_NCPAINT of a child,
   D a WM_DRAWITEM of the menu bar. */
static void note(Counts *c, const CWPSTRUCT *m)
{
    char text[40];
    text[0] = 0;
    if (m->message == WM_DRAWITEM)
        lstrcpyA(text, "D");
    else if (m->message == WM_NCACTIVATE && m->hwnd == adopted)
        wsprintfA(text, "A%d", m->wParam != 0);
    else if (m->message == WM_NCPAINT && m->hwnd == adopted)
    {
        RECT box, r;
        GetWindowRect(m->hwnd, &r);
        if (m->wParam == 1 || !GetRgnBox((HRGN)m->wParam, &box))
            lstrcpyA(text, "P(1)");
        else
            wsprintfA(text, "P(%d,%d,%d,%d)", box.left - r.left, box.top - r.top, box.right - r.left, box.bottom - r.top);
    }
    else if (m->message == WM_NCPAINT)
        lstrcpyA(text, "p");
    if (c->length + lstrlenA(text) < (LONG)sizeof c->log - 1)
    {
        lstrcpyA(c->log + c->length, text);
        c->length += lstrlenA(text);
    }
}
__declspec(dllexport) LRESULT CALLBACK OwnBarCbt(int code, WPARAM wp, LPARAM lp)
{
    Counts *c = slot();
    if (code >= 0 && c)
    {
        ++c->cbts;
        if (code == HCBT_ACTIVATE && shared->adopt) adopt((HWND)wp);
    }
    return CallNextHookEx(shared ? shared->cbt : 0, code, wp, lp);
}
__declspec(dllexport) LRESULT CALLBACK OwnBarCall(int code, WPARAM wp, LPARAM lp)
{
    Counts *c = slot();
    if (code >= 0 && c)
    {
        const CWPSTRUCT *m = (const CWPSTRUCT *)lp;
        ++c->calls;
        if (m->message == WM_DRAWITEM && ((DRAWITEMSTRUCT *)m->lParam)->CtlType == ODT_MENU) ++c->draws;
        if (m->message == WM_MEASUREITEM && ((MEASUREITEMSTRUCT *)m->lParam)->CtlType == ODT_MENU) ++c->measures;
        if (m->message == WM_NCPAINT) ++c->ncpaints;
        if (shared->adopt && adopted && (m->message == WM_NCPAINT || m->message == WM_NCACTIVATE ||
                                         (m->message == WM_DRAWITEM && m->hwnd == adopted)))
            note(c, m);
    }
    return CallNextHookEx(shared ? shared->call : 0, code, wp, lp);
}
__declspec(dllexport) LRESULT CALLBACK OwnBarGet(int code, WPARAM wp, LPARAM lp)
{
    Counts *c = slot();
    if (code >= 0 && c) ++c->gets;
    return CallNextHookEx(shared ? shared->get : 0, code, wp, lp);
}

BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    (void)instance;
    (void)reserved;
    if (reason == DLL_PROCESS_DETACH && adopted && IsWindow(adopted))
    {
        SetWindowLongA(adopted, GWL_WNDPROC, (LONG)adopted_original);
        if (adopted_edit && IsWindow(adopted_edit)) SetWindowLongA(adopted_edit, GWL_WNDPROC, (LONG)edit_original);
    }
    return TRUE;
}
