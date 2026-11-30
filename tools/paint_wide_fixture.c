/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * Paint's line and shape tools with the widths 1 to 5, drawn as a hand
 * does (mouse_event), in Windows 98 SE under QEMU and in Neo98
 * (tools/test_paint_wide_host.py). Paint draws a line with a pen of the
 * width directly and the shapes' outlines the same way, so this is the
 * wide line of GDI where people meet it.
 *
 * The program starts Paint maximized, lists its child windows, chooses a
 * tool in the tool box and a width below it by their places in the box,
 * drags on the picture, and at the end reads the picture's pixels from the
 * screen into a DIB: C:\PAINTW.TXT (and COM1, when it opens) gets the child
 * windows and, per row, the runs of pixels that are not white.
 *
 * PAINTW.EXE takes no arguments; C:\PAINTW.INI may hold "dx dy" to move
 * the tool box's places for a calibration.
 */
#include <windows.h>
void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static char line[2048];
static int length;

static void add(const char *text)
{
    while (*text && length < (int)sizeof line - 3)
        line[length++] = *text++;
}
static void addf(const char *format, int value)
{
    char text[64];
    wsprintfA(text, format, value);
    add(text);
}
static void flush(void)
{
    DWORD n;
    add("\r\n");
    WriteFile(out, line, length, &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, line, length, &n, 0);
    length = 0;
}
static void wait(int milliseconds)
{
    MSG m;
    int i;
    for (i = 0; i < milliseconds / 50; ++i)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
            DispatchMessageA(&m);
        Sleep(50);
    }
}
static void mouse(int x, int y, DWORD buttons)
{
    const int w = GetSystemMetrics(SM_CXSCREEN), h = GetSystemMetrics(SM_CYSCREEN);
    mouse_event(MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE, (x * 65536 + w - 1) / w, (y * 65536 + h - 1) / h, 0, 0);
    wait(100);
    if (buttons)
    {
        mouse_event(buttons, 0, 0, 0, 0);
        wait(150);
    }
}
static void click(int x, int y)
{
    mouse(x, y, MOUSEEVENTF_LEFTDOWN);
    mouse(x, y, MOUSEEVENTF_LEFTUP);
    wait(200);
}
static void drag(int x0, int y0, int x1, int y1)
{
    mouse(x0, y0, MOUSEEVENTF_LEFTDOWN);
    mouse((x0 + x1) / 2, (y0 + y1) / 2, 0);
    mouse(x1, y1, 0);
    mouse(x1, y1, MOUSEEVENTF_LEFTUP);
    wait(200);
}

static HWND paint, children[64];
static RECT places[64];
static int count;
static BOOL CALLBACK child(HWND w, LPARAM l)
{
    char name[64];
    RECT r;
    if (count >= 64 || !IsWindowVisible(w))
        return TRUE;
    GetClassNameA(w, name, sizeof name);
    GetWindowRect(w, &r);
    children[count] = w;
    places[count] = r;
    length = 0;
    addf("child=%d ", count);
    add(name);
    addf(" %d", r.left);
    addf(",%d", r.top);
    addf(",%d", r.right);
    addf(",%d", r.bottom);
    addf(" id=%d", GetDlgCtrlID(w));
    flush();
    ++count;
    return TRUE;
}

/* The tool box: the narrow child at the left whose height is the largest
   of those; the picture: the largest child. */
static int toolbox = -1, picture = -1;

static void pixels(const char *name)
{
    RECT r;
    HDC screen, memory;
    HBITMAP bitmap;
    BITMAPINFO info;
    unsigned char *bits = 0;
    int width, height, x, y;
    POINT origin = {0, 0};
    HWND canvas = children[picture];
    GetClientRect(canvas, &r);
    ClientToScreen(canvas, &origin);
    width = r.right < 360 ? r.right : 360;
    height = r.bottom < 300 ? r.bottom : 300;
    ZeroMemory(&info, sizeof info);
    info.bmiHeader.biSize = sizeof info.bmiHeader;
    info.bmiHeader.biWidth = width;
    info.bmiHeader.biHeight = -height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    screen = GetDC(0);
    memory = CreateCompatibleDC(screen);
    bitmap = CreateDIBSection(screen, &info, DIB_RGB_COLORS, (void **)&bits, 0, 0);
    SelectObject(memory, bitmap);
    BitBlt(memory, 0, 0, width, height, screen, origin.x, origin.y, SRCCOPY);
    GdiFlush();
    length = 0;
    add(name);
    addf(" origin=%d", origin.x);
    addf(",%d", origin.y);
    addf(" size=%d", width);
    addf("x%d", height);
    flush();
    for (y = 0; y < height; ++y)
    {
        const DWORD *row = (const DWORD *)(bits + y * width * 4);
        length = 0;
        addf(" %d:", y);
        for (x = 0; x < width;)
        {
            int e = x;
            while (e < width && (row[e] & 0xffffff) == (row[x] & 0xffffff))
                ++e;
            if ((row[x] & 0xffffff) != 0xffffff)
            {
                addf(" %d", x);
                addf("-%d", e);
                addf("=%x", row[x] & 0xffffff);
            }
            x = e;
        }
        if (length > 6)
            flush();
        else
            length = 0;
    }
    DeleteDC(memory);
    DeleteObject(bitmap);
    ReleaseDC(0, screen);
}

