/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * \\.\QUARTZ.VXD, DirectShow's ring buffers (tools/test_quartz_vxd_host.py).
 *
 * QUARTZ.DLL opens the VxD on Windows 95 and 98 and asks it for a ring:
 * DeviceIoControl code 1 with a page count N answers the address of 2N
 * pages whose second half is the first half again; code 2 frees it; code 0
 * answers the version. The program asks for rings of one and of four pages
 * and writes:
 *
 *   open=1 when the device opens, error otherwise
 *   version=ok,value,returned  code 0
 *   ringN=ok,returned,private,low-to-high,high-to-low,zero,state-after-free
 *     ok           DeviceIoControl's answer
 *     private      1 when the address lies below 80000000h
 *     low-to-high  1 when a byte written into the first half shows in the second
 *     high-to-low  1 when a byte written into the second half shows in the first
 *     zero         1 when the pages read as zero at first
 *     state        VirtualQuery's State of the address after code 2 (10000h: free)
 *   ring53808     the same for the ring QUARTZ.DLL's MPEG-1 splitter asks for
 *                 when ffmpeg wrote the file (a hundred times its mux rate of
 *                 about 110 MB/s; only the first and last pages are read)
 *   bad=ok,error  an unknown code
 *   small=ok,returned  code 1 with an output of two bytes
 *
 * Every line goes into C:\QTZVXD\RESULT.TXT and to COM1, the last
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 * "QTZVXD.EXE chain" leaves MEASURE_DONE out, for a program that runs it
 * first and measures more (tools/directshow_mpeg_fixture.c).
 *
 * QTZVXD.EXE state (Neo98 only, tools/test_quartz_vxd_host.py): a ring of
 * sixteen pages, the size QUARTZ.DLL asks for, with a mark in its first
 * half, and a window titled "QtzRing ready" while the machine is saved. A
 * key in the window, after the state was loaded in another host, checks
 * the ring and frees it:
 *   state=mark,low-to-high,high-to-low,state-after-free  (C:\QTZVXD\STATE.TXT)
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[300];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}

static void ring(HANDLE device, DWORD pages)
{
    char text[200];
    DWORD address = 0, returned = 0, given = 0, size = pages * 4096, i, zero = 1;
    MEMORY_BASIC_INFORMATION info;
    BOOL ok = DeviceIoControl(device, 1, &pages, 4, &address, 4, &given, 0);
    unsigned char *p = (unsigned char *)address;
    int low = 0, high = 0;
    DWORD state = 0;
    if (ok && address && address != 0xffffffffu)
    {
        /* A large ring is read only at its first and last pages, which the
         * machine then has to commit (the measured one has 128 MB). */
        for (i = 0; i < size; i += 512)
        {
            if (size > 0x100000 && i == 4096)
                i = size - 4096;
            if (p[i] || p[size + i])
                zero = 0;
        }
        p[100] = 0x5a;
        low = p[size + 100] == 0x5a;
        p[2 * size - 1] = 0xa5;
        high = p[size - 1] == 0xa5;
        DeviceIoControl(device, 2, &address, 4, 0, 0, &returned, 0);
        ZeroMemory(&info, sizeof info);
        VirtualQuery(p, &info, sizeof info);
        state = info.State;
    }
    wsprintfA(text, "ring%lu=%d,%lu,%d,%d,%d,%lu,%lx", pages, ok ? 1 : 0, given, address < 0x80000000u ? 1 : 0,
              low, high, zero, state);
    line(text);
}

