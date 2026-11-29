/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * Three answers of Windows 98 SE that Neo98 stopped at
 * (tools/test_utf7_drive_input_host.py):
 *
 *   utf7      MultiByteToWideChar and WideCharToMultiByte with code page
 *             65000 (UTF-7): strings, their sizes, flags, a short buffer
 *   drive     GetDriveTypeA of a root, a folder, a folder named outside
 *             ASCII and a UNC name, after SetFileApisToOEM as before it
 *   hardware  SendInput with INPUT_HARDWARE to a window with the focus:
 *             what it answers and the message that arrives
 *
 * The lines go into C:\MEAS\UDI.TXT and, when it opens, to COM1; the last
 * is MEASURE_DONE (the same program measures the real Windows under QEMU).
 */
#include <windows.h>

void *memset(void *d, int c, unsigned n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, unsigned n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static char line[2048];
static void put(const char *s)
{
    DWORD n;
    WriteFile(out, s, lstrlenA(s), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, s, lstrlenA(s), &n, 0);
}
static void putl(void) { lstrcatA(line, "\r\n"); put(line); }
static void hexs(char *to, const unsigned char *p, int n)
{
    static const char d[] = "0123456789abcdef";
    int i;
    for (i = 0; i < n; ++i) { to[2 * i] = d[p[i] >> 4]; to[2 * i + 1] = d[p[i] & 15]; }
    to[2 * n] = 0;
}

/* ---------------------------------------------------------------- UTF-7 */
static void utf7(void)
{
    static const char *const in[] = {"Hi Mom -+Jjo--!", "+ZeVnLIqe-", "A+ImIDkQ.", "+-", "+AGEAYgBj-", "+AG",
                                     "a~b\\c", "+ZeVnLIqe", "+!", "+AGE-x", "+AGEA-", "abc\x80\xff", ""};
    static const WCHAR w1[] = {'H', 'i', ' ', 'M', 'o', 'm', ' ', '-', 0x263a, '-', '!', 0};
    static const WCHAR w2[] = {0x65e5, 0x672c, 0x8a9e, 0};
    static const WCHAR w3[] = {'A', 0x2262, 0x0391, '.', 0};
    static const WCHAR w4[] = {'+', 0};
    static const WCHAR w5[] = {'a', '~', 'b', '\\', 'c', '\r', '\n', 0};
    static const WCHAR w6[] = {0x20ac, 'x', 0};
    static const WCHAR w7[] = {'a', '!', '"', '#', '$', '%', '&', '*', ';', '<', '=', '>', '@', '[', ']', '^', '_', '`', '{', '|', '}', 0};
    static const WCHAR w8[] = {0xd800, 0xdc00, 'x', 0};
    static const WCHAR *const win[] = {w1, w2, w3, w4, w5, w6, w7, w8};
    int i, n;
    WCHAR w[80];
    char b[200], hex[400];
    for (i = 0; i < (int)(sizeof in / sizeof *in); ++i)
    {
        int len;
        for (n = 0; n < 80; ++n) w[n] = 0xcccc;
        SetLastError(0);
        n = MultiByteToWideChar(65000, 0, in[i], -1, w, 80);
        len = n > 0 ? n : 0;
        hexs(hex, (const unsigned char *)w, len * 2 > 190 ? 190 : len * 2);
        wsprintfA(line, "utf7 mb2wc[%d] n=%d err=%u w=%s size=%d", i, n, (unsigned)GetLastError(), hex,
                  MultiByteToWideChar(65000, 0, in[i], -1, 0, 0));
        putl();
    }
    SetLastError(0);
    n = MultiByteToWideChar(65000, 1, "abc", -1, w, 80);
    wsprintfA(line, "utf7 mb2wc flags1 n=%d err=%u", n, (unsigned)GetLastError());
    putl();
    SetLastError(0);
    n = MultiByteToWideChar(65000, 0, "+ZeVnLIqe-", 4, w, 80);
    hexs(hex, (const unsigned char *)w, n > 0 ? n * 2 : 0);
    wsprintfA(line, "utf7 mb2wc count4 n=%d err=%u w=%s", n, (unsigned)GetLastError(), hex);
    putl();
    SetLastError(0);
    n = MultiByteToWideChar(65000, 0, "+ZeVnLIqe-", -1, w, 2);
    wsprintfA(line, "utf7 mb2wc small n=%d err=%u", n, (unsigned)GetLastError());
    putl();
    for (i = 0; i < (int)(sizeof win / sizeof *win); ++i)
    {
        for (n = 0; n < 200; ++n) b[n] = (char)0xcc;
        SetLastError(0);
        n = WideCharToMultiByte(65000, 0, win[i], -1, b, 200, 0, 0);
        hexs(hex, (const unsigned char *)b, n > 0 ? (n > 190 ? 190 : n) : 0);
        wsprintfA(line, "utf7 wc2mb[%d] n=%d err=%u b=%s size=%d", i, n, (unsigned)GetLastError(), hex,
                  WideCharToMultiByte(65000, 0, win[i], -1, 0, 0, 0, 0));
        putl();
    }
    {
        BOOL used = 7;
        SetLastError(0);
        n = WideCharToMultiByte(65000, 0, w1, -1, b, 200, "?", 0);
        wsprintfA(line, "utf7 wc2mb default n=%d err=%u", n, (unsigned)GetLastError());
        putl();
        SetLastError(0);
        n = WideCharToMultiByte(65000, 0, w1, -1, b, 200, 0, &used);
        wsprintfA(line, "utf7 wc2mb used n=%d err=%u used=%d", n, (unsigned)GetLastError(), used);
        putl();
        SetLastError(0);
        n = WideCharToMultiByte(65000, 0x400, w1, -1, b, 200, 0, 0);
        wsprintfA(line, "utf7 wc2mb flags400 n=%d err=%u", n, (unsigned)GetLastError());
        putl();
        SetLastError(0);
        n = WideCharToMultiByte(65000, 0, w2, -1, b, 4, 0, 0);
        wsprintfA(line, "utf7 wc2mb small n=%d err=%u", n, (unsigned)GetLastError());
        putl();
        SetLastError(0);
        n = WideCharToMultiByte(65000, 0, w2, 2, b, 200, 0, 0);
        hexs(hex, (const unsigned char *)b, n > 0 ? n : 0);
        wsprintfA(line, "utf7 wc2mb count2 n=%d err=%u b=%s", n, (unsigned)GetLastError(), hex);
        putl();
    }
}

/* ------------------------------------------------------------ drive type */
static void drive_type(void)
{
    UINT a, b, c, d, e, f;
    BOOL made = CreateDirectoryA("C:\\MEAS\\\xe4", 0);
    a = GetDriveTypeA("C:\\MEAS\\\xe4\\");
    b = GetDriveTypeA("C:\\");
    c = GetDriveTypeA("C:\\MEAS\\");
    SetFileApisToOEM();
    d = GetDriveTypeA("C:\\MEAS\\\x84\\");
    e = GetDriveTypeA("C:\\MEAS\\\xe4\\");
    f = GetDriveTypeA("C:\\");
    SetFileApisToANSI();
    wsprintfA(line, "drive made=%d ansi(e4)=%u root=%u meas=%u oem(84)=%u oem(e4)=%u oemroot=%u x=%u", made, a, b, c,
              d, e, f, GetDriveTypeA("\\\\x\\y\\"));
    putl();
}

/* ------------------------------------------------------------ SendInput */
static UINT got[16], gotw[16], gotl[16], gotcount;
static LRESULT CALLBACK record(HWND h, UINT m, WPARAM w, LPARAM l)
{
    if (gotcount < 16 && m != WM_PAINT && m != WM_NCPAINT && m != WM_ERASEBKGND && m != WM_TIMER &&
        m != WM_GETICON && m != WM_SETCURSOR && m != WM_NCHITTEST && m != WM_MOUSEMOVE && m != WM_NCMOUSEMOVE)
    {
        got[gotcount] = m;
        gotw[gotcount] = (UINT)w;
        gotl[gotcount++] = (UINT)l;
    }
    return DefWindowProcA(h, m, w, l);
}
typedef UINT(WINAPI *SendInputProc)(UINT, void *, int);
static void hardware(void)
{
    WNDCLASSA c = {0};
    HWND h;
    MSG msg;
    UINT i, n;
    DWORD record_[7];
    SendInputProc send = (SendInputProc)GetProcAddress(GetModuleHandleA("USER32.DLL"), "SendInput");
    c.lpfnWndProc = record;
    c.hInstance = GetModuleHandleA(0);
    c.lpszClassName = "HwProbe";
    RegisterClassA(&c);
    h = CreateWindowExA(0, "HwProbe", "hw", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 50, 50, 200, 150, 0, 0, 0, 0);
    SetForegroundWindow(h);
    SetFocus(h);
    while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE)) DispatchMessageA(&msg);
    gotcount = 0;
    for (i = 0; i < 7; ++i) record_[i] = 0;
    record_[0] = 2;                 /* INPUT_HARDWARE */
    record_[1] = WM_USER + 5;       /* uMsg */
    record_[2] = 0x00340012;        /* wParamL 12h, wParamH 34h */
    SetLastError(0);
    n = send ? send(1, record_, 28) : 9999;
    wsprintfA(line, "hardware ret=%u err=%u", n, (unsigned)GetLastError());
    putl();
    Sleep(50);
    while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
    {
        wsprintfA(line, "hardware queued hwnd=%d msg=%x w=%x l=%x", msg.hwnd == h ? 1 : (msg.hwnd ? 2 : 0), msg.message,
                  (unsigned)msg.wParam, (unsigned)msg.lParam);
        putl();
        DispatchMessageA(&msg);
    }
    for (i = 0; i < gotcount; ++i)
    {
        wsprintfA(line, "hardware got msg=%x w=%x l=%x", got[i], gotw[i], gotl[i]);
        putl();
    }
    DestroyWindow(h);
}


void mainCRTStartup(void)
{
    CreateDirectoryA("C:\\MEAS", 0);
    out = CreateFileA("C:\\MEAS\\UDI.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    utf7();
    drive_type();
    hardware();
    put("MEASURE_DONE\r\n");
    CloseHandle(out);
    ExitProcess(0);
}
