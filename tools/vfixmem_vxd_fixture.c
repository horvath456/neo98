/* SPDX-License-Identifier: GPL-2.0-or-later
   \\.\VFIXMEM.VXD as Titanic: Adventure Out of Time uses it
   (tools/test_vfixmem_vxd_host.py): how many pages there are, a block of
   them, writes into the whole block, and the end of it. */
#include <windows.h>

static HANDLE out;

static void say(const char *name, unsigned value)
{
    char text[80];
    DWORD done;
    wsprintfA(text, "%s=%x\r\n", name, value);
    WriteFile(out, text, lstrlenA(text), &done, 0);
}

static unsigned state(unsigned address)
{
    MEMORY_BASIC_INFORMATION info;
    return VirtualQuery((void *)address, &info, sizeof info) ? info.State : 0;
}

void __stdcall mainCRTStartup(void)
{
    unsigned value = 0, pages = 1000, address = 0, i, wrong = 0;
    DWORD got = 0;
    HANDLE h;
    out = CreateFileA("C:\\VFIXMEM.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    h = CreateFileA("\\\\.\\VFIXMEM.VXD", 0, 0, 0, 0, FILE_FLAG_DELETE_ON_CLOSE, 0);
    say("opened", h != INVALID_HANDLE_VALUE);
    say("version", DeviceIoControl(h, 1, 0, 0, &value, 4, &got, 0) ? value : 0);
    say("version bytes", got);
    value = 0;
    say("asked", DeviceIoControl(h, 2, 0, 0, &value, 4, &got, 0));
    say("enough", value >= pages && value < 0x80000);
    say("allocated", DeviceIoControl(h, 3, &pages, 4, &address, 4, &got, 0));
    say("state", state(address));
    if (address)
    {
        for (i = 0; i < pages * 1024; ++i) ((unsigned *)address)[i] = i ^ 0x5a5a5a5a;
        for (i = 0; i < pages * 1024; ++i) wrong += ((unsigned *)address)[i] != (i ^ 0x5a5a5a5a);
    }
    say("wrong", wrong);
    say("freed", DeviceIoControl(h, 4, &address, 4, 0, 0, &got, 0));
    say("state after", state(address));
    pages = 0x90000;
    address = 1;
    say("too much", DeviceIoControl(h, 3, &pages, 4, &address, 4, &got, 0));
    say("address", address);
    value = 0x1234;
    say("short", DeviceIoControl(h, 2, 0, 0, &value, 2, &got, 0));
    say("unchanged", value);
    say("lock", DeviceIoControl(h, 5, &address, 8, 0, 0, &got, 0) ? 0 : GetLastError());
    say("unknown code", DeviceIoControl(h, 9, 0, 0, 0, 0, &got, 0) ? 0 : GetLastError());
    say("closed", CloseHandle(h));
    CloseHandle(out);
    ExitProcess(0);
}
