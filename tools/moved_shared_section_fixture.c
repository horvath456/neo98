/* SPDX-License-Identifier: GPL-2.0-or-later
 * The shared and writable section of a DLL is one for the session, also in a
 * process where the DLL could not take its preferred address: KERNEL32 of
 * Windows 98 loads such a copy anew and attaches the pages of the first one
 * to it. nView of an NVIDIA driver keeps the state of its shared heap there;
 * a copy with a section of its own took itself for the first one and wiped
 * the heap under the others.
 *
 * MOVSHARE.DLL and MOVBLOCK.DLL come from this file, with the same preferred
 * address and the same layout. OTHER\MOVSHARE.DLL is another DLL of the same
 * name. The program is the first process and, with !1 to !5, the others. It
 * has a shared section too, one for all its instances. Its exit code is 0 or
 * the number of the check that failed. */
#include <windows.h>

#define PREFERRED ((HMODULE)0x10000000)

#ifdef BUILD_DLL
#define EXPORT __declspec(dllexport)
EXPORT DWORD anchor = BUILD_DLL;
EXPORT __attribute__((section(".shared"))) DWORD value = BUILD_DLL;
EXPORT __attribute__((section(".shared"))) CRITICAL_SECTION lock = {(void *)1};
/* Shared, but nobody may write it: relocated for every copy. */
EXPORT __attribute__((section(".fixed"))) DWORD *fixed = &anchor;
BOOL WINAPI DllMain(HINSTANCE instance, DWORD reason, LPVOID reserved) { return TRUE; }
#else
static __attribute__((section(".shared"))) DWORD instances = 1;
static void check(int okay, UINT code) { if (!okay) ExitProcess(code); }

static DWORD *word(HMODULE module, const char *name, UINT code)
{
    DWORD *address = (DWORD *)GetProcAddress(module, name);
    check(address != NULL, code);
    return address;
}

static HANDLE start(char role)
{
    STARTUPINFOA startup = {sizeof startup};
    PROCESS_INFORMATION process;
    char self[MAX_PATH], line[MAX_PATH + 8];
    GetModuleFileNameA(NULL, self, sizeof self);
    wsprintfA(line, "\"%s\" !%c", self, role);
    check(CreateProcessA(NULL, line, NULL, NULL, FALSE, 0, NULL, NULL, &startup, &process), 90);
    CloseHandle(process.hThread);
    return process.hProcess;
}

static void finish(HANDLE process)
{
    DWORD code;
    check(WaitForSingleObject(process, 20000) == WAIT_OBJECT_0, 91);
    check(GetExitCodeProcess(process, &code), 92);
    check(code == 0, code);
    CloseHandle(process);
}

/* The DLL in a process that has something else at its address. */
static HMODULE moved(UINT code)
{
    HMODULE block = LoadLibraryA("MOVBLOCK.DLL"), library;
    check(block == PREFERRED, code);
    library = LoadLibraryA("MOVSHARE.DLL");
    check(library && library != PREFERRED, code + 1);
    return library;
}

static void other_process(char role)
{
    HANDLE ready, go;
    HMODULE library;
    DWORD *value;
    char path[MAX_PATH];
    int i;
    switch (role)
    {
    case '1': /* moved: the bytes, a lock, and what must not be shared */
        library = moved(10);
        value = word(library, "value", 12);
        check(*value == 0x12345678, 13);
        EnterCriticalSection((CRITICAL_SECTION *)word(library, "lock", 14));
        *value = 0x87654321;
        LeaveCriticalSection((CRITICAL_SECTION *)word(library, "lock", 14));
        check(*word(library, "anchor", 15) == 1, 16);
        check(*(DWORD **)word(library, "fixed", 17) == word(library, "anchor", 18), 19);
        FreeLibrary(library);
        check(IsBadReadPtr(value, 4), 20);
        library = LoadLibraryA("MOVSHARE.DLL");
        check(*word(library, "value", 21) == 0x87654321, 22);
        break;
    case '2': /* another DLL of the same name at the same address */
        GetModuleFileNameA(NULL, path, sizeof path);
        for (i = lstrlenA(path); i && path[i - 1] != '\\'; --i) { }
        lstrcpyA(path + i, "OTHER\\MOVSHARE.DLL");
        library = LoadLibraryA(path);
        check(library == PREFERRED, 30);
        check(*word(library, "value", 31) == 2, 32);
        *word(library, "value", 31) = 0x55555555;
        break;
    case '3': /* two DLLs at one address, each shared by its own processes */
        library = LoadLibraryA("MOVBLOCK.DLL");
        check(library == PREFERRED, 40);
        check(*word(library, "value", 41) == 3, 42);
        *word(library, "value", 41) = 0xb10cb10c;
        finish(start('4'));
        check(*word(library, "value", 41) == 0xc01dc01d, 43);
        break;
    case '4':
        library = LoadLibraryA("MOVBLOCK.DLL");
        check(library == PREFERRED, 50);
        check(*word(library, "value", 51) == 0xb10cb10c, 52);
        *word(library, "value", 51) = 0xc01dc01d;
        break;
    case '5': /* the moved copy keeps the section while the first is gone */
        ready = OpenEventA(EVENT_MODIFY_STATE, FALSE, "MovedSectionReady");
        go = OpenEventA(SYNCHRONIZE, FALSE, "MovedSectionGo");
        check(ready && go, 60);
        library = moved(61);
        value = word(library, "value", 63);
        *value = 0x0badcafe;
        SetEvent(ready);
        check(WaitForSingleObject(go, 20000) == WAIT_OBJECT_0, 64);
        check(*value == 0x00c0ffee, 65);
        break;
    }
}

void mainCRTStartup(void)
{
    const char *command = GetCommandLineA();
    HANDLE ready, go, process;
    HMODULE library;
    DWORD *value;
    while (*command && *command != '!') ++command;
    if (*command)
    {
        check(InterlockedIncrement((LONG *)&instances) > 0x100, 80);
        other_process(command[1]);
        ExitProcess(0);
    }
    check(instances == 1, 81);
    instances = 0x100;
    library = LoadLibraryA("MOVSHARE.DLL");
    check(library == PREFERRED, 1);
    value = word(library, "value", 2);
    check(*value == 1, 3);
    InitializeCriticalSection((CRITICAL_SECTION *)word(library, "lock", 4));
    *value = 0x12345678;
    finish(start('1'));
    check(*value == 0x87654321, 5);
    finish(start('2'));
    check(*value == 0x87654321, 6);
    finish(start('3'));
    check(*value == 0x87654321, 7);

    ready = CreateEventA(NULL, FALSE, FALSE, "MovedSectionReady");
    go = CreateEventA(NULL, FALSE, FALSE, "MovedSectionGo");
    process = start('5');
    check(WaitForSingleObject(ready, 20000) == WAIT_OBJECT_0, 8);
    check(*value == 0x0badcafe, 9);
    FreeLibrary(library);
    check(IsBadReadPtr(value, 4), 70);
    library = LoadLibraryA("MOVSHARE.DLL");
    check(library == PREFERRED, 71);
    check(*value == 0x0badcafe, 72);
    *value = 0x00c0ffee;
    SetEvent(go);
    finish(process);
    FreeLibrary(library);
    /* The last owner is gone, so the next one starts with the file. */
    library = LoadLibraryA("MOVSHARE.DLL");
    check(*word(library, "value", 73) == 1, 74);
    check(instances == 0x105, 82);
    ExitProcess(0);
}
#endif