void start(void)
{
    int i, k, dx = 0, dy = 0;
    char setting[64];
    DWORD n = 0;
    HANDLE f;
    POINT o;
    out = CreateFileA("C:\\PAINTW.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    f = CreateFileA("C:\\PAINTW.INI", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (f != INVALID_HANDLE_VALUE)
    {
        const char *p = setting;
        int *target = &dx, sign = 1;
        ReadFile(f, setting, sizeof setting - 1, &n, 0);
        setting[n] = 0;
        CloseHandle(f);
        for (; *p; ++p)
        {
            if (*p == '-')
                sign = -1;
            else if (*p >= '0' && *p <= '9')
                *target = *target * 10 + sign * (*p - '0');
            else if (*p == ' ' && target == &dx)
            {
                target = &dy;
                sign = 1;
            }
        }
    }
    WinExec("C:\\Program Files\\Accessories\\MSPAINT.EXE", SW_SHOWMAXIMIZED);
    for (i = 0; i < 300 && !(paint = FindWindowA("MSPaintApp", 0)); ++i)
        wait(100);
    length = 0;
    addf("paint=%d", paint != 0);
    flush();
    if (!paint)
        goto done;
    wait(4000);
    SetForegroundWindow(paint);
    wait(500);
    EnumChildWindows(paint, child, 0);
    for (i = 0; i < count; ++i)
    {
        const int w = places[i].right - places[i].left, h = places[i].bottom - places[i].top;
        if (w > 30 && w < 80 && h > 200 && GetParent(children[i]) != paint &&
            (toolbox < 0 || h > places[toolbox].bottom - places[toolbox].top))
            toolbox = i;
        if (picture < 0 || w * h > (places[picture].right - places[picture].left) *
                                       (places[picture].bottom - places[picture].top))
            if (w > 150 && h > 150)
                picture = i;
    }
    length = 0;
    addf("toolbox=%d", toolbox);
    addf(" picture=%d", picture);
    flush();
    if (toolbox < 0 || picture < 0)
        goto done;
    /* The picture: the largest child holds the canvas window itself as
       its first child, where there is one. */
    {
        HWND inner = GetWindow(children[picture], GW_CHILD);
        int best = -1;
        for (i = 0; i < count; ++i)
            if (GetParent(children[i]) == children[picture])
            {
                const int w = places[i].right - places[i].left, h = places[i].bottom - places[i].top;
                if (w > 100 && h > 100 && (best < 0 || w * h > (places[best].right - places[best].left) *
                                                                  (places[best].bottom - places[best].top)))
                    best = i;
            }
        if (best >= 0)
            picture = best;
        (void)inner;
        length = 0;
        addf("canvas=%d", picture);
        flush();
    }
    /* The tools: the ToolChild windows in two columns, row by row (Line the
       eleventh, Rectangle the thirteenth, Ellipse the fifteenth, Rounded
       rectangle the sixteenth). The box of widths below them shows five
       lines, 1 to 5, 12 pixels apart from 11 below the last tool. */
    {
        int tool[16], tools = 0, bottom = 0;
        const int px = places[picture].left + 3 + dx, py = places[picture].top + 3 + dy;
        for (i = 0; i < count && tools < 16; ++i)
        {
            char name[32];
            GetClassNameA(children[i], name, sizeof name);
            if (!lstrcmpA(name, "ToolChild"))
            {
                tool[tools++] = i;
                if (places[i].bottom > bottom)
                    bottom = places[i].bottom;
            }
        }
        length = 0;
        addf("tools=%d", tools);
        addf(" bottom=%d", bottom);
        flush();
        if (tools < 16)
            goto done;
#define CENTER(i) (places[tool[i]].left + places[tool[i]].right) / 2, (places[tool[i]].top + places[tool[i]].bottom) / 2
        for (k = 0; k < 5; ++k)
        {
            const int y = py + 4 + k * 46;
            /* Line, the width k + 1. */
            click(CENTER(10));
            click((places[toolbox].left + places[toolbox].right) / 2, bottom + 11 + 12 * k);
            drag(px + 10, y + 4, px + 60, y + 4);
            drag(px + 10, y + 12, px + 60, y + 36);
            drag(px + 70, y + 4, px + 82, y + 38);
            drag(px + 90, y + 38, px + 125, y + 8);
            /* Rectangle, Ellipse, Rounded rectangle with the width of the
               line (the first fill style, the outline alone). */
            click(CENTER(12));
            drag(px + 135, y + 4, px + 170, y + 38);
            click(CENTER(14));
            drag(px + 180, y + 4, px + 225, y + 38);
            click(CENTER(15));
            drag(px + 235, y + 4, px + 300, y + 38);
        }
    }
    wait(1000);
    pixels("picture");
done:
    length = 0;
    add("done=1");
    flush();
    if (paint)
        PostMessageA(paint, WM_CLOSE, 0, 0);
    wait(1000);
    {
        HWND box = FindWindowA("#32770", 0);
        if (box)
        {
            /* "Save changes?": No. */
            PostMessageA(box, WM_COMMAND, IDNO, 0);
            wait(500);
        }
    }
    ExitProcess(0);
}
