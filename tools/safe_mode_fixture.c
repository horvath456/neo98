/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The safe mode of Windows 98, for tools/test_safe_mode_host.py. Every start
   appends one line to C:\SAFEMODE.TXT:

       <opened|autostart> clean=<SM_CLEANBOOT> screen=<width>x<height> sockets=<WSAStartup and socket()>

   "autostart" is the copy AUTORUN.EXE in the StartUp folder. Opened in the
   safe mode the program restarts Windows; the autostart that finds the line
   of the safe mode in the file ends the session. */
typedef unsigned U;
#define API __declspec(dllimport) __stdcall
API void ExitProcess(U);
API U GetModuleFileNameA(U, char *, U);
API U CreateFileA(const char *, U, U, U, U, U, U);
API U ReadFile(U, void *, U, U *, U);
API U WriteFile(U, const void *, U, U *, U);
API U SetFilePointer(U, int, int *, U);
API U CloseHandle(U);
API U LoadLibraryA(const char *);
API void *GetProcAddress(U, const char *);
API int lstrlenA(const char *);
API int GetSystemMetrics(int);
API int ExitWindowsEx(U, U);
__declspec(dllimport) int __cdecl wsprintfA(char *, const char *, ...);

static int Has(const char *text, const char *part)
{
    int i;
    for (; *text; ++text) {
        for (i = 0; part[i] && (text[i] | 32) == (part[i] | 32); ++i) {}
        if (!part[i]) return 1;
    }
    return 0;
}
/* 1 where a program gets a socket. */
static int Sockets(void)
{
    static unsigned char data[400];
    const U library = LoadLibraryA("WSOCK32.DLL");
    int(__stdcall *start)(U, void *) = library ? (void *)GetProcAddress(library, "WSAStartup") : 0;
    U(__stdcall *make)(int, int, int) = library ? (void *)GetProcAddress(library, "socket") : 0;
    return start && make && !start(0x101, data) && make(2, 1, 0) != ~0u;
}
void __cdecl mainCRTStartup(void)
{
    static char path[260], before[2000], line[200];
    const int clean = GetSystemMetrics(67);
    U done = 0, file;
    int autostart;
    GetModuleFileNameA(0, path, sizeof path);
    autostart = Has(path, "AUTORUN.EXE");
    wsprintfA(line, "%s clean=%d screen=%dx%d sockets=%d\r\n", autostart ? "autostart" : "opened", clean,
              GetSystemMetrics(0), GetSystemMetrics(1), Sockets());
    file = CreateFileA("C:\\SAFEMODE.TXT", 0xc0000000, 1, 0, 4, 0x80, 0);
    ReadFile(file, before, sizeof before - 1, &done, 0);
    SetFilePointer(file, 0, 0, 2);
    WriteFile(file, line, lstrlenA(line), &done, 0);
    CloseHandle(file);
    if (clean) ExitWindowsEx(2, 0);                                    /* EWX_REBOOT */
    else if (autostart && Has(before, "clean=1")) ExitWindowsEx(1, 0); /* EWX_SHUTDOWN */
    ExitProcess(0);
}
