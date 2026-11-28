/* SPDX-License-Identifier: GPL-2.0-or-later */
/* A critical section in the shared data of a DLL, used by two processes the
   way COMDLG32 of Windows 95 uses its own: the section lies in a shared
   section, a count of the DLL's attaches in per-process data, and the first
   attach of each process calls ReinitializeCriticalSection, the last detach
   UninitializeCriticalSection (tools/test_critical_shared_host.py).

   The program loads CRITSHR.DLL and starts itself again as a child, which
   loads it too. The parent leaves first: the section must stay a section
   for the child, which still enters it; the child leaves last, and the
   section is gone then. C:\CRITSHR.TXT gets name=value lines. */
#include <windows.h>

#ifdef BUILD_DLL
__attribute__((section(".shared"))) CRITICAL_SECTION section = {0};
static LONG attached;
/* Windows 9x exports both from KERNEL32; the import libraries lack them. */
typedef void(WINAPI *SectionCall)(CRITICAL_SECTION *);
static void kernel(const char *name)
{
    SectionCall call = (SectionCall)GetProcAddress(GetModuleHandleA("KERNEL32.DLL"), name);
    if (call) call(&section);
}

/* The type byte of the section's record: 4 while it is a section. */
__declspec(dllexport) int WINAPI SectionType(void) { return *(unsigned char *)&section; }

__declspec(dllexport) int WINAPI UseSection(void)
{
    EnterCriticalSection(&section);
    LeaveCriticalSection(&section);
    return SectionType();
}

/* The detach of the process, before the DLL goes: the type afterwards. */
__declspec(dllexport) int WINAPI LeaveSection(void)
{
    if (attached && !--attached) kernel("UninitializeCriticalSection");
    return SectionType();
}

BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID reserved)
{
    if (reason == DLL_PROCESS_ATTACH && !attached++) kernel("ReinitializeCriticalSection");
    if (reason == DLL_PROCESS_DETACH) LeaveSection();
    return TRUE;
}
#else
typedef int(WINAPI *Call)(void);
static HANDLE out;

static void put(const char *name, int value)
{
    char line[96];
    DWORD n;
    wsprintfA(line, "%s=%d\r\n", name, value);
    WriteFile(out, line, lstrlenA(line), &n, 0);
}

static Call find(HMODULE library, const char *name)
{
    Call call = (Call)GetProcAddress(library, name);
    if (!call) ExitProcess(30);
    return call;
}

void mainCRTStartup(void)
{
    const char *command = GetCommandLineA();
    int child = 0;
    for (const char *p = command; *p; ++p)
        if (*p == '!') child = 1;
    if (child)
    {
        HANDLE ready = OpenEventA(EVENT_MODIFY_STATE, FALSE, "CritShrReady");
        HANDLE go = OpenEventA(SYNCHRONIZE, FALSE, "CritShrGo");
        HMODULE library = LoadLibraryA("CRITSHR.DLL");
        if (!ready || !go || !library) ExitProcess(10);
        if (find(library, "UseSection")() != 4) ExitProcess(11);
        SetEvent(ready);
        if (WaitForSingleObject(go, 10000) != WAIT_OBJECT_0) ExitProcess(12);
        /* The parent has left: the section is still one. */
        if (find(library, "UseSection")() != 4) ExitProcess(13);
        /* The last process to leave deletes it. */
        if (find(library, "LeaveSection")() != 0) ExitProcess(14);
        FreeLibrary(library);
        ExitProcess(0);
    }
    out = CreateFileA("C:\\CRITSHR.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    HANDLE ready = CreateEventA(0, TRUE, FALSE, "CritShrReady");
    HANDLE go = CreateEventA(0, TRUE, FALSE, "CritShrGo");
    HMODULE library = LoadLibraryA("CRITSHR.DLL");
    put("loaded", library != 0);
    if (!library) ExitProcess(20);
    put("parent_use", find(library, "UseSection")());
    char exe[MAX_PATH], line[MAX_PATH + 8];
    GetModuleFileNameA(0, exe, sizeof exe);
    wsprintfA(line, "\"%s\" !", exe);
    STARTUPINFOA si = {0};
    PROCESS_INFORMATION pi = {0};
    si.cb = sizeof si;
    put("started", CreateProcessA(0, line, 0, 0, FALSE, 0, 0, 0, &si, &pi));
    put("child_ready", WaitForSingleObject(ready, 10000) == WAIT_OBJECT_0);
    /* The parent leaves first; the child is still in the section's list. */
    put("parent_left", find(library, "LeaveSection")());
    FreeLibrary(library);
    SetEvent(go);
    DWORD code = 99;
    put("child_ended", WaitForSingleObject(pi.hProcess, 10000) == WAIT_OBJECT_0);
    GetExitCodeProcess(pi.hProcess, &code);
    put("child_code", (int)code);
    put("done", 1);
    CloseHandle(out);
    ExitProcess(0);
}
#endif
