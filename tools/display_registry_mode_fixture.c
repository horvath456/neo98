/* SPDX-License-Identifier: GPL-2.0-or-later */
/* ChangeDisplaySettings with a DEVMODE that names no size asks for the mode
   of HKEY_CURRENT_CONFIG\Display\Settings, as Display Properties of Windows 95
   does after SETUPX's Display_SetMode wrote the new mode there
   (tools/test_display_change_host.py). On a host that gives the desktop its
   own size:

   - before the program wrote a size, the desktop keeps the host's;
   - "Resolution" 800,600 written by the program, then CDS_RESET: 800 by 600;
   - the host's size written back, then CDS_RESET: the host's size again.

   C:\REGMODE.TXT gets name=value lines. */
#include <windows.h>

static HANDLE out;

static void put(const char *name, long value)
{
    char line[96];
    DWORD n;
    wsprintfA(line, "%s=%ld\r\n", name, value);
    WriteFile(out, line, lstrlenA(line), &n, 0);
}

static void resolution(const char *text)
{
    HKEY key;
    if (RegCreateKeyA(HKEY_CURRENT_CONFIG, "Display\\Settings", &key) == ERROR_SUCCESS)
    {
        RegSetValueExA(key, "Resolution", 0, REG_SZ, (const BYTE *)text, lstrlenA(text) + 1);
        RegCloseKey(key);
    }
}

static void reset(const char *step)
{
    static DEVMODEA mode;
    char name[32];
    mode.dmSize = sizeof mode;
    mode.dmFields = DM_DISPLAYFLAGS;
    wsprintfA(name, "%s_result", step);
    put(name, ChangeDisplaySettingsA(&mode, CDS_RESET));
    wsprintfA(name, "%s_width", step);
    put(name, GetSystemMetrics(SM_CXSCREEN));
    wsprintfA(name, "%s_height", step);
    put(name, GetSystemMetrics(SM_CYSCREEN));
}

void mainCRTStartup(void)
{
    char host[32];
    out = CreateFileA("C:\\REGMODE.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    put("start_width", GetSystemMetrics(SM_CXSCREEN));
    put("start_height", GetSystemMetrics(SM_CYSCREEN));
    wsprintfA(host, "%d,%d", GetSystemMetrics(SM_CXSCREEN), GetSystemMetrics(SM_CYSCREEN));
    reset("unwritten");
    resolution("800,600");
    reset("written");
    resolution(host);
    reset("back");
    put("done", 1);
    CloseHandle(out);
    ExitProcess(0);
}
