/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Where "Smooth edges of screen fonts" draws grey levels
   (tools/test_font_smoothing_host.py).

   FONTSM.EXE draws text black on white, Arial, Times New Roman and Courier
   New at heights from 8 to 40 pixels, with the default quality and with
   ANTIALIASED_QUALITY, on the screen and into a DIB section of 32 bits, and
   counts the pixels of each piece of text that are neither black nor
   white. Lines, to C:\FONTSM\OUT.TXT and to COM1:

     state STAGE: depth=BITS smoothing=SPI_GETFONTSMOOTHING stored=FontSmoothing
     grey STAGE TARGET FONT QUALITY=HEIGHT:COUNT,...

   STAGE is "before" (as Windows starts), "set" after SPI_SETFONTSMOOTHING
   with SPIF_UPDATEINIFILE and SPIF_SENDCHANGE, and "restart" at the next
   start of Windows. Under QEMU the first start switches the display to 16
   bits per pixel, also for the next start (CDS_UPDATEREGISTRY), sets the
   switch, writes C:\FONTSM\STAGE2 and restarts; the second start measures
   and ends with MEASURE_DONE. In Neo98 the test starts it with "before",
   "set" and, in a new session, "restart". */
#include <windows.h>
#include <stdarg.h>

#ifndef SPI_GETFONTSMOOTHING
#define SPI_GETFONTSMOOTHING 74
#define SPI_SETFONTSMOOTHING 75
#endif
#ifndef ANTIALIASED_QUALITY
#define ANTIALIASED_QUALITY 4
#endif

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}
void *memcpy(void *to, const void *from, unsigned n)
{
    unsigned char *q = to;
    const unsigned char *r = from;
    while (n--)
        *q++ = *r++;
    return to;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static void say(const char *format, ...)
{
    char text[600];
    DWORD n;
    va_list list;
    va_start(list, format);
    wvsprintfA(text, format, list);
    va_end(list);
    lstrcatA(text, "\r\n");
    WriteFile(out, text, lstrlenA(text), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, text, lstrlenA(text), &n, 0);
}
static void rest(DWORD ms)
{
    MSG m;
    DWORD until = GetTickCount() + ms;
    while ((long)(until - GetTickCount()) > 0)
    {
        /* The time may be over by now: a negative wait would never end. */
        long left = (long)(until - GetTickCount());
        MsgWaitForMultipleObjects(0, 0, FALSE, left > 0 ? left : 0, QS_ALLINPUT);
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }
}

static const char *const faces[3] = {"Arial", "Times New Roman", "Courier New"};
static const int heights[] = {8, 9, 10, 11, 12, 13, 14, 16, 18, 20, 24, 28, 32, 40};
enum { Heights = sizeof heights / sizeof heights[0] };
static HWND canvas;

/* The distinct colours of those pixels, of the last piece of text. */
static DWORD seen[32];
static int levels;
/* The pixels of the text that are neither black nor white, read through a
   copy into a DIB section of 32 bits. */
static int grey_of(HDC dc, int width, int height)
{
    BITMAPINFOHEADER info;
    HDC copy = CreateCompatibleDC(dc);
    void *bits = 0;
    HBITMAP bitmap;
    int i, n = -1;
    memset(&info, 0, sizeof info);
    info.biSize = sizeof info, info.biWidth = width, info.biHeight = -height, info.biPlanes = 1, info.biBitCount = 32;
    bitmap = CreateDIBSection(dc, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, 0, 0);
    if (bitmap && bits)
    {
        HGDIOBJ kept = SelectObject(copy, bitmap);
        const DWORD *p = bits;
        BitBlt(copy, 0, 0, width, height, dc, 0, 0, SRCCOPY);
        GdiFlush();
        for (n = 0, i = 0; i < width * height; ++i)
            if ((p[i] & 0xffffff) != 0 && (p[i] & 0xffffff) != 0xffffff)
            {
                int k;
                ++n;
                for (k = 0; k < levels && seen[k] != (p[i] & 0xffffff); ++k)
                    ;
                if (k == levels && levels < 32)
                    seen[levels++] = p[i] & 0xffffff;
            }
        SelectObject(copy, kept);
    }
    if (bitmap)
        DeleteObject(bitmap);
    DeleteDC(copy);
    return n;
}
static int draw(HDC dc, const char *face, int height, int quality)
{
    LOGFONTA lf;
    HFONT font, old;
    RECT all = {0, 0, 300, 60};
    memset(&lf, 0, sizeof lf);
    lf.lfHeight = -height;
    lf.lfQuality = (BYTE)quality;
    lstrcpyA(lf.lfFaceName, face);
    font = CreateFontIndirectA(&lf);
    FillRect(dc, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
    old = SelectObject(dc, font);
    SetTextColor(dc, RGB(0, 0, 0));
    SetBkMode(dc, TRANSPARENT);
    TextOutA(dc, 2, 2, "Agw Smooth", 10);
    SelectObject(dc, old);
    DeleteObject(font);
    GdiFlush();
    return grey_of(dc, 300, 60);
}
static void measure(const char *stage)
{
    char text[400];
    int target, f, q, i, value = -1;
    DWORD size = sizeof text;
    HKEY key;
    HDC dc = GetDC(0);
    SystemParametersInfoA(SPI_GETFONTSMOOTHING, 0, &value, 0);
    text[0] = 0;
    if (!RegOpenKeyExA(HKEY_CURRENT_USER, "Control Panel\\Desktop", 0, KEY_READ, &key))
    {
        if (RegQueryValueExA(key, "FontSmoothing", 0, 0, (BYTE *)text, &size))
            lstrcpyA(text, "none");
        RegCloseKey(key);
    }
    say("state %s: depth=%d smoothing=%d stored=%s", stage, GetDeviceCaps(dc, BITSPIXEL) * GetDeviceCaps(dc, PLANES),
        value, text);
    ReleaseDC(0, dc);
    for (target = 0; target < 2; ++target)
        for (f = 0; f < 3; ++f)
            for (q = 0; q < 2; ++q)
            {
                HDC paint;
                HBITMAP bitmap = 0, kept = 0;
                void *bits = 0;
                if (target)
                {
                    BITMAPINFOHEADER info;
                    HDC screen = GetDC(0);
                    memset(&info, 0, sizeof info);
                    info.biSize = sizeof info, info.biWidth = 300, info.biHeight = -60, info.biPlanes = 1;
                    info.biBitCount = 32;
                    paint = CreateCompatibleDC(screen);
                    bitmap = CreateDIBSection(screen, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, 0, 0);
                    kept = SelectObject(paint, bitmap);
                    ReleaseDC(0, screen);
                }
                else
                    paint = GetDC(canvas);
                wsprintfA(text, "grey %s %s %s %s=", stage, target ? "dib" : "screen", faces[f], q ? "antialiased" : "default");
                for (i = 0; i < Heights; ++i)
                {
                    levels = 0;
                    wsprintfA(text + lstrlenA(text), "%s%d:%d", i ? "," : "", heights[i],
                              draw(paint, faces[f], heights[i], q ? ANTIALIASED_QUALITY : DEFAULT_QUALITY));
                }
                say("%s", text);
                /* The grey values of the largest size, the last drawn. */
                {
                    int k;
                    text[0] = 0;
                    for (k = 0; k < levels; ++k)
                        wsprintfA(text + lstrlenA(text), "%s%06lx", k ? "," : "", (unsigned long)seen[k]);
                    say("levels %s %s %s %s=%d:%s", stage, target ? "dib" : "screen", faces[f],
                        q ? "antialiased" : "default", levels, text);
                }
                if (target)
                {
                    SelectObject(paint, kept);
                    DeleteObject(bitmap);
                    DeleteDC(paint);
                }
                else
                    ReleaseDC(canvas, paint);
            }
}

static const char *argument(void)
{
    const char *line = GetCommandLineA();
    if (*line == '"')
    {
        ++line;
        while (*line && *line != '"')
            ++line;
        if (*line)
            ++line;
    }
    else
        while (*line && *line != ' ')
            ++line;
    while (*line == ' ')
        ++line;
    return line;
}

void mainCRTStartup(void)
{
    const char *arg = argument();
    WNDCLASSA k;
    int stage2;
    CreateDirectoryA("C:\\FONTSM", 0);
    stage2 = GetFileAttributesA("C:\\FONTSM\\STAGE2") != INVALID_FILE_ATTRIBUTES;
    out = CreateFileA(stage2 || !lstrcmpA(arg, "restart") ? "C:\\FONTSM\\OUT2.TXT" : "C:\\FONTSM\\OUT.TXT",
                      GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&k, 0, sizeof k);
    k.lpfnWndProc = DefWindowProcA;
    k.hInstance = GetModuleHandleA(0);
    k.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    k.lpszClassName = "FontSmoothing";
    RegisterClassA(&k);
    canvas = CreateWindowExA(WS_EX_TOPMOST, "FontSmoothing", "", WS_POPUP | WS_VISIBLE, 20, 20, 300, 60, 0, 0, k.hInstance, 0);
    rest(1500);
    if (stage2 || !lstrcmpA(arg, "restart"))
    {
        /* Under QEMU the lines of the first start went to a serial log that
           the restart began again: they come once more from its file. */
        if (stage2 && com != INVALID_HANDLE_VALUE)
        {
            static char first[16384];
            DWORD n = 0;
            HANDLE f = CreateFileA("C:\\FONTSM\\OUT.TXT", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
            if (f != INVALID_HANDLE_VALUE && ReadFile(f, first, sizeof first, &n, 0))
                WriteFile(com, first, n, &n, 0);
            if (f != INVALID_HANDLE_VALUE)
                CloseHandle(f);
        }
        measure("restart");
        say("done");
        say("MEASURE_DONE");
        CloseHandle(out);
        ExitProcess(0);
    }
    if (com != INVALID_HANDLE_VALUE && !*arg)
    {
        /* Under QEMU: 16 bits per pixel, now and at the next start. */
        DEVMODEA mode;
        memset(&mode, 0, sizeof mode);
        mode.dmSize = sizeof mode;
        mode.dmBitsPerPel = 16;
        mode.dmFields = DM_BITSPERPEL;
        say("mode %ld", (long)ChangeDisplaySettingsA(&mode, CDS_UPDATEREGISTRY));
        rest(2500);
    }
    if (!*arg || !lstrcmpA(arg, "before"))
        measure("before");
    if (!*arg || !lstrcmpA(arg, "set"))
    {
        say("set %d", SystemParametersInfoA(SPI_SETFONTSMOOTHING, TRUE, 0, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE));
        rest(1500);
        measure("set");
    }
    if (*arg || com == INVALID_HANDLE_VALUE)
    {
        say("done");
        CloseHandle(out);
        ExitProcess(0);
    }
    CloseHandle(CreateFileA("C:\\FONTSM\\STAGE2", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    say("restarting");
    CloseHandle(out);
    ExitWindowsEx(EWX_REBOOT | EWX_FORCE, 0);
    Sleep(60000);
    ExitProcess(0);
}
