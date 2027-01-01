/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Bitmaps in a Windows metafile, recorded and played back
   (tools/test_metafile_bitmap_host.py).

   MFBITS.EXE records a metafile (CreateMetaFile) with a picture in each of
   the ways a program or an OLE server puts one there: BitBlt and StretchBlt
   from a bitmap compatible with the screen, StretchDIBits and
   SetDIBitsToDevice of DIBs of 4, 8, 16 (5-5-5 and 5-6-5), 24 and 32 bits,
   each a square of 8 by 8 pixels, red at the top, blue at the bottom. It
   writes the records the metafile holds, then plays it (PlayMetaFile) into
   a window, as the presentation of an OLE object is drawn, at its size and
   stretched in MM_ANISOTROPIC, and reads the middle of each square's top
   and bottom half. The display at 16 and at 32 bits per pixel. Lines, to
   C:\MFBITS\OUT.TXT and to COM1:

     depth BITS
     record FUNCTION WORDS: PARAMETER WORDS (the first 26)
     play KIND N top=RRGGBB bottom=RRGGBB

   The same program measures the real Windows under QEMU. */
#include <windows.h>
#include <stdarg.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static void say(const char *format, ...)
{
    char text[400];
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

typedef struct
{
    BITMAPINFOHEADER h;
    DWORD colors[256];
} Info;
static BYTE pixels[8 * 8 * 4];

/* An 8x8 DIB, top half red, bottom half blue, bottom-up. */
static void make_dib(int depth, int six, Info *info)
{
    int x, y, stride = ((8 * depth + 31) / 32) * 4;
    memset(info, 0, sizeof *info);
    memset(pixels, 0, sizeof pixels);
    info->h.biSize = sizeof info->h, info->h.biWidth = 8, info->h.biHeight = 8, info->h.biPlanes = 1;
    info->h.biBitCount = (WORD)depth;
    if (depth <= 8)
    {
        info->colors[0] = 0x0000ff;  /* blue, BGRX */
        info->colors[1] = 0xff0000;  /* red */
        info->h.biClrUsed = 2;
    }
    if (six)
    {
        info->h.biCompression = BI_BITFIELDS;
        info->colors[0] = 0xf800, info->colors[1] = 0x07e0, info->colors[2] = 0x001f;
    }
    for (y = 0; y < 8; ++y)
        for (x = 0; x < 8; ++x)
        {
            const int red = y >= 4; /* bottom-up: rows 4..7 are the top */
            BYTE *p = pixels + y * stride;
            switch (depth)
            {
            case 4: p[x / 2] |= (BYTE)((red ? 1 : 0) << (x & 1 ? 0 : 4)); break;
            case 8: p[x] = (BYTE)(red ? 1 : 0); break;
            case 16:
            {
                const WORD v = six ? (red ? 0xf800 : 0x001f) : (red ? 0x7c00 : 0x001f);
                p[x * 2] = (BYTE)v, p[x * 2 + 1] = (BYTE)(v >> 8);
                break;
            }
            case 24: p[x * 3] = red ? 0 : 255, p[x * 3 + 1] = 0, p[x * 3 + 2] = red ? 255 : 0; break;
            case 32: p[x * 4] = red ? 0 : 255, p[x * 4 + 1] = 0, p[x * 4 + 2] = red ? 255 : 0; break;
            }
        }
}

static const char *const kinds[] = {"bitblt", "stretchblt", "stretchdib4",  "stretchdib8", "stretchdib16",
                                    "stretchdib565", "stretchdib24", "stretchdib32", "setdib8",    "setdib24"};
enum { Kinds = sizeof kinds / sizeof kinds[0] };

static void record(HDC mf, HDC screen)
{
    int k;
    for (k = 0; k < Kinds; ++k)
    {
        const int x = 10 + k * 20, y = 10;
        Info info;
        if (k < 2)
        {
            HDC memory = CreateCompatibleDC(screen);
            HBITMAP bitmap = CreateCompatibleBitmap(screen, 8, 8);
            HGDIOBJ old = SelectObject(memory, bitmap);
            RECT top = {0, 0, 8, 4}, bottom = {0, 4, 8, 8};
            HBRUSH red = CreateSolidBrush(RGB(255, 0, 0)), blue = CreateSolidBrush(RGB(0, 0, 255));
            FillRect(memory, &top, red);
            FillRect(memory, &bottom, blue);
            if (k == 0)
                BitBlt(mf, x, y, 8, 8, memory, 0, 0, SRCCOPY);
            else
                StretchBlt(mf, x, y, 8, 8, memory, 0, 0, 8, 8, SRCCOPY);
            SelectObject(memory, old);
            DeleteObject(bitmap);
            DeleteObject(red);
            DeleteObject(blue);
            DeleteDC(memory);
            continue;
        }
        {
            static const int depths[] = {4, 8, 16, 16, 24, 32, 8, 24};
            const int depth = depths[k - 2], six = k == 5;
            make_dib(depth, six, &info);
            if (k < 8)
                StretchDIBits(mf, x, y, 8, 8, 0, 0, 8, 8, pixels, (BITMAPINFO *)&info, DIB_RGB_COLORS, SRCCOPY);
            else
                SetDIBitsToDevice(mf, x, y, 8, 8, 0, 0, 0, 8, pixels, (BITMAPINFO *)&info, DIB_RGB_COLORS);
        }
    }
}

static void play(HWND window, HMETAFILE mf, int stretched)
{
    HDC dc = GetDC(window);
    RECT all = {0, 0, 600, 100};
    int k;
    FillRect(dc, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
    if (stretched)
    {
        SetMapMode(dc, MM_ANISOTROPIC);
        SetWindowExtEx(dc, 220, 30, 0);
        SetViewportExtEx(dc, 440, 60, 0);
    }
    PlayMetaFile(dc, mf);
    SetMapMode(dc, MM_TEXT);
    GdiFlush();
    for (k = 0; k < Kinds; ++k)
    {
        const int f = stretched ? 2 : 1, x = (10 + k * 20 + 4) * f, y = 10 * f;
        const COLORREF top = GetPixel(dc, x, y + 1 * f), bottom = GetPixel(dc, x, y + 6 * f);
        say("play %s %s top=%06x bottom=%06x", stretched ? "stretched" : "plain", kinds[k], (unsigned)top,
            (unsigned)bottom);
    }
    ReleaseDC(window, dc);
}

/* The same DIB with a height below zero on a page whose y points up (the
   metafile Paint hands an OLE 1 client): upright, twice its size. */
static void upward(HWND window)
{
    HDC dc = GetDC(window);
    RECT all = {0, 0, 600, 100};
    Info info;
    int drawn;
    FillRect(dc, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
    make_dib(24, 0, &info);
    SetMapMode(dc, MM_ANISOTROPIC);
    SetWindowExtEx(dc, 220, -30, 0);
    SetViewportExtEx(dc, 440, 60, 0);
    drawn = StretchDIBits(dc, 10, -10, 8, -8, 0, 0, 8, 8, pixels, (BITMAPINFO *)&info, DIB_RGB_COLORS, SRCCOPY);
    SetMapMode(dc, MM_TEXT);
    GdiFlush();
    say("upward %d top=%06x bottom=%06x", drawn != 0, (unsigned)GetPixel(dc, 28, 22), (unsigned)GetPixel(dc, 28, 32));
    ReleaseDC(window, dc);
}

static void run(HWND window, int depth)
{
    DEVMODEA mode;
    HDC screen, mf;
    HMETAFILE meta;
    static BYTE bits[65536];
    UINT size, at;
    memset(&mode, 0, sizeof mode);
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = 800, mode.dmPelsHeight = 600, mode.dmBitsPerPel = depth;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
    ChangeDisplaySettingsA(&mode, 0);
    rest(2000);
    screen = GetDC(0);
    say("depth %d", GetDeviceCaps(screen, BITSPIXEL) * GetDeviceCaps(screen, PLANES));
    mf = CreateMetaFileA(0);
    record(mf, screen);
    meta = CloseMetaFile(mf);
    size = GetMetaFileBitsEx(meta, sizeof bits, bits);
    for (at = 18; size && at + 6 <= size;)
    {
        const DWORD words = bits[at] | bits[at + 1] << 8 | bits[at + 2] << 16 | (DWORD)bits[at + 3] << 24;
        const WORD function = (WORD)(bits[at + 4] | bits[at + 5] << 8);
        {
            /* The first words of the parameters: the coordinates, the
               raster operation, and of a DIB its header. */
            char text[200];
            UINT k;
            text[0] = 0;
            for (k = 0; k < 26 && 6 + 2 * k + 1 < words * 2; ++k)
                wsprintfA(text + lstrlenA(text), " %04x", bits[at + 6 + 2 * k] | bits[at + 7 + 2 * k] << 8);
            say("record %04x %lu:%s", function, (unsigned long)words, text);
        }
        if (!function || words < 3)
            break;
        at += words * 2;
    }
    ReleaseDC(0, screen);
    play(window, meta, 0);
    play(window, meta, 1);
    upward(window);
    DeleteMetaFile(meta);
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    HWND window;
    CreateDirectoryA("C:\\MFBITS", 0);
    out = CreateFileA("C:\\MFBITS\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&c, 0, sizeof c);
    c.hInstance = GetModuleHandleA(0);
    c.lpfnWndProc = DefWindowProcA;
    c.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    c.lpszClassName = "MetafileBits";
    RegisterClassA(&c);
    window = CreateWindowExA(WS_EX_TOPMOST, "MetafileBits", "", WS_POPUP | WS_VISIBLE, 0, 0, 600, 100, 0, 0,
                             c.hInstance, 0);
    rest(500);
    run(window, 16);
    run(window, 32);
    DestroyWindow(window);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
