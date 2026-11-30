/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The character sets of the font enumeration and the Script list of the
 * Font dialog, compared with Windows 98 SE (tools/test_font_script_host.py).
 *
 * E  EnumFontFamiliesExA with DEFAULT_CHARSET and other sets, with and
 *    without a face: one line per record (face, type, set, script, the
 *    largest width).
 * D  ChooseFontA: for each of a list of faces, chosen in the face list as a
 *    user does, the items of the Script list and the one selected.
 * G  the monochrome bitmap DrawState gives an output procedure, before and
 *    after an item larger than it.
 *
 * Every line goes into C:\MEAS\FONTSCR.TXT, the last is "done". Under QEMU a
 * program of the measurement starts it and waits for it.
 */
#include <windows.h>
#include <commdlg.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void say(const char *format, ...)
{
    char text[1024];
    DWORD n;
    va_list list;
    va_start(list, format);
    wvsprintfA(text, format, list);
    va_end(list);
    lstrcatA(text, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, text, lstrlenA(text), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, text, lstrlenA(text), &n, 0);
}

/* ---- E: EnumFontFamiliesExA ------------------------------------------------ */
static int CALLBACK ex_proc(const LOGFONTA *lf, const TEXTMETRICA *tm, DWORD type, LPARAM l)
{
    const ENUMLOGFONTEXA *e = (const ENUMLOGFONTEXA *)lf;
    const NEWTEXTMETRICEXA *n = (const NEWTEXTMETRICEXA *)tm;
    (void)l;
    say(" '%s' t=%u cs=%u/%u script='%s' max=%d avg=%d h=%d ntm=%08x", lf->lfFaceName, (unsigned)type,
        lf->lfCharSet, tm->tmCharSet, e->elfScript, (int)tm->tmMaxCharWidth, (int)tm->tmAveCharWidth,
        (int)tm->tmHeight, (unsigned)(type & TRUETYPE_FONTTYPE ? n->ntmTm.ntmFlags : 0));
    return 1;
}
static void enumerate(void)
{
    static const struct
    {
        BYTE charset;
        const char *face;
    } cases[] = {{DEFAULT_CHARSET, ""},         {ANSI_CHARSET, ""},           {EASTEUROPE_CHARSET, ""},
                 {GREEK_CHARSET, ""},           {THAI_CHARSET, ""},           {SYMBOL_CHARSET, ""},
                 {DEFAULT_CHARSET, "Tahoma"},   {DEFAULT_CHARSET, "Symbol"},  {DEFAULT_CHARSET, "MS Sans Serif"},
                 {EASTEUROPE_CHARSET, "Arial"}, {THAI_CHARSET, "Arial"},      {RUSSIAN_CHARSET, "Lucida Console"},
                 {HEBREW_CHARSET, "Courier New"}};
    HDC screen = GetDC(0);
    for (unsigned i = 0; i < sizeof cases / sizeof cases[0]; ++i)
    {
        LOGFONTA lf;
        ZeroMemory(&lf, sizeof lf);
        lf.lfCharSet = cases[i].charset;
        lstrcpyA(lf.lfFaceName, cases[i].face);
        say("EnumFontFamiliesExA %u '%s'", cases[i].charset, cases[i].face);
        say(" = %d", EnumFontFamiliesExA(screen, &lf, (FONTENUMPROCA)ex_proc, 0, 0));
    }
    ReleaseDC(0, screen);
}

/* ---- D: the Script list of ChooseFontA ------------------------------------- */
static const char *faces[] = {"Arial", "Tahoma", "Symbol", "MS Sans Serif", "Courier New", "Lucida Console",
                              "Wingdings", "Times New Roman", "Fixedsys", "Verdana"};
