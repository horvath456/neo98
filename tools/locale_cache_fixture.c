/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * When the locale functions answer what a program wrote under
 * HKCU\Control Panel\International (tools/test_locale_cache_host.py,
 * docs/LOCALES.md). The program reads LOCALE_SDECIMAL, writes sDecimal ","
 * and sList "|" into the registry itself and reads the decimal, list and
 * thousand separators and GetNumberFormatA of "1234.5": in its own process,
 * in a copy of itself it starts ("child"), after a broadcast of
 * WM_SETTINGCHANGE ("intl") and of WM_WININICHANGE, then after
 * SetLocaleInfoA of LOCALE_STHOUSAND ";", what the registry holds then, and
 * after SetLocaleInfoA of LOCALE_SDECIMAL "." (the locale's own value). At
 * last it puts the registry back. The child writes its line into a named
 * mapping.
 *
 * C:\LOCCACHE.TXT and COM1 get the lines, the last on COM1 "MEASURE_DONE":
 * the same program measures the real Windows under QEMU.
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
static char *shared;
static void line(const char *text)
{
    DWORD n;
    char row[600];
    lstrcpynA(row, text, sizeof row - 2);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}
static void values(const char *tag, int thousand)
{
    char d[16] = "?", l[16] = "?", t[16] = "?", n[40] = "?", text[200];
    GetLocaleInfoA(LOCALE_USER_DEFAULT, LOCALE_SDECIMAL, d, 16);
    GetLocaleInfoA(LOCALE_USER_DEFAULT, LOCALE_SLIST, l, 16);
    GetLocaleInfoA(LOCALE_USER_DEFAULT, LOCALE_STHOUSAND, t, 16);
    GetNumberFormatA(LOCALE_USER_DEFAULT, 0, "1234.5", 0, n, 40);
    if (thousand)
        wsprintfA(text, "%s decimal=[%s] list=[%s] thousand=[%s] number=[%s]", tag, d, l, t, n);
    else
        wsprintfA(text, "decimal=[%s] list=[%s] number=[%s]", d, l, n);
    if (tag)
        line(text);
    else
        lstrcpyA(shared, text);
}
static void reg(const char *name, const char *value)
{
    HKEY k;
    if (!RegOpenKeyA(HKEY_CURRENT_USER, "Control Panel\\International", &k))
    {
        RegSetValueExA(k, name, 0, REG_SZ, (const BYTE *)value, lstrlenA(value) + 1);
        RegCloseKey(k);
    }
}
static void child(const char *tag)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char me[MAX_PATH], command[MAX_PATH + 20], text[300];
    int i;
    for (i = 0; i < (int)sizeof si; ++i)
        ((char *)&si)[i] = 0;
    si.cb = sizeof si;
    GetModuleFileNameA(0, me, MAX_PATH);
    wsprintfA(command, "%s loc", me);
    shared[0] = 0;
    if (CreateProcessA(0, command, 0, 0, 0, 0, 0, 0, &si, &pi))
    {
        WaitForSingleObject(pi.hProcess, 20000);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
    wsprintfA(text, "%s %s", tag, shared);
    line(text);
}
void mainCRTStartup(void)
{
    char *command = GetCommandLineA(), text[200], d[16];
    HANDLE map = CreateFileMappingA((HANDLE)0xffffffff, 0, PAGE_READWRITE, 0, 4096, "LOCALECACHE");
    shared = MapViewOfFile(map, FILE_MAP_WRITE, 0, 0, 0);
    if (lstrlenA(command) > 3 && !lstrcmpA(command + lstrlenA(command) - 3, "loc"))
    {
        values(0, 0);
        ExitProcess(0);
    }
    out = CreateFileA("C:\\LOCCACHE.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    GetLocaleInfoA(LOCALE_USER_DEFAULT, LOCALE_SDECIMAL, d, 16);
    wsprintfA(text, "loc.first decimal=[%s]", d);
    line(text);
    reg("sDecimal", ",");
    reg("sList", "|");
    values("loc.regwrite", 1);
    child("loc.child");
    SendMessageTimeoutA(HWND_BROADCAST, WM_SETTINGCHANGE, 0, (LPARAM) "intl", SMTO_ABORTIFHUNG, 5000, 0);
    Sleep(300);
    values("loc.settingchange", 1);
    child("loc.child2");
    SendMessageTimeoutA(HWND_BROADCAST, WM_WININICHANGE, 0, 0, SMTO_ABORTIFHUNG, 5000, 0);
    Sleep(300);
    values("loc.wininichange", 1);
    wsprintfA(text, "loc.set=%d", SetLocaleInfoA(LOCALE_USER_DEFAULT, LOCALE_STHOUSAND, ";"));
    line(text);
    values("loc.setlocale", 1);
    child("loc.child3");
    {
        char v[16] = "?";
        HKEY k;
        DWORD n = 16;
        RegOpenKeyA(HKEY_CURRENT_USER, "Control Panel\\International", &k);
        RegQueryValueExA(k, "sThousand", 0, 0, (BYTE *)v, &n);
        RegCloseKey(k);
        wsprintfA(text, "loc.reg.sThousand=[%s]", v);
        line(text);
    }
    wsprintfA(text, "loc.set2=%d", SetLocaleInfoA(LOCALE_USER_DEFAULT, LOCALE_SDECIMAL, "."));
    line(text);
    values("loc.setdecimal", 1);
    reg("sList", ",");
    reg("sDecimal", ".");
    SetLocaleInfoA(LOCALE_USER_DEFAULT, LOCALE_STHOUSAND, ",");
    SetLocaleInfoA(LOCALE_USER_DEFAULT, LOCALE_SLIST, ",");
    values("loc.restored", 1);
    line("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
