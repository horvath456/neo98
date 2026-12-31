/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * CreateCompatibleBitmap for a memory DC on a 256-colour display
 * (tools/test_compatible_memory_dc_host.py). COMCTL32 makes the strips of
 * its toolbars this way and fills them with StretchDIBits.
 *
 *   mode=DISP_CHANGE result  depth=bits per pixel of the display
 *   mono=bits per pixel of a bitmap for a new memory DC
 *   color=bits per pixel of a bitmap for a memory DC with a color bitmap
 *   dib=rows StretchDIBits answered,pixel 0,pixel 1
 *   mask=pixels 0 and 1 of a monochrome copy with a red background, made from
 *        a copy of that bitmap by CreateBitmapIndirect
 */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[200];
    lstrcpyA(row, text);
    lstrcatA(row, "\r\n");
    WriteFile(out, row, lstrlenA(row), &n, 0);
}

static int bits(HBITMAP bitmap)
{
    BITMAP b;
    ZeroMemory(&b, sizeof b);
    GetObjectA(bitmap, sizeof b, &b);
    return b.bmBitsPixel;
}

void mainCRTStartup(void)
{
    char text[100];
    DEVMODEA mode;
    HDC screen, first, second;
    HBITMAP color, strip, copy, mask;
    BITMAP shape;
    struct { BITMAPINFOHEADER header; RGBQUAD colors[16]; } info;
    static const DWORD row[1] = {0x00000021}; /* indexes 2 and 1 */
    int rows;
    CreateDirectoryA("C:\\COMPATDC", 0);
    out = CreateFileA("C:\\COMPATDC\\RESULT.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    ZeroMemory(&mode, sizeof mode);
    mode.dmSize = sizeof mode;
    mode.dmPelsWidth = 640;
    mode.dmPelsHeight = 480;
    mode.dmBitsPerPel = 8;
    mode.dmFields = DM_PELSWIDTH | DM_PELSHEIGHT | DM_BITSPERPEL;
    wsprintfA(text, "mode=%ld", ChangeDisplaySettingsA(&mode, 0));
    line(text);
    screen = GetDC(0);
    wsprintfA(text, "depth=%d", GetDeviceCaps(screen, BITSPIXEL));
    line(text);
    first = CreateCompatibleDC(screen);
    second = CreateCompatibleDC(screen);
    wsprintfA(text, "mono=%d", bits(CreateCompatibleBitmap(first, 8, 1)));
    line(text);
    color = CreateCompatibleBitmap(screen, 8, 1);
    SelectObject(first, color);
    strip = CreateCompatibleBitmap(first, 8, 1);
    wsprintfA(text, "color=%d", bits(strip));
    line(text);
    SelectObject(second, strip);
    ZeroMemory(&info, sizeof info);
    info.header.biSize = sizeof info.header;
    info.header.biWidth = 2;
    info.header.biHeight = 1;
    info.header.biPlanes = 1;
    info.header.biBitCount = 4;
    info.colors[1].rgbBlue = 255;
    info.colors[2].rgbRed = 255;
    rows = StretchDIBits(second, 0, 0, 2, 1, 0, 0, 2, 1, row, (BITMAPINFO *)&info, DIB_RGB_COLORS, SRCCOPY);
    wsprintfA(text, "dib=%d,%06lx,%06lx", rows, GetPixel(second, 0, 0), GetPixel(second, 1, 0));
    line(text);
    GetObjectA(strip, sizeof shape, &shape);
    shape.bmBits = 0;
    copy = CreateBitmapIndirect(&shape);
    mask = CreateBitmap(8, 1, 1, 1, 0);
    SelectObject(first, copy);
    BitBlt(first, 0, 0, 8, 1, second, 0, 0, SRCCOPY);
    SetBkColor(first, RGB(255, 0, 0));
    SelectObject(second, mask);
    BitBlt(second, 0, 0, 8, 1, first, 0, 0, SRCCOPY);
    wsprintfA(text, "mask=%06lx,%06lx", GetPixel(second, 0, 0), GetPixel(second, 1, 0));
    line(text);
    ChangeDisplaySettingsA(0, 0);
    CloseHandle(out);
    ExitProcess(0);
}