static void scripts(HWND dialog, const char *face)
{
    HWND list = GetDlgItem(dialog, 0x470), script = GetDlgItem(dialog, 0x474);
    int at = (int)SendMessageA(list, CB_FINDSTRINGEXACT, (WPARAM)-1, (LPARAM)face);
    if (at < 0)
    {
        say("face '%s' not listed", face);
        return;
    }
    SendMessageA(list, CB_SETCURSEL, at, 0);
    SendMessageA(dialog, WM_COMMAND, MAKEWPARAM(0x470, CBN_SELCHANGE), (LPARAM)list);
    int count = (int)SendMessageA(script, CB_GETCOUNT, 0, 0), chosen = (int)SendMessageA(script, CB_GETCURSEL, 0, 0);
    say("face '%s' scripts=%d selected=%d enabled=%d", face, count, chosen, IsWindowEnabled(script) ? 1 : 0);
    for (int i = 0; i < count; ++i)
    {
        char text[80];
        text[0] = 0;
        SendMessageA(script, CB_GETLBTEXT, i, (LPARAM)text);
        say(" %d '%s'", i, text);
    }
    char sample[80];
    GetDlgItemTextA(dialog, 0x444, sample, sizeof sample);
    say(" sample '%s'", sample);
}
static UINT_PTR CALLBACK hook(HWND dialog, UINT message, WPARAM w, LPARAM l)
{
    (void)w;
    (void)l;
    if (message == WM_INITDIALOG)
    {
        PostMessageA(dialog, WM_APP, 0, 0);
        return TRUE;
    }
    if (message == WM_APP)
    {
        for (unsigned i = 0; i < sizeof faces / sizeof faces[0]; ++i)
            scripts(dialog, faces[i]);
        PostMessageA(dialog, WM_COMMAND, IDCANCEL, (LPARAM)GetDlgItem(dialog, IDCANCEL));
        return TRUE;
    }
    return FALSE;
}
static void dialog(DWORD flags, const char *tag)
{
    LOGFONTA lf;
    CHOOSEFONTA cf;
    ZeroMemory(&lf, sizeof lf);
    ZeroMemory(&cf, sizeof cf);
    lstrcpyA(lf.lfFaceName, "Arial");
    lf.lfHeight = -13;
    cf.lStructSize = sizeof cf;
    cf.lpLogFont = &lf;
    cf.Flags = flags | CF_ENABLEHOOK | CF_INITTOLOGFONTSTRUCT;
    cf.lpfnHook = hook;
    say("ChooseFont %s flags=%x", tag, (unsigned)cf.Flags);
    BOOL r = ChooseFontA(&cf);
    say(" = %d error=%x", r, (unsigned)CommDlgExtendedError());
}

/* ---- G: the size of USER's monochrome bitmap ------------------------------- */
static BOOL CALLBACK state_proc(HDC dc, LPARAM data, WPARAM word, int cx, int cy)
{
    BITMAP bm;
    ZeroMemory(&bm, sizeof bm);
    GetObjectA(GetCurrentObject(dc, OBJ_BITMAP), sizeof bm, &bm);
    (void)word;
    say(" state %u cx=%d cy=%d bm=%dx%dx%d", (unsigned)data, cx, cy, (int)bm.bmWidth, (int)bm.bmHeight,
        (int)bm.bmBitsPixel);
    return TRUE;
}
static void growth(void)
{
    HDC screen = GetDC(0), mem = CreateCompatibleDC(screen);
    HBITMAP b = CreateCompatibleBitmap(screen, 700, 100), keep = SelectObject(mem, b);
    static const int sizes[][2] = {{30, 12}, {319, 18}, {320, 18}, {400, 30}, {10, 10}, {200, 60}, {500, 20}};
    say("DrawState sizes");
    for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; ++i)
        DrawStateA(mem, 0, state_proc, i, 0, 0, 0, sizes[i][0], sizes[i][1], DST_COMPLEX | DSS_DISABLED);
    SelectObject(mem, keep);
    DeleteObject(b);
    DeleteDC(mem);
    ReleaseDC(0, screen);
}

void WINAPI mainCRTStartup(void)
{
    CreateDirectoryA("C:\\MEAS", 0);
    out = CreateFileA("C:\\MEAS\\FONTSCR.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    say("== E");
    enumerate();
    say("== D");
    dialog(CF_SCREENFONTS, "screen");
    dialog(CF_SCREENFONTS | CF_EFFECTS, "effects");
    say("== G");
    growth();
    say("done");
    CloseHandle(out);
    ExitProcess(0);
}