static DWORD state_ring;
static HANDLE state_device;
static LRESULT CALLBACK state_procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_KEYDOWN && state_ring)
    {
        volatile unsigned char *p = (volatile unsigned char *)state_ring; // the halves alias: no reordering
        const DWORD size = 16 * 4096;
        char text[100];
        DWORD returned = 0, n;
        MEMORY_BASIC_INFORMATION info;
        int mark = p[size + 300] == 0x3c, low, high;
        HANDLE file;
        p[500] = 0x77;
        low = p[size + 500] == 0x77;
        p[2 * size - 20] = 0x99;
        high = p[size - 20] == 0x99;
        DeviceIoControl(state_device, 2, &state_ring, 4, 0, 0, &returned, 0);
        ZeroMemory(&info, sizeof info);
        VirtualQuery((void *)p, &info, sizeof info);
        wsprintfA(text, "state=%d,%d,%d,%lx\r\n", mark, low, high, info.State);
        file = CreateFileA("C:\\QTZVXD\\STATE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        WriteFile(file, text, lstrlenA(text), &n, 0);
        CloseHandle(file);
        state_ring = 0;
        PostQuitMessage(0);
    }
    return DefWindowProcA(w, m, wp, lp);
}
static void state_case(void)
{
    WNDCLASSA wc;
    MSG msg;
    DWORD pages = 16, returned = 0;
    HWND window;
    CreateDirectoryA("C:\\QTZVXD", 0);
    state_device = CreateFileA("\\\\.\\QUARTZ.VXD", GENERIC_WRITE, FILE_SHARE_WRITE, 0, OPEN_EXISTING,
                               FILE_ATTRIBUTE_NORMAL, 0);
    DeviceIoControl(state_device, 1, &pages, 4, &state_ring, 4, &returned, 0);
    if (state_ring && state_ring != 0xffffffffu)
        ((unsigned char *)state_ring)[300] = 0x3c;
    else
        state_ring = 0;
    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = state_procedure;
    wc.hInstance = GetModuleHandleA(0);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.lpszClassName = "QtzRing";
    RegisterClassA(&wc);
    window = CreateWindowExA(0, "QtzRing", state_ring ? "QtzRing ready" : "QtzRing failed",
                             WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 300, 200, 0, 0, wc.hInstance, 0);
    SetForegroundWindow(window);
    SetFocus(window);
    while (GetMessageA(&msg, 0, 0, 0) > 0)
    {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    ExitProcess(0);
}

void mainCRTStartup(void)
{
    char text[100];
    HANDLE device;
    DWORD value = 0, returned = 0, pages = 1;
    unsigned short small = 0;
    BOOL ok;
    const char *command = GetCommandLineA();
    if (lstrlenA(command) >= 5 && !lstrcmpA(command + lstrlenA(command) - 5, "state"))
        state_case();
    CreateDirectoryA("C:\\QTZVXD", 0);
    out = CreateFileA("C:\\QTZVXD\\RESULT.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    device = CreateFileA("\\\\.\\QUARTZ.VXD", GENERIC_WRITE, FILE_SHARE_WRITE, 0, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (device == INVALID_HANDLE_VALUE)
    {
        wsprintfA(text, "open=%lu", GetLastError());
        line(text);
    }
    else
    {
        line("open=1");
        ok = DeviceIoControl(device, 0, 0, 0, &value, 4, &returned, 0);
        wsprintfA(text, "version=%d,%lx,%lu", ok ? 1 : 0, value, returned);
        line(text);
        ring(device, 1);
        ring(device, 4);
        ring(device, 53808);
        SetLastError(0);
        ok = DeviceIoControl(device, 7, 0, 0, 0, 0, &returned, 0);
        wsprintfA(text, "bad=%d,%lu", ok ? 1 : 0, GetLastError());
        line(text);
        returned = 0xeeee;
        ok = DeviceIoControl(device, 1, &pages, 4, &small, 2, &returned, 0);
        wsprintfA(text, "small=%d,%lu", ok ? 1 : 0, returned);
        line(text);
        CloseHandle(device);
    }
    if (lstrlenA(command) < 5 || lstrcmpA(command + lstrlenA(command) - 5, "chain"))
        line("MEASURE_DONE");
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    ExitProcess(0);
}
