/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Loads two DLLs for tools/test_kernelex_host.py. KERNELEX.DLL is a DLL with
   the name and an export of KernelEx, whose entry point reads through a null
   pointer as KernelEx does where it does not find the module table of
   Microsoft's KERNEL32; the loader has to refuse it as if the entry point
   had answered FALSE. OTHER.DLL is the same file under another name without
   that code and has to load. Compiled with -DLIBRARY it is the DLL. Exit
   code 0 is a pass, otherwise the failed check. */
typedef unsigned U;
#define API __declspec(dllimport) __stdcall
#ifdef LIBRARY
__declspec(dllexport) U kexGetKEXVersion(void) { return 0x04050002; }
U __stdcall DllMain(U instance, U reason, U reserved)
{
    (void)instance; (void)reserved;
#ifdef FAULT
    if (reason == 1) return *(volatile U *)0;
#endif
    return reason | 1;
}
#else
API void ExitProcess(U);
API U LoadLibraryA(const char *);
API U GetModuleHandleA(const char *);
API U GetLastError(void);
void __cdecl mainCRTStartup(void)
{
    if (LoadLibraryA("C:\\KERNELEX.DLL")) ExitProcess(1);
    if (GetLastError() != 1114) ExitProcess(2); /* ERROR_DLL_INIT_FAILED */
    if (GetModuleHandleA("KERNELEX.DLL")) ExitProcess(3);
    if (!LoadLibraryA("C:\\OTHER.DLL")) ExitProcess(4);
    ExitProcess(0);
}
#endif
