/* SPDX-License-Identifier: GPL-2.0-or-later
 * A process has as many DLLs as it loads: Windows 98 keeps them in a list.
 * A picture viewer with its file formats, its codecs and the compression
 * drivers of the system has more than 128 of them; NEO98 had a table of that
 * length, every later LoadLibrary failed, and the viewer asked again without
 * end.
 *
 * The program loads COUNT copies of one DLL, M000.DLL and on, calls into each
 * and frees them all. Its exit code is 0 or the number of the check that
 * failed. */
#include <windows.h>

#ifdef BUILD_DLL
static DWORD calls;
__declspec(dllexport) DWORD WINAPI Count(DWORD add) { return calls += add; }
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH) calls = 1;
    return TRUE;
}
#else
static HMODULE modules[COUNT];
static void check(int okay, UINT code) { if (!okay) ExitProcess(code); }

void mainCRTStartup(void)
{
    char name[16], path[MAX_PATH];
    int i, turn;
    for (turn = 0; turn < 2; ++turn)
    {
        for (i = 0; i < COUNT; ++i)
        {
            wsprintfA(name, "M%03d.DLL", i);
            modules[i] = LoadLibraryA(name);
            check(modules[i] != NULL, 1000 + i);
            check(GetModuleHandleA(name) == modules[i], 2000 + i);
        }
        for (i = 0; i < COUNT; ++i)
        {
            DWORD (WINAPI *count)(DWORD) = (DWORD (WINAPI *)(DWORD))GetProcAddress(modules[i], "Count");
            check(count != NULL, 3000 + i);
            check(count(i) == (DWORD)i + 1, 4000 + i);
        }
        for (i = 0; i < COUNT; ++i)
        {
            check(FreeLibrary(modules[i]), 5000 + i);
            check(!GetModuleFileNameA(modules[i], path, sizeof path), 6000 + i);
        }
    }
    ExitProcess(0);
}
#endif
