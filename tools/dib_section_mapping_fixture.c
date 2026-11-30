/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * A DIB section on a file mapping (tools/test_dib_section_mapping_host.py).
 *
 * DirectShow's video renderer makes its samples this way: a mapping of the
 * paging file and CreateDIBSection with its handle. The program creates
 * mappings, maps a view of its own, writes into it and creates DIB sections
 * on the mapping at several offsets, then compares what GDI sees with what
 * the view holds, in both directions:
 *
 *   NAME=bitmap,bits-view,keeps,gdi-sees,view-sees,section,offset,error
 *
 *   bitmap     1 when CreateDIBSection answered a bitmap
 *   bits-view  where the bits lie: the bits pointer minus the program's own
 *              view of the offset (0: the same address)
 *   keeps      1 when the bits show what the view held before (no clearing)
 *   gdi-sees   1 when GetPixel reads the colour written into the view
 *   view-sees  1 when the view reads the colour PatBlt drew into the bitmap
 *   section    1 when GetObject's dshSection is the mapping's handle
 *              (Windows 98: 0, dshSection is 0)
 *   offset     GetObject's dsOffset (Windows 98: 0)
 *   error      GetLastError after CreateDIBSection
 *
 * Then an offset that is not a multiple of four, a handle that is no
 * mapping, and a mapping too small for the bits:
 *
 *   odd=bitmap,error  bad=bitmap,error  small=bitmap,error
 *
 * Every line goes into C:\DIBMAP\RESULT.TXT and to COM1, the last
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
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

struct Info
{
    BITMAPINFOHEADER header;
    DWORD masks[3];
};

static void header(struct Info *info, int width, int height)
{
    ZeroMemory(info, sizeof *info);
    info->header.biSize = sizeof info->header;
    info->header.biWidth = width;
    info->header.biHeight = height;
    info->header.biPlanes = 1;
    info->header.biBitCount = 32;
    info->header.biCompression = BI_RGB;
}

/* A 64 x 16 DIB of 32 bits at `offset` into a mapping of `size` bytes. */
static void probe(const char *name, DWORD size, DWORD offset)
{
    char text[200];
    struct Info info;
    HANDLE mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, size, 0);
    unsigned char *view = mapping ? MapViewOfFile(mapping, FILE_MAP_WRITE, 0, 0, 0) : 0;
    DWORD *pixels = view ? (DWORD *)(view + offset) : 0;
    void *bits = 0;
    HBITMAP bitmap = 0;
    DWORD error = 0;
    int keeps = 0, gdi_sees = 0, view_sees = 0, has_section = 0;
    long where = -1;
    DIBSECTION section;
    ZeroMemory(&section, sizeof section);
    if (!pixels)
    {
        wsprintfA(text, "%s=no mapping", name);
        line(text);
        return;
    }
    /* The bottom-up DIB's first row in memory is its last on screen. */
    pixels[0] = 0x00123456;
    header(&info, 64, 16);
    SetLastError(0);
    bitmap = CreateDIBSection(0, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, mapping, offset);
    error = GetLastError();
    if (bitmap)
    {
        HDC dc = CreateCompatibleDC(0);
        HGDIOBJ old = SelectObject(dc, bitmap);
        HBRUSH brush;
        where = (long)((unsigned char *)bits - (unsigned char *)pixels);
        keeps = bits && ((DWORD *)bits)[0] == 0x00123456;
        pixels[64 * 15 + 3] = 0x000000ff; /* row 0 on screen, x 3: blue */
        GdiFlush();
        gdi_sees = GetPixel(dc, 3, 0) == RGB(0, 0, 0xff);
        brush = CreateSolidBrush(RGB(0, 0xff, 0));
        SelectObject(dc, brush);
        PatBlt(dc, 10, 15, 1, 1, PATCOPY); /* row 15 on screen: the first in memory */
        GdiFlush();
        view_sees = (pixels[10] & 0xffffff) == 0x0000ff00;
        SelectObject(dc, old);
        DeleteObject(brush);
        DeleteDC(dc);
        if (GetObjectA(bitmap, sizeof section, &section) == sizeof section)
            has_section = section.dshSection == mapping;
        DeleteObject(bitmap);
    }
    wsprintfA(text, "%s=%d,%ld,%d,%d,%d,%d,%lu,%lu", name, bitmap ? 1 : 0, where, keeps, gdi_sees, view_sees,
              has_section, section.dsOffset, error);
    line(text);
    UnmapViewOfFile(view);
    CloseHandle(mapping);
}

static void refused(const char *name, HANDLE mapping, DWORD offset)
{
    char text[100];
    struct Info info;
    void *bits = 0;
    HBITMAP bitmap;
    header(&info, 64, 16);
    SetLastError(0);
    bitmap = CreateDIBSection(0, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, mapping, offset);
    wsprintfA(text, "%s=%d,%lu", name, bitmap ? 1 : 0, GetLastError());
    line(text);
    if (bitmap)
        DeleteObject(bitmap);
}

void mainCRTStartup(void)
{
    HANDLE mapping;
    CreateDirectoryA("C:\\DIBMAP", 0);
    out = CreateFileA("C:\\DIBMAP\\RESULT.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    probe("zero", 4096, 0);
    probe("eight", 8192, 8);
    probe("page", 16384, 4096);
    probe("high", 0x30000, 0x10010);
    mapping = CreateFileMappingA(INVALID_HANDLE_VALUE, 0, PAGE_READWRITE, 0, 8192, 0);
    refused("odd", mapping, 2);
    refused("small", mapping, 8000);
    CloseHandle(mapping);
    refused("bad", (HANDLE)0x1234, 0);
    line("MEASURE_DONE");
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    ExitProcess(0);
}
