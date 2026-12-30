/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Guest side of tools/test_lstrcmp_host.py: lstrcmpA and lstrcmpiA of pairs of
   strings, of no string and of strings that cannot be read. Each line of
   C:\LSTRCMP.TXT is "name=lstrcmpA lstrcmpiA", an error follows after a slash. */
#include <windows.h>

static HANDLE file;

static void put(const char *line)
{
    DWORD done;
    WriteFile(file, line, lstrlenA(line), &done, 0);
}
static int text(char *at, int (WINAPI *compare)(LPCSTR, LPCSTR), const char *a, const char *b)
{
    int value;
    DWORD error;
    SetLastError(0);
    value = compare(a, b);
    error = GetLastError();
    return error ? wsprintfA(at, " %d/%lu", value, error) : wsprintfA(at, " %d", value);
}
static void pair(const char *name, const char *a, const char *b)
{
    char line[100];
    int n = wsprintfA(line, "%s=", name);
    n += text(line + n, lstrcmpA, a, b);
    n += text(line + n, lstrcmpiA, a, b);
    lstrcpyA(line + n, "\r\n");
    put(line);
}
void mainCRTStartup(void)
{
    static const char *const words[] = {"MouseDrv.dll", "CopyFiles", "win98_install", "copyfiles", "WIN98_INSTALL"};
    char *pages, *end;
    DWORD before, started;
    char line[60];
    int i, sum = 0;
    file = CreateFileA("C:\\LSTRCMP.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (file == INVALID_HANDLE_VALUE) ExitProcess(3);
    pair("same", "Windows", "Windows");
    pair("case", "copyfiles", "CopyFiles");
    pair("case_back", "CopyFiles", "copyfiles");
    pair("capital_later_letter", "B", "a");
    pair("underscore", "win_a", "wina");
    pair("digits", "10", "9");
    pair("digit_letter", "9", "A");
    pair("hyphen", "co-op", "coop");
    pair("hyphen_back", "coop", "co-op");
    pair("hyphen_other", "a-c", "ab");
    pair("umlaut", "\xe4", "a");
    pair("umlaut_b", "\xe4", "b");
    pair("umlaut_case", "\xc4" "b", "\xe4" "b");
    pair("sharp_s", "\xdf", "ss");
    pair("shorter", "abc", "abcd");
    pair("empty", "", "a");
    pair("both_empty", "", "");
    pair("null_left", 0, "a");
    pair("null_right", "a", 0);
    pair("null_both", 0, 0);
    /* "abc" without an end in front of a page that cannot be read. */
    pages = VirtualAlloc(0, 0x2000, MEM_RESERVE, PAGE_NOACCESS);
    if (!pages || !VirtualAlloc(pages, 0x1000, MEM_COMMIT, PAGE_READWRITE)) ExitProcess(4);
    end = pages + 0x1000 - 3;
    end[0] = 'a'; end[1] = 'b'; end[2] = 'c';
    pair("no_page", pages + 0x1000, "a");
    pair("no_end", end, "abcd");
    pair("no_end_but_other", end, "abb");
    before = GetTickCount();
    while ((started = GetTickCount()) == before) {}
    for (i = 0; i < 200000; ++i) sum += lstrcmpiA(words[i % 5], words[(i / 5) % 5]);
    wsprintfA(line, "time=%lu\r\ndone=%d\r\n", GetTickCount() - started, sum);
    put(line);
    CloseHandle(file);
    ExitProcess(0);
}
