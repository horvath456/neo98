/* SPDX-License-Identifier: GPL-2.0-or-later */
/* DrawMenuBarTemp with the fonts of the High Contrast schemes
   (tools/test_menu_temp_host.py).

   MENUTMP.EXE draws the bar "Normal", "Disabled" (greyed) and "Selected"
   (hilited), as the preview of the Appearance page has it, with
   DrawMenuBarTemp into a DIB section of 32 bits filled with magenta, for
   the menu fonts of High Contrast White (MS Sans Serif of 11 pixels, bold),
   High Contrast Black (the same, not bold) and the extra large schemes
   (Arial of 30 pixels), in strips of several sizes. Each picture goes to
   C:\MENUTMP\NAME.BMP. Lines, to C:\MENUTMP\OUT.TXT and to COM1:

     metrics FONT: height=H ascent=A ave=W max=M overhang=O extent=Normal:X,Disabled:Y,Selected:Z widths=...
     temp NAME FONT WxH answer=A filled=ROWS

   FILLED is how many rows from the top the menu colour reaches at the right
   end of the strip. The same program measures the real Windows under
   QEMU. */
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

typedef int(WINAPI *TempProc)(HWND, HDC, LPRECT, HMENU, HFONT);

static void save(const char *name, const DWORD *bits, int width, int height)
{
    BITMAPFILEHEADER file;
    BITMAPINFOHEADER info;
    char path[64];
    DWORD n;
    HANDLE f;
    wsprintfA(path, "C:\\MENUTMP\\%s.BMP", name);
    f = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (f == INVALID_HANDLE_VALUE)
        return;
    memset(&info, 0, sizeof info);
    info.biSize = sizeof info, info.biWidth = width, info.biHeight = -height, info.biPlanes = 1, info.biBitCount = 32;
    memset(&file, 0, sizeof file);
    file.bfType = 0x4d42, file.bfOffBits = sizeof file + sizeof info;
    file.bfSize = file.bfOffBits + width * height * 4;
    WriteFile(f, &file, sizeof file, &n, 0);
    WriteFile(f, &info, sizeof info, &n, 0);
    WriteFile(f, bits, width * height * 4, &n, 0);
    CloseHandle(f);
}

void mainCRTStartup(void)
{
    static const struct
    {
        const char *name, *face;
        int height, weight;
    } fonts[] = {{"white", "MS Sans Serif", -11, 700}, {"black", "MS Sans Serif", -11, 400}, {"xl", "Arial", -30, 400}};
    static const int strips[][2] = {{320, 18}, {320, 19}, {280, 33}, {300, 33}, {320, 33}, {340, 33},
                                    {300, 38}, {320, 38}, {340, 38}};
    TempProc draw = (TempProc)GetProcAddress(GetModuleHandleA("USER32.DLL"), "DrawMenuBarTemp");
    WNDCLASSA c;
    HWND owner;
    HMENU bar;
    int f, s;
    CreateDirectoryA("C:\\MENUTMP", 0);
    out = CreateFileA("C:\\MENUTMP\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&c, 0, sizeof c);
    c.hInstance = GetModuleHandleA(0);
    c.lpfnWndProc = DefWindowProcA;
    c.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    c.lpszClassName = "MenuTemp";
    RegisterClassA(&c);
    bar = CreateMenu();
    AppendMenuA(bar, MF_STRING, 1, "Normal");
    AppendMenuA(bar, MF_STRING | MF_GRAYED, 2, "Disabled");
    AppendMenuA(bar, MF_STRING, 3, "Selected");
    owner = CreateWindowExA(0, "MenuTemp", "Menu", WS_OVERLAPPEDWINDOW, 0, 0, 400, 300, 0, bar, c.hInstance, 0);
    HiliteMenuItem(owner, bar, 2, MF_BYPOSITION | MF_HILITE);
    for (f = 0; f < 3; ++f)
    {
        HDC screen = GetDC(0);
        HFONT font = CreateFontA(fonts[f].height, 0, 0, 0, fonts[f].weight, 0, 0, 0, ANSI_CHARSET, 0, 0, 0, 0,
                                 fonts[f].face);
        HDC memory = CreateCompatibleDC(screen);
        HGDIOBJ old = SelectObject(memory, font);
        TEXTMETRICA tm;
        SIZE a, b, d;
        int widths[6], i;
        char text[200];
        GetTextMetricsA(memory, &tm);
        GetTextExtentPoint32A(memory, "Normal", 6, &a);
        GetTextExtentPoint32A(memory, "Disabled", 8, &b);
        GetTextExtentPoint32A(memory, "Selected", 8, &d);
        text[0] = 0;
        for (i = 0; i < 6; ++i)
        {
            GetCharWidth32A(memory, "Normal"[i], "Normal"[i], &widths[i]);
            wsprintfA(text + lstrlenA(text), "%s%d", i ? "," : "", widths[i]);
        }
        say("metrics %s: height=%d ascent=%d ave=%d max=%d overhang=%d extent=Normal:%d,Disabled:%d,Selected:%d "
            "widths=%s",
            fonts[f].name, tm.tmHeight, tm.tmAscent, tm.tmAveCharWidth, tm.tmMaxCharWidth, tm.tmOverhang, a.cx, b.cx,
            d.cx, text);
        SelectObject(memory, old);
        for (s = 0; s < (int)(sizeof strips / sizeof strips[0]); ++s)
        {
            const int width = strips[s][0], height = strips[s][1], room = 200;
            BITMAPINFOHEADER info;
            DWORD *bits = 0;
            HBITMAP bitmap;
            RECT r = {0, 0, width, height};
            int answer = 0, filled = 0, y;
            char name[32];
            if ((f < 2) != (height < 30))
                continue;
            memset(&info, 0, sizeof info);
            info.biSize = sizeof info, info.biWidth = width, info.biHeight = -room, info.biPlanes = 1;
            info.biBitCount = 32;
            bitmap = CreateDIBSection(screen, (BITMAPINFO *)&info, DIB_RGB_COLORS, (void **)&bits, 0, 0);
            if (!bitmap || !bits || !draw)
            {
                say("temp %s missing", fonts[f].name);
                continue;
            }
            old = SelectObject(memory, bitmap);
            for (y = 0; y < width * room; ++y)
                bits[y] = 0xff00ff;
            answer = draw(owner, memory, &r, bar, font);
            GdiFlush();
            {
                const DWORD menu = GetSysColor(COLOR_MENU);
                const DWORD want = (GetRValue(menu) << 16) | (GetGValue(menu) << 8) | GetBValue(menu);
                for (y = 0; y < room; ++y)
                    if ((bits[y * width + width - 1] & 0xffffff) == want)
                        filled = y + 1;
            }
            wsprintfA(name, "%s%dx%d", fonts[f].name, width, height);
            save(name, bits, width, filled > height ? filled : height);
            say("temp %s %s %dx%d answer=%d filled=%d", name, fonts[f].name, width, height, answer, filled);
            SelectObject(memory, old);
            DeleteObject(bitmap);
        }
        DeleteDC(memory);
        DeleteObject(font);
        ReleaseDC(0, screen);
    }
    DestroyWindow(owner);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
