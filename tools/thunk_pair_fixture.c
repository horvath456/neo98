// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Andreas Horvath
// A program with a flat thunk pair of its own: PAIR32.DLL connects the 16-bit
// PAIR16.DLL that lies beside it and beside the program, and nowhere in the
// Windows directories. With PAIR_DLL this file is the DLL, without it the
// program (tools/test_thunk_pair_host.py).
typedef unsigned U;
#define IMPORT __declspec(dllimport)
#define P(x) ((U)(x))
IMPORT U __stdcall GetProcAddress(U, const char *);
IMPORT U __stdcall GetModuleHandleA(const char *);
#ifdef PAIR_DLL
U block[16] = {0x3130534c, 0x000098aa}, transition;
// The import stub of the thunk compiler: the token of the first routine out
// of the target table, the arguments as words, the answer in DX:AX.
__asm__(".text\n.globl _Difference@8\n_Difference@8:\n"
        " movb $0,%cl\n pushl %ebp\n movl %esp,%ebp\n pushl %ecx\n subl $0x3c,%esp\n"
        " pushw 8(%ebp)\n pushw 12(%ebp)\n movl _block+8,%edx\n movl (%edx),%edx\n"
        " call *_transition\n shll $16,%eax\n shrdl $16,%edx,%eax\n leave\n ret $8\n");
int __stdcall DllMain(U instance, U reason, U reserved)
{
    (void)reserved;
    const U kernel = GetModuleHandleA("KERNEL32.DLL");
    typedef U(__stdcall * Connect)(U, const char *, const char *, const char *, U, U);
    transition = GetProcAddress(kernel, "QT_Thunk");
    return ((Connect)GetProcAddress(kernel, "ThunkConnect32"))(P(block), "pair_ThunkData16", PAIR_DLL, "PAIR32.DLL",
                                                               instance, reason) != 0;
}
#else
IMPORT U __stdcall LoadLibraryA(const char *);
IMPORT U __stdcall FreeLibrary(U);
IMPORT U __stdcall GetLastError(void);
IMPORT U __stdcall SetCurrentDirectoryA(const char *);
IMPORT U __stdcall CreateFileA(const char *, U, U, U, U, U, U);
IMPORT int __stdcall WriteFile(U, const void *, U, U *, U);
IMPORT int __stdcall CloseHandle(U);
IMPORT void __stdcall ExitProcess(U);
IMPORT int wsprintfA(char *, const char *, ...);
static U file;
static void Line(const char *name, U value)
{
    char text[80];
    U done, n = wsprintfA(text, "%s=%lx\r\n", name, value);
    WriteFile(file, text, n, &done, 0);
}
void mainCRTStartup(void)
{
    file = CreateFileA("C:\\PAIR.TXT", 0x40000000, 0, 0, 2, 0x80, 0);
    SetCurrentDirectoryA("C:\\WINDOWS");
    for (U round = 0; round < 2; ++round)
    {
        const U library = LoadLibraryA("C:\\PAIR\\PAIR32.DLL");
        Line("loaded", library != 0);
        U(__stdcall * difference)(U, U) = (void *)GetProcAddress(library, "Difference");
        if (difference) Line("difference", difference(50, 8));
        Line("freed", FreeLibrary(library));
    }
    // A pair whose 16-bit half is missing is refused, and with it the DLL.
    const U lone = LoadLibraryA("C:\\PAIR\\LONE32.DLL");
    Line("lone", lone != 0);
    Line("error", lone ? 0 : GetLastError());
    Line("done", 1);
    CloseHandle(file);
    ExitProcess(0);
}
#endif
