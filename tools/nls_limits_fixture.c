/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * KERNEL32's table of loaded locales and the names of code pages
 * (tools/test_nls_limits_host.py, docs/LOCALES.md). The program starts
 * copies of itself, each a new process that has loaded no locale yet:
 *
 *   one N K      asks the locale N of the registry's list one way (K) and
 *                writes 1 or 0: what a locale answers asked first
 *   walk K       asks every locale of the list in its order one way and
 *                writes a 1 or 0 for each, then asks the first locale, the
 *                user's and 0409 again
 *   failfirst    first the locales the registry names without a name (not
 *                installed), then the walk
 *   same         0409 and 0407 two hundred times each, then the walk
 *   program      what a program asks at its start (the user's and the
 *                system's locale, their formats, CompareString), then the
 *                walk
 *   hold N       loads N locales from the end of the list and keeps them
 *                while another process walks
 *   sweden       Swedish and its neighbours asked first
 *
 * The ways K: e LOCALE_SENGLANGUAGE (out of LOCALE.NLS), l LOCALE_SLANGUAGE
 * (out of KERNEL32's string table), v IsValidLocale(LCID_INSTALLED), s
 * IsValidLocale(LCID_SUPPORTED), d GetDateFormatA, c CompareStringA (not
 * for a locale with compressions in the code page's file, Danish and
 * Norwegian "aa" or traditional Spanish "ch" and "ll", the list "sorted"
 * marks them +, nor for one whose ANSI code page is not 1252: "-").
 *
 * The first process also writes what GetCPInfoExA answers for a set of
 * code pages, when KERNEL32 has the function (Windows 95 has not).
 *
 * The lines go into C:\NLSLIMIT.TXT and, when it opens, to COM1; the last
 * is MEASURE_DONE (the same program measures the real Windows under QEMU).
 */
#include <windows.h>

/* The compiler calls it for the structures this program clears. */
void *memset(void *to, int value, unsigned int size)
{
    volatile char *at = to;
    while (size--)
        *at++ = (char)value;
    return to;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void put(const char *s)
{
    DWORD n;
    WriteFile(out, s, lstrlenA(s), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, s, lstrlenA(s), &n, 0);
}

static DWORD lcids[400];
static char named[400];
static int count;
static void registry(const char *path)
{
    HKEY key;
    char name[300], data[300];
    DWORD i, n, d, type, lcid;
    if (RegOpenKeyExA(HKEY_LOCAL_MACHINE, path, 0, KEY_READ, &key))
        return;
    for (i = 0;; i++) {
        int j, good;
        n = sizeof name;
        d = sizeof data;
        if (RegEnumValueA(key, i, name, &n, 0, &type, (BYTE *)data, &d))
            break;
        good = lstrlenA(name) == 8;
        lcid = 0;
        for (j = 0; good && j < 8; j++) {
            char c = name[j];
            int v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10
                    : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            good = v >= 0;
            lcid = lcid << 4 | (v & 15);
        }
        if (good && count < 400) {
            lcids[count] = lcid;
            named[count++] = type == REG_SZ && d > 1 && data[0];
        }
    }
    RegCloseKey(key);
}

/* The locales with a sort order of their own: the list of overrides in
 * the ANSI code page's file (its header's DWORD 18 points to a count and
 * pairs of locale and offset, in WORDs). */
static DWORD sorted[64], compressed[64];
static int sorted_count, compressed_count;
static void sort_overrides(void)
{
    static BYTE data[65536];
    DWORD n = 0, at, i, total;
    HANDLE in = CreateFileA("C:\\WINDOWS\\SYSTEM\\CP_1252.NLS", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (in == INVALID_HANDLE_VALUE)
        return;
    ReadFile(in, data, sizeof data, &n, 0);
    CloseHandle(in);
    if (n < 96)
        return;
    at = *(DWORD *)(data + 18 * 4) * 2;
    if (at + 4 > n)
        return;
    total = *(DWORD *)(data + at);
    for (i = 0; i < total && sorted_count < 64 && at + 12 + i * 8 <= n; i++) {
        /* The record of the locale: DWORD 1 and the word at 16h are those
           of its compressions (Danish "aa", traditional Spanish "ch"). */
        DWORD record = at + *(DWORD *)(data + at + 8 + i * 8) * 2;
        sorted[sorted_count] = *(DWORD *)(data + at + 4 + i * 8);
        if (record + 26 <= n && (*(DWORD *)(data + record + 4) || *(WORD *)(data + record + 22)))
            compressed[compressed_count++] = sorted[sorted_count];
        sorted_count++;
    }
}

static int with_compressions(DWORD lcid)
{
    int i;
    for (i = 0; i < compressed_count; i++)
        if (compressed[i] == lcid)
            return 1;
    return 0;
}

/* 1 or 0, or -1 for a comparison this program leaves out: in a locale with
 * compressions or of an ANSI code page other than 1252 (those are the
 * subject of tools/compare_locale_fixture.c). */
static int ask(DWORD lcid, char kind)
{
    char text[300];
    if (kind == 'c' && (with_compressions(lcid) ||
                        (GetLocaleInfoA(lcid, LOCALE_IDEFAULTANSICODEPAGE, text, sizeof text) &&
                         lstrcmpA(text, "1252"))))
        return -1;
    SYSTEMTIME day = { 2001, 2, 6, 3, 15, 4, 5, 0 };
    switch (kind) {
    case 'e': return GetLocaleInfoA(lcid, LOCALE_SENGLANGUAGE, text, sizeof text) > 0;
    case 'l': return GetLocaleInfoA(lcid, LOCALE_SLANGUAGE, text, sizeof text) > 0;
    case 'v': return IsValidLocale(lcid, LCID_INSTALLED) != 0;
    case 's': return IsValidLocale(lcid, LCID_SUPPORTED) != 0;
    case 'd': return GetDateFormatA(lcid, 0, &day, 0, text, sizeof text) > 0;
    case 'c': return CompareStringA(lcid, 0, "abc", 3, "abd", 3) == 1;
    }
    return 0;
}

static char line[4096];
static void walk(char kind, const char *label)
{
    char part[64];
    int i, ok = 0, first = -1;
    wsprintfA(line, "%s %c: ", label, kind);
    for (i = 0; i < count; i++) {
        int yes = ask(lcids[i], kind);
        part[0] = yes < 0 ? '-' : yes ? '1' : '0';
        part[1] = 0;
        lstrcatA(line, part);
        ok += yes > 0;
    }
    for (i = 0; i < count && first < 0; i++)
        if (named[i])
            first = i;
    wsprintfA(part, " ok=%d again first=%d user=%d 0409=%d\r\n", ok, first >= 0 ? ask(lcids[first], kind) : -1,
              ask(LOCALE_USER_DEFAULT, kind), ask(0x409, kind));
    lstrcatA(line, part);
    put(line);
}

static int number(const char **at)
{
    int n = 0;
    while (**at == ' ')
        ++*at;
    while (**at >= '0' && **at <= '9')
        n = n * 10 + *(*at)++ - '0';
    return n;
}

static char self[MAX_PATH];
/* Starts a copy of this program with the arguments and waits for it unless
 * wait is 0; the copy writes C:\NLSCHILD.TXT (or the file given), whose
 * lines go into this program's output. */
static HANDLE start(const char *arguments, int wait)
{
    char command[MAX_PATH + 64];
    STARTUPINFOA info;
    PROCESS_INFORMATION process;
    ZeroMemory(&info, sizeof info);
    info.cb = sizeof info;
    wsprintfA(command, "\"%s\" %s", self, arguments);
    if (!CreateProcessA(0, command, 0, 0, FALSE, 0, 0, 0, &info, &process)) {
        wsprintfA(line, "start %s failed %lu\r\n", arguments, GetLastError());
        put(line);
        return 0;
    }
    CloseHandle(process.hThread);
    if (!wait)
        return process.hProcess;
    WaitForSingleObject(process.hProcess, 120000);
    CloseHandle(process.hProcess);
    return 0;
}

static void forward(const char *file)
{
    static char data[16384];
    DWORD n = 0;
    HANDLE in = CreateFileA(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, 0, OPEN_EXISTING, 0, 0);
    if (in == INVALID_HANDLE_VALUE) {
        wsprintfA(line, "no %s\r\n", file);
        put(line);
        return;
    }
    ReadFile(in, data, sizeof data - 1, &n, 0);
    data[n] = 0;
    CloseHandle(in);
    put(data);
    DeleteFileA(file);
}

static void child(const char *arguments)
{
    const char *at = arguments;
    int i;
    if (at[0] == 'h') {
        int want, held = 0;
        HANDLE ready = OpenEventA(EVENT_ALL_ACCESS, FALSE, "NLSLIMIT_HELD");
        HANDLE go = OpenEventA(EVENT_ALL_ACCESS, FALSE, "NLSLIMIT_GO");
        at += 4;
        want = number(&at);
        out = CreateFileA("C:\\NLSHOLD.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
        for (i = count - 1; i >= 0 && held < want; i--)
            held += ask(lcids[i], 'e');
        wsprintfA(line, "hold: %d loaded from the end, down to locale %d\r\n", held, i + 1);
        put(line);
        CloseHandle(out);
        SetEvent(ready);
        WaitForSingleObject(go, 120000);
        ExitProcess(0);
    }
    out = CreateFileA("C:\\NLSCHILD.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    if (at[0] == 's' && at[1] == 'o') {
        /* sort K F|R: the locales of a sort order of their own, forward or
         * in reverse. */
        char kind = at[5], part[8];
        int reverse = at[7] == 'R', ok = 0;
        wsprintfA(line, "sort %c %s: ", kind, reverse ? "reverse" : "forward");
        for (i = 0; i < sorted_count; i++) {
            int yes = ask(sorted[reverse ? sorted_count - 1 - i : i], kind);
            ok += yes > 0;
            part[0] = yes < 0 ? '-' : yes ? '1' : '0';
            part[1] = 0;
            lstrcatA(line, part);
        }
        wsprintfA(part, " %d", ok);
        lstrcatA(line, part);
        lstrcatA(line, "\r\n");
        put(line);
    } else if (at[0] == 'o') {
        int n;
        at += 3;
        n = number(&at);
        while (*at == ' ')
            at++;
        line[0] = n < count && ask(lcids[n], *at) ? '1' : '0';
        line[1] = 0;
        put(line);
    } else if (at[0] == 'w') {
        walk(at[5], "walk");
    } else if (at[0] == 'f') {
        int asked = 0, ok = 0;
        for (i = 0; i < count; i++)
            if (!named[i]) {
                asked++;
                ok += ask(lcids[i], 'e');
            }
        wsprintfA(line, "failfirst: %d locales without a name asked first, %d answered\r\n", asked, ok);
        put(line);
        walk('e', "after them");
    } else if (at[0] == 's' && at[1] == 'a') {
        for (i = 0; i < 200; i++) {
            ask(0x409, 'e');
            ask(0x407, 'e');
        }
        walk('e', "after 0409 and 0407 200 times");
    } else if (at[0] == 'p') {
        char text[300];
        SYSTEMTIME day = { 2001, 2, 6, 3, 15, 4, 5, 0 };
        GetUserDefaultLCID();
        GetSystemDefaultLCID();
        GetLocaleInfoA(LOCALE_USER_DEFAULT, LOCALE_SSHORTDATE, text, sizeof text);
        GetLocaleInfoA(LOCALE_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE, text, sizeof text);
        GetDateFormatA(LOCALE_USER_DEFAULT, DATE_LONGDATE, &day, 0, text, sizeof text);
        GetTimeFormatA(LOCALE_USER_DEFAULT, 0, &day, 0, text, sizeof text);
        GetNumberFormatA(LOCALE_USER_DEFAULT, 0, "1234.5", 0, text, sizeof text);
        GetCurrencyFormatA(LOCALE_USER_DEFAULT, 0, "1234.5", 0, text, sizeof text);
        CompareStringA(LOCALE_USER_DEFAULT, NORM_IGNORECASE, "abc", 3, "ABD", 3);
        CompareStringA(LOCALE_SYSTEM_DEFAULT, 0, "abc", 3, "abd", 3);
        LCMapStringA(LOCALE_USER_DEFAULT, LCMAP_UPPERCASE, "abc", 3, text, sizeof text);
        walk('e', "after a program's start");
    } else if (at[0] == 's' && at[1] == 'w') {
        static const DWORD nearby[] = { 0x41d, 0x81d, 0x40b, 0x406, 0x414, 0x814, 0x40a, 0xc0a, 0x407, 0x409 };
        char part[300], text[300];
        int j;
        for (j = 0; j < (int)(sizeof nearby / sizeof nearby[0]); j++) {
            int inst = IsValidLocale(nearby[j], LCID_INSTALLED) != 0, supp = IsValidLocale(nearby[j], LCID_SUPPORTED) != 0;
            int e = GetLocaleInfoA(nearby[j], LOCALE_SENGLANGUAGE, text, sizeof text);
            int cp = GetLocaleInfoA(nearby[j], LOCALE_IDEFAULTANSICODEPAGE, part, sizeof part);
            wsprintfA(line, "sweden %04lX first in a process: inst %d supp %d eng %d %s cp %d %s\r\n", nearby[j], inst,
                      supp, e, e ? text : "-", cp, cp ? part : "-");
            put(line);
        }
        for (j = 0; j < (int)(sizeof nearby / sizeof nearby[0]); j++) {
            wsprintfA(line, "sweden %04lX again: inst %d compare %d\r\n", nearby[j], IsValidLocale(nearby[j], LCID_INSTALLED) != 0,
                      with_compressions(nearby[j]) ? -1 : CompareStringA(nearby[j], 0, "\xe5", 1, "z", 1));
            put(line);
        }
    }
    CloseHandle(out);
    ExitProcess(0);
}

typedef BOOL(WINAPI *GETCPINFOEX)(UINT, DWORD, CPINFOEXA *);

void mainCRTStartup(void)
{
    static const DWORD pages[] = { 0, 1, 2, 37, 437, 500, 708, 737, 775, 850, 852, 855, 857, 860, 861, 862, 863,
                                   865, 866, 869, 874, 932, 1200, 1250, 1251, 1252, 1253, 1254, 1255, 1256, 1257,
                                   1258, 10000, 10029, 20127, 20866, 28591, 28592, 28593, 28594, 28595, 28596,
                                   28597, 28598, 28599, 65000, 65001 };
    static const char kinds[] = "elvsdc";
    const char *arguments = GetCommandLineA();
    char part[400];
    int i, k;
    CPINFOEXA info_ex;

    GetModuleFileNameA(0, self, sizeof self);
    registry("System\\CurrentControlSet\\Control\\Nls\\Locale");
    registry("System\\CurrentControlSet\\Control\\Nls\\AddLocales");
    sort_overrides();
    /* The arguments after the program's name. */
    if (*arguments == '"') {
        for (arguments++; *arguments && *arguments != '"'; arguments++)
            ;
        if (*arguments)
            arguments++;
    } else {
        while (*arguments && *arguments != ' ')
            arguments++;
    }
    while (*arguments == ' ')
        arguments++;
    if (*arguments)
        child(arguments);

    out = CreateFileA("C:\\NLSLIMIT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    lstrcpyA(line, "list ");
    for (i = 0; i < count; i++) {
        wsprintfA(part, "%s%04lX%s", i ? " " : "", lcids[i], named[i] ? "" : "-");
        lstrcatA(line, part);
    }
    lstrcatA(line, "\r\n");
    put(line);
    lstrcpyA(line, "sorted");
    for (i = 0; i < sorted_count; i++) {
        wsprintfA(part, " %04lX%s", sorted[i], with_compressions(sorted[i]) ? "+" : "");
        lstrcatA(line, part);
    }
    lstrcatA(line, "\r\n");
    put(line);
    /* First thing after the start of Windows, each in a new process: the
     * locales of a sort order of their own asked for their names, then
     * validated in reverse, then forward, then compared with. */
    start("sort e F", 1);
    forward("C:\\NLSCHILD.TXT");
    start("sort v R", 1);
    forward("C:\\NLSCHILD.TXT");
    start("sort v F", 1);
    forward("C:\\NLSCHILD.TXT");
    start("sort c F", 1);
    forward("C:\\NLSCHILD.TXT");

    {
        GETCPINFOEX get = (GETCPINFOEX)GetProcAddress(GetModuleHandleA("KERNEL32"), "GetCPInfoExA");
        if (!get) {
            put("cpinfoex none\r\n");
        } else {
            for (i = 0; i < (int)(sizeof pages / sizeof pages[0]); i++) {
                BOOL ok;
                FillMemory(&info_ex, sizeof info_ex, 0xcc);
                SetLastError(0);
                ok = get(pages[i], 0, &info_ex);
                if (ok)
                    wsprintfA(line, "cpinfoex %lu|1|%u|%02x %02x|%02x %02x|%04x|%u|%s\r\n", pages[i], info_ex.MaxCharSize,
                              (BYTE)info_ex.DefaultChar[0], (BYTE)info_ex.DefaultChar[1], info_ex.LeadByte[0],
                              info_ex.LeadByte[1], info_ex.UnicodeDefaultChar, info_ex.CodePage,
                              info_ex.CodePageName);
                else
                    wsprintfA(line, "cpinfoex %lu|0|%lu\r\n", pages[i], GetLastError());
                put(line);
            }
            SetLastError(0);
            /* Each call before the line: the order of arguments is the compiler's. */
            i = get(1252, 1, &info_ex) ? 1 : 0;
            wsprintfA(line, "cpinfoex 1252 flags 1|%d|%lu\r\n", i, GetLastError());
            put(line);
            SetLastError(0);
            i = get(65001, 1, &info_ex) ? 1 : 0;
            wsprintfA(line, "cpinfoex 65001 flags 1|%d|%lu\r\n", i, GetLastError());
            put(line);
            SetLastError(1234);
            i = get(65000, 0, &info_ex) ? 1 : 0;
            wsprintfA(line, "cpinfoex 65000 after error 1234|%d|%lu\r\n", i, GetLastError());
            put(line);
            SetLastError(1234);
            i = get(2, 0, &info_ex) ? 1 : 0;
            wsprintfA(line, "cpinfoex 2 after error 1234|%d|%lu\r\n", i, GetLastError());
            put(line);
        }
    }

    /* Each locale asked first in a new process, each way but the last two. */
    for (k = 0; k < 4; k++) {
        static char fresh[512];
        wsprintfA(fresh, "fresh %c: ", kinds[k]);
        for (i = 0; i < count; i++) {
            HANDLE in;
            DWORD n = 0;
            char c = '?';
            wsprintfA(part, "one %d %c", i, kinds[k]);
            start(part, 1);
            in = CreateFileA("C:\\NLSCHILD.TXT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
            if (in != INVALID_HANDLE_VALUE) {
                ReadFile(in, &c, 1, &n, 0);
                CloseHandle(in);
                DeleteFileA("C:\\NLSCHILD.TXT");
            }
            part[0] = c;
            part[1] = 0;
            lstrcatA(fresh, part);
        }
        lstrcatA(fresh, "\r\n");
        put(fresh);
    }
    for (k = 0; k < 6; k++) {
        wsprintfA(part, "walk %c", kinds[k]);
        start(part, 1);
        forward("C:\\NLSCHILD.TXT");
    }
    start("failfirst", 1);
    forward("C:\\NLSCHILD.TXT");
    start("same", 1);
    forward("C:\\NLSCHILD.TXT");
    start("program", 1);
    forward("C:\\NLSCHILD.TXT");
    start("sweden", 1);
    forward("C:\\NLSCHILD.TXT");
    {
        /* Another process holds 30 locales while this one's copy walks. */
        HANDLE ready = CreateEventA(0, TRUE, FALSE, "NLSLIMIT_HELD");
        HANDLE go = CreateEventA(0, TRUE, FALSE, "NLSLIMIT_GO");
        HANDLE holder = start("hold 30", 0);
        if (holder) {
            WaitForSingleObject(ready, 60000);
            forward("C:\\NLSHOLD.TXT");
            start("walk e", 1);
            put("while another process holds them: ");
            forward("C:\\NLSCHILD.TXT");
            SetEvent(go);
            WaitForSingleObject(holder, 60000);
            CloseHandle(holder);
            start("walk e", 1);
            put("after it ended: ");
            forward("C:\\NLSCHILD.TXT");
        }
    }
    put("done\r\n");
    put("MEASURE_DONE\r\n");
    CloseHandle(out);
    ExitProcess(0);
}
