// SPDX-License-Identifier: GPL-2.0-or-later
// Win9x CLR 2.0 startup query. No managed code or .NET installation required.
// Build as a freestanding i386 PE with KERNEL32 and mainCRTStartup.
// Run with neo98-cli --exe 'C:\NDPTEST.EXE'. Exit 0 means success.
typedef unsigned U;
#define IMPORT __declspec(dllimport) __stdcall
U IMPORT CreateFileA(const char *, U, U, void *, U, U, void *);
U IMPORT DeviceIoControl(U, U, void *, U, void *, U, U *, void *);
U IMPORT GetLastError(void);
U IMPORT CloseHandle(U);
void IMPORT ExitProcess(U);
#define CHECK(x) do { if (!(x)) ExitProcess(__LINE__); } while (0)

void mainCRTStartup(void)
{
    const U query = 0x86427531u;
    U input = 0, value = 0, bytes = 0;
    U device = CreateFileA("\\\\.\\NDPHLPR.VXD", 0x80000000u, 1, 0, 3, 0x44000000u, 0);
    CHECK(device != ~0u);
    CHECK(DeviceIoControl(device, query, &input, sizeof input, &value, sizeof value, &bytes, 0));
    CHECK(value == 0x40 && bytes == sizeof value);
    value = 123;
    CHECK(!DeviceIoControl(device, query, &input, sizeof input, &value, 3, &bytes, 0));
    CHECK(GetLastError() == 122 && value == 123);
    CHECK(!DeviceIoControl(device, 1, 0, 0, &value, sizeof value, &bytes, 0));
    CHECK(GetLastError() == 50 && value == 123);
    CHECK(CloseHandle(device));
    ExitProcess(0);
}
