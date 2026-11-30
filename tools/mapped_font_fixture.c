/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Fonts in a DC of MM_ANISOTROPIC, as MFC's print preview uses them
   (tools/test_mapped_font_host.py).

   MAPFONT.EXE sets a DC of a window to MM_ANISOTROPIC with the window extent
   of a printer (300 dots per inch) and viewport extents of several zooms,
   creates Times New Roman and Arial with heights in those logical units
   (-42, 10 points at 300 dots per inch, and -50 and -83) and writes what
   GetTextMetrics answers (logical units), the extent of a word, and the
   height of the font the DC really drew with, read in MM_TEXT. Lines, to
   C:\MAPFONT\OUT.TXT and to COM1:

     font FACE HEIGHT window=WX,WY viewport=VX,VY: tm=H,A,D,IL,EL,AVE extent=CX,CY device=H,A,D,IL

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

void mainCRTStartup(void)
{
    static const char *const faces[] = {"Times New Roman", "Arial"};
    static const int heights[] = {-42, -50, -83, 42};
    static const int views[][4] = {{300, 300, 96, 96},   {300, 300, 48, 48},   {300, 300, 64, 64},
                                   {300, 300, 72, 72},   {300, 300, 120, 120}, {2550, 3300, 397, 513},
                                   {2550, 3300, 529, 684}, {2550, 3300, 816, 1056}};
    WNDCLASSA c;
    HWND window;
    int f, h, v;
    CreateDirectoryA("C:\\MAPFONT", 0);
    out = CreateFileA("C:\\MAPFONT\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&c, 0, sizeof c);
    c.hInstance = GetModuleHandleA(0);
    c.lpfnWndProc = DefWindowProcA;
    c.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    c.lpszClassName = "MappedFont";
    RegisterClassA(&c);
    window = CreateWindowExA(0, "MappedFont", "", WS_POPUP | WS_VISIBLE, 0, 0, 400, 300, 0, 0, c.hInstance, 0);
    for (f = 0; f < 2; ++f)
        for (h = 0; h < 4; ++h)
            for (v = 0; v < (int)(sizeof views / sizeof views[0]); ++v)
            {
                HDC dc = GetDC(window);
                LOGFONTA lf;
                HFONT font, old;
                TEXTMETRICA tm, device;
                SIZE extent;
                memset(&lf, 0, sizeof lf);
                lf.lfHeight = heights[h];
                lf.lfWeight = FW_NORMAL;
                lstrcpyA(lf.lfFaceName, faces[f]);
                SetMapMode(dc, MM_ANISOTROPIC);
                SetWindowExtEx(dc, views[v][0], views[v][1], 0);
                SetViewportExtEx(dc, views[v][2], views[v][3], 0);
                font = CreateFontIndirectA(&lf);
                old = SelectObject(dc, font);
                GetTextMetricsA(dc, &tm);
                GetTextExtentPoint32A(dc, "Typography", 10, &extent);
                SetMapMode(dc, MM_TEXT);
                GetTextMetricsA(dc, &device);
                SelectObject(dc, old);
                DeleteObject(font);
                ReleaseDC(window, dc);
                say("font %s %d window=%d,%d viewport=%d,%d: tm=%d,%d,%d,%d,%d,%d extent=%d,%d device=%d,%d,%d,%d",
                    faces[f], heights[h], views[v][0], views[v][1], views[v][2], views[v][3], tm.tmHeight, tm.tmAscent,
                    tm.tmDescent, tm.tmInternalLeading, tm.tmExternalLeading, tm.tmAveCharWidth, extent.cx, extent.cy,
                    device.tmHeight, device.tmAscent, device.tmDescent, device.tmInternalLeading);
            }
    DestroyWindow(window);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
