/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The limits of list boxes in a 32-bit program
 * (tools/test_listbox_limits_host.py).
 *
 * list32     LB_ADDSTRING of "x" into a list box until the answer is LB_ERR
 *            or LB_ERRSPACE, at most 70000 times: how many went in, the
 *            answer that ended it, LB_GETCOUNT; then LB_INSERTSTRING at the
 *            top, and LB_ADDSTRING again after LB_DELETESTRING of one item.
 * storage    LB_INITSTORAGE for a few items and for more than the limit.
 * setcount   LB_SETCOUNT of a list of a count only (LBS_NODATA) to 32767,
 *            32768 and 40000 items.
 * many       300 list boxes in one process: how many were made, how many
 *            took an item.
 * bad        LB_ADDSTRING, LB_INSERTSTRING and LB_FINDSTRING with a string
 *            pointer to memory that is not there (3039h), and with NULL; the
 *            length and the bytes of the item that went in.
 *
 * Every line goes into C:\LBLIM\RESULT.TXT and to COM1, the last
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

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void put(const char *s)
{
    DWORD n;
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, s, lstrlenA(s), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, s, lstrlenA(s), &n, 0);
}
static char line[1024];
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
    lstrcatA(line, "\r\n");
    put(line);
    line[0] = 0;
}

static HINSTANCE instance;
static HWND make(DWORD style)
{
    return CreateWindowExA(0, "LISTBOX", "", WS_POPUP | style, 0, 0, 100, 100, 0, 0, instance, 0);
}
static int lb(HWND list, UINT message, WPARAM wp, LPARAM lp)
{
    return (int)SendMessageA(list, message, wp, lp);
}

static void list32(void)
{
    HWND list = make(0);
    int count = 0, answer = 0;
    while (count < 70000)
    {
        answer = lb(list, LB_ADDSTRING, 0, (LPARAM) "x");
        if (answer < 0)
            break;
        ++count;
    }
    addf("list32.count=%d,answer=%d,getcount=%d", count, answer, lb(list, LB_GETCOUNT, 0, 0));
    addf(",insert=%d", lb(list, LB_INSERTSTRING, 0, (LPARAM) "x"));
    addf(",delete=%d", lb(list, LB_DELETESTRING, 5, 0));
    addf(",add=%d", lb(list, LB_ADDSTRING, 0, (LPARAM) "x"));
    addf(",count=%d", lb(list, LB_GETCOUNT, 0, 0));
    flush();
    DestroyWindow(list);
}

static void storage(void)
{
    HWND list = make(0);
    addf("storage.few=%d", lb(list, LB_INITSTORAGE, 100, 1000));
    addf(",many=%d", lb(list, LB_INITSTORAGE, 40000, 400000));
    addf(",count=%d", lb(list, LB_GETCOUNT, 0, 0));
    flush();
    DestroyWindow(list);
}

static void setcount(void)
{
    HWND list = make(LBS_NODATA | LBS_OWNERDRAWFIXED);
    static const int counts[] = {32767, 32768, 40000, 100};
    unsigned i;
    addf("setcount");
    for (i = 0; i < sizeof counts / sizeof *counts; ++i)
    {
        /* one after the other: the order of a call's arguments is the compiler's */
        const int set = lb(list, LB_SETCOUNT, counts[i], 0);
        addf(" %d=%d/%d", counts[i], set, lb(list, LB_GETCOUNT, 0, 0));
    }
    flush();
    DestroyWindow(list);
}

static HWND lists[300];
static void many(void)
{
    unsigned i, made = 0, added = 0;
    for (i = 0; i < 300; ++i)
    {
        lists[i] = make(0);
        if (lists[i])
        {
            ++made;
            if (lb(lists[i], LB_ADDSTRING, 0, (LPARAM) "x") == 0 && lb(lists[i], LB_GETCOUNT, 0, 0) == 1)
                ++added;
        }
    }
    addf("many.made=%u,added=%u", made, added);
    flush();
    for (i = 0; i < 300; ++i)
        if (lists[i])
            DestroyWindow(lists[i]);
}

/* The length of item `index` and its first bytes as hex, after a buffer
   of AAh. */
static void item(HWND list, int index)
{
    unsigned char text[64];
    int length = lb(list, LB_GETTEXTLEN, index, 0), i, got;
    memset(text, 0xaa, sizeof text);
    got = length >= 0 && length < 60 ? lb(list, LB_GETTEXT, index, (LPARAM)text) : -9;
    addf("/%d/%d/", length, got);
    for (i = 0; i < 4; ++i)
        addf("%02x", text[i]);
}
static void bad(void)
{
    HWND list = make(0);
    int answer;
    answer = lb(list, LB_ADDSTRING, 0, 0x3039);
    addf("bad.add=%d,count=%d", answer, lb(list, LB_GETCOUNT, 0, 0));
    if (answer >= 0)
        item(list, answer);
    answer = lb(list, LB_INSERTSTRING, 0, 0x3039);
    addf(",insert=%d,count=%d", answer, lb(list, LB_GETCOUNT, 0, 0));
    if (answer >= 0)
        item(list, answer);
    addf(",find=%d", lb(list, LB_FINDSTRING, (WPARAM)-1, 0x3039));
    answer = lb(list, LB_ADDSTRING, 0, 0);
    addf(",null=%d,count=%d", answer, lb(list, LB_GETCOUNT, 0, 0));
    if (answer >= 0)
        item(list, answer);
    flush();
    DestroyWindow(list);
    list = make(LBS_SORT);
    lb(list, LB_ADDSTRING, 0, (LPARAM) "b");
    lb(list, LB_ADDSTRING, 0, (LPARAM) "d");
    answer = lb(list, LB_ADDSTRING, 0, 0x3039);
    addf("bad.sorted=%d,count=%d", answer, lb(list, LB_GETCOUNT, 0, 0));
    if (answer >= 0)
        item(list, answer);
    flush();
    DestroyWindow(list);
}

void WINAPI mainCRTStartup(void)
{
    instance = GetModuleHandleA(0);
    CreateDirectoryA("C:\\LBLIM", 0);
    out = CreateFileA("C:\\LBLIM\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    list32();
    storage();
    setcount();
    many();
    bad();
    put("MEASURE_DONE\r\n");
    CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    ExitProcess(0);
}
