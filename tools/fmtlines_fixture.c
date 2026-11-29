/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * EM_FMTLINES of a multi-line edit that wraps its lines
 * (tools/test_fmtlines_host.py). The Notepad of Windows 98 sends
 * EM_FMTLINES(TRUE) to its edit when it starts with Word Wrap stored.
 *
 * A wrapping edit 100 pixels wide gets a text of several soft lines. The
 * program writes its text (CR as \r, LF as \n), GetWindowTextLength, the
 * line count, the start and length of line 1 and the selection:
 *   before            as it is
 *   on                after EM_FMTLINES(TRUE) (and its answer)
 *   typed             after EM_REPLACESEL at the end
 *   wider             after the edit became 160 pixels wide
 *   settext           after WM_SETTEXT of a new text
 *   off               after EM_FMTLINES(FALSE) (and its answer)
 *   created           EM_FMTLINES(TRUE) of a new, empty edit, then WM_SETTEXT
 *   single            EM_FMTLINES(TRUE) of a single-line edit
 *   removed           EM_FMTLINES(TRUE) and then FALSE, the caret behind the
 *                     text's last soft break
 *   given             WM_SETTEXT of a text with CR CR LF in it
 *   given.off         and EM_FMTLINES(FALSE) after it
 *   removed.range     EM_FMTLINES(TRUE) and FALSE, characters 20 to 25
 *                     selected
 *   removed.inside    the same with the caret between the CRs of the break
 *   inserted.range    EM_FMTLINES(TRUE) with characters 20 to 25 selected
 *   inserted.end      EM_FMTLINES(TRUE) with the caret at the end
 *   long              EM_SETSEL and EM_GETSEL at 4990 of a text of 5000
 *                     characters with a CR LF every 50
 *
 * C:\FMTL\RESULT.TXT and COM1 get the lines, the last on COM1
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static char line[4096];
static void addf(const char *format, ...)
{
    char piece[512];
    va_list list;
    va_start(list, format);
    wvsprintfA(piece, format, list);
    va_end(list);
    if (lstrlenA(line) + lstrlenA(piece) < (int)sizeof line - 3)
        lstrcatA(line, piece);
}
static void flush(void)
{
    DWORD n;
    lstrcatA(line, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, line, lstrlenA(line), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, line, lstrlenA(line), &n, 0);
    line[0] = 0;
}
static void state(const char *name, HWND e, int answer)
{
    char text[1024], *p;
    DWORD start = 0, end = 0;
    int length = GetWindowTextLengthA(e), got = GetWindowTextA(e, text, sizeof text);
    int index = (int)SendMessageA(e, EM_LINEINDEX, 1, 0);
    addf("%s=answer %d|length %d,%d|lines %d|line1 %d,%d", name, answer, length, got,
         (int)SendMessageA(e, EM_GETLINECOUNT, 0, 0), index, (int)SendMessageA(e, EM_LINELENGTH, index, 0));
    SendMessageA(e, EM_GETSEL, (WPARAM)&start, (LPARAM)&end);
    addf("|sel %d,%d|text ", (int)start, (int)end);
    for (p = text; *p; ++p)
        addf(*p == '\r' ? "\\r" : *p == '\n' ? "\\n" : "%c", *p);
    flush();
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    HWND parent, e;
    DWORD n;
    int answer;
    CreateDirectoryA("C:\\FMTL", 0);
    out = CreateFileA("C:\\FMTL\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&c, 0, sizeof c);
    c.lpfnWndProc = DefWindowProcA;
    c.hInstance = GetModuleHandleA(0);
    c.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    c.lpszClassName = "FmtLines";
    RegisterClassA(&c);
    parent = CreateWindowExA(WS_EX_TOPMOST, "FmtLines", "FmtLines", WS_POPUP | WS_VISIBLE, 20, 20, 300, 200, 0, 0,
                             c.hInstance, 0);
    e = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL, 10, 10, 100,
                        150, parent, 0, c.hInstance, 0);
    SetWindowTextA(e, "one two three four five six\r\nseven eight");
    state("before", e, 0);
    answer = (int)SendMessageA(e, EM_FMTLINES, TRUE, 0);
    state("on", e, answer);
    SendMessageA(e, EM_SETSEL, 0x7fff, 0x7fff);
    SendMessageA(e, EM_REPLACESEL, FALSE, (LPARAM)" nine ten eleven");
    state("typed", e, 0);
    SetWindowPos(e, 0, 0, 0, 160, 150, SWP_NOMOVE | SWP_NOZORDER);
    state("wider", e, 0);
    SetWindowTextA(e, "alpha beta gamma delta epsilon zeta");
    state("settext", e, 0);
    answer = (int)SendMessageA(e, EM_FMTLINES, FALSE, 0);
    state("off", e, answer);
    DestroyWindow(e);
    e = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL, 10, 10, 100,
                        150, parent, 0, c.hInstance, 0);
    answer = (int)SendMessageA(e, EM_FMTLINES, TRUE, 0);
    SetWindowTextA(e, "one two three four five six");
    state("created", e, answer);
    DestroyWindow(e);
    e = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_AUTOHSCROLL, 10, 10, 100, 24, parent, 0,
                        c.hInstance, 0);
    SetWindowTextA(e, "one two three four five six");
    answer = (int)SendMessageA(e, EM_FMTLINES, TRUE, 0);
    state("single", e, answer);
    DestroyWindow(e);
    /* The soft breaks taken out again, and a CR CR LF the program put into
       the text itself. */
    e = CreateWindowExA(0, "EDIT", "", WS_CHILD | WS_VISIBLE | WS_BORDER | ES_MULTILINE | ES_AUTOVSCROLL, 10, 10, 100,
                        150, parent, 0, c.hInstance, 0);
    SetWindowTextA(e, "one two three four five six\r\nseven eight");
    SendMessageA(e, EM_FMTLINES, TRUE, 0);
    SendMessageA(e, EM_SETSEL, 40, 40);
    answer = (int)SendMessageA(e, EM_FMTLINES, FALSE, 0);
    state("removed", e, answer);
    SetWindowTextA(e, "one\r\r\ntwo\r\nthree");
    state("given", e, 0);
    answer = (int)SendMessageA(e, EM_FMTLINES, FALSE, 0);
    state("given.off", e, answer);
    /* Where the selection goes when the breaks go: a range behind the soft
       break, and a caret inside it. */
    SetWindowTextA(e, "one two three four five six\r\nseven eight");
    SendMessageA(e, EM_FMTLINES, TRUE, 0);
    SendMessageA(e, EM_SETSEL, 20, 25);
    answer = (int)SendMessageA(e, EM_FMTLINES, FALSE, 0);
    state("removed.range", e, answer);
    SetWindowTextA(e, "one two three four five six\r\nseven eight");
    SendMessageA(e, EM_FMTLINES, TRUE, 0);
    SendMessageA(e, EM_SETSEL, 15, 15);
    answer = (int)SendMessageA(e, EM_FMTLINES, FALSE, 0);
    state("removed.inside", e, answer);
    /* The same on the way in: a range behind the place of the break, and the
       caret at the end. */
    SetWindowTextA(e, "one two three four five six\r\nseven eight");
    SendMessageA(e, EM_SETSEL, 20, 25);
    answer = (int)SendMessageA(e, EM_FMTLINES, TRUE, 0);
    state("inserted.range", e, answer);
    SendMessageA(e, EM_FMTLINES, FALSE, 0);
    SendMessageA(e, EM_SETSEL, 40, 40);
    answer = (int)SendMessageA(e, EM_FMTLINES, TRUE, 0);
    state("inserted.end", e, answer);
    /* A selection far into a long text with line breaks. */
    {
        static char big[5001];
        DWORD a = 0, b = 0;
        int i;
        for (i = 0; i < 5000; ++i)
            big[i] = (char)(i % 50 == 48 ? '\r' : i % 50 == 49 ? '\n' : 'a' + i % 26);
        big[5000] = 0;
        SetWindowTextA(e, big);
        SendMessageA(e, EM_SETSEL, 4990, 4995);
        SendMessageA(e, EM_GETSEL, (WPARAM)&a, (LPARAM)&b);
        addf("long=length %d|sel %d,%d", GetWindowTextLengthA(e), (int)a, (int)b);
        flush();
    }
    lstrcpyA(line, "done=1");
    flush();
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
    ExitProcess(0);
}
