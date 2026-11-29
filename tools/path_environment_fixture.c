/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The environment a program starts with, and the PATH of a program started
 * through ShellExecute with a path of its own under App Paths
 * (tools/test_path_environment_host.py).
 *
 *   env=NAME=value          every string of GetEnvironmentStrings, in order
 *   search.NAME=found       SearchPath for a file of COMMAND and of SYSTEM
 *   apppath.HOW=PATH        the PATH of a second copy of the program
 *                           started by ShellExecute, WinExec and
 *                           CreateProcess, with App Paths\ENVPATH.EXE
 *                           giving Path=C:\APPDIR
 *
 * Every line goes into C:\ENVPATH\RESULT.TXT and to COM1, the last
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 */
#include <windows.h>
#include <shellapi.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void put(const char *text)
{
    DWORD n;
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, text, lstrlenA(text), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, text, lstrlenA(text), &n, 0);
}
static void line(const char *text)
{
    put(text);
    put("\r\n");
}

static void child(const char *how)
{
    char text[1200], path[1024];
    out = CreateFileA("C:\\ENVPATH\\CHILD.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    path[0] = 0;
    GetEnvironmentVariableA("PATH", path, sizeof path);
    wsprintfA(text, "apppath.%s=%s", how, path);
    line(text);
    CloseHandle(out);
}

static void started(const char *how)
{
    char text[1200];
    HANDLE file;
    DWORD n = 0;
    int i;
    for (i = 0; i < 100; ++i)
    {
        file = CreateFileA("C:\\ENVPATH\\CHILD.TXT", GENERIC_READ, 0, 0, OPEN_EXISTING, 0, 0);
        if (file != INVALID_HANDLE_VALUE)
        {
            n = 0;
            ReadFile(file, text, sizeof text - 1, &n, 0);
            CloseHandle(file);
            if (n > 2 && text[n - 1] == '\n')
                break;
        }
        Sleep(100);
    }
    if (i == 100)
    {
        wsprintfA(text, "apppath.%s=nothing\r\n", how);
        n = lstrlenA(text);
    }
    text[n] = 0;
    put(text);
    DeleteFileA("C:\\ENVPATH\\CHILD.TXT");
}

void WINAPI mainCRTStartup(void)
{
    const char *command = GetCommandLineA(), *p;
    char text[1200], self[MAX_PATH], run[MAX_PATH + 32];
    char *block, *s;
    HKEY key;
    DWORD n;
    STARTUPINFOA info;
    PROCESS_INFORMATION process;
    for (p = command; *p; ++p)
        if (p[0] == ' ' && p[1] == '-' && p[2] == 'c' && p[3] == ' ')
        {
            child(p + 4);
            ExitProcess(0);
        }
    CreateDirectoryA("C:\\ENVPATH", 0);
    CreateDirectoryA("C:\\APPDIR", 0);
    out = CreateFileA("C:\\ENVPATH\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);

    block = GetEnvironmentStringsA();
    for (s = block; s && *s; s += lstrlenA(s) + 1)
    {
        lstrcpyA(text, "env=");
        lstrcpynA(text + 4, s, sizeof text - 8);
        line(text);
    }
    if (block)
        FreeEnvironmentStringsA(block);
    {
        static const char *const files[] = {"MEM.EXE", "XCOPY.EXE", "COMMAND.COM", "USER.EXE", "MSVCRT.DLL", 0};
        int i;
        for (i = 0; files[i]; ++i)
        {
            char found[MAX_PATH], *part;
            found[0] = 0;
            SearchPathA(0, files[i], 0, MAX_PATH, found, &part);
            wsprintfA(text, "search.%s=%s", files[i], found);
            line(text);
        }
    }

    GetModuleFileNameA(0, self, MAX_PATH);
    if (!RegCreateKeyA(HKEY_LOCAL_MACHINE, "Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\ENVPATH.EXE",
                       &key))
    {
        RegSetValueExA(key, 0, 0, REG_SZ, (const BYTE *)self, lstrlenA(self) + 1);
        RegSetValueExA(key, "Path", 0, REG_SZ, (const BYTE *)"C:\\APPDIR", 10);
        RegCloseKey(key);
    }
    DeleteFileA("C:\\ENVPATH\\CHILD.TXT");
    ShellExecuteA(0, 0, "ENVPATH.EXE", "-c shellexecute", 0, SW_SHOWNORMAL);
    started("shellexecute");
    ShellExecuteA(0, 0, self, "-c shellpath", 0, SW_SHOWNORMAL);
    started("shellpath");
    lstrcpyA(run, self);
    lstrcatA(run, " -c winexec");
    WinExec(run, SW_SHOWNORMAL);
    started("winexec");
    lstrcpyA(run, self);
    lstrcatA(run, " -c createprocess");
    memset(&info, 0, sizeof info);
    info.cb = sizeof info;
    if (CreateProcessA(0, run, 0, 0, FALSE, 0, 0, 0, &info, &process))
    {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
    started("createprocess");
    RegDeleteKeyA(HKEY_LOCAL_MACHINE, "Software\\Microsoft\\Windows\\CurrentVersion\\App Paths\\ENVPATH.EXE");
    (void)n;
    line("done");
    if (serial != INVALID_HANDLE_VALUE)
    {
        DWORD written;
        WriteFile(serial, "MEASURE_DONE\r\n", 14, &written, 0);
        CloseHandle(serial);
    }
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    ExitProcess(0);
}
