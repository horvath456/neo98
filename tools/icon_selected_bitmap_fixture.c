// SPDX-License-Identifier: GPL-2.0-or-later
// CreateIconIndirect with bitmaps that are still selected in memory DCs, as
// INTERNAT.EXE makes its indicator. Answers in C:\SELICON\RESULT.TXT
// (tools/test_icon_selected_bitmap_host.py).
#include <windows.h>
static HANDLE out;
static void line(const char *format, unsigned a, unsigned b)
{
    char text[80];
    DWORD done;
    WriteFile(out, text, wsprintfA(text, format, a, b), &done, 0);
}
void mainCRTStartup(void)
{
    HDC screen = GetDC(0), color_dc = CreateCompatibleDC(screen), mask_dc = CreateCompatibleDC(screen), target = CreateCompatibleDC(screen);
    HBITMAP color = CreateCompatibleBitmap(screen, 16, 16), mask = CreateBitmap(16, 16, 1, 1, 0), picture = CreateCompatibleBitmap(screen, 16, 16);
    RECT all = {0, 0, 16, 16}, half = {8, 0, 16, 16};
    HBRUSH blue = CreateSolidBrush(RGB(0, 0, 255)), green = CreateSolidBrush(RGB(0, 255, 0));
    ICONINFO info = {TRUE, 0, 0, 0, 0};
    HICON icon;
    CreateDirectoryA("C:\\SELICON", 0);
    out = CreateFileA("C:\\SELICON\\RESULT.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    SelectObject(color_dc, color);
    SelectObject(mask_dc, mask);
    FillRect(color_dc, &all, blue);
    FillRect(color_dc, &half, (HBRUSH)GetStockObject(BLACK_BRUSH));
    PatBlt(mask_dc, 0, 0, 16, 16, BLACKNESS);     // the left half is the picture,
    PatBlt(mask_dc, 8, 0, 8, 16, WHITENESS);      // the right one shows what is below
    info.hbmMask = mask;
    info.hbmColor = color;
    icon = CreateIconIndirect(&info);
    SelectObject(target, picture);
    FillRect(target, &all, green);
    line("made=%u\r\nstill=%u\r\n", icon != 0, GetCurrentObject(mask_dc, OBJ_BITMAP) == mask);
    DrawIconEx(target, 0, 0, icon, 16, 16, 0, 0, DI_NORMAL);
    line("pixels=%06x,%06x\r\n", GetPixel(target, 2, 2), GetPixel(target, 12, 2));
    CloseHandle(out);
    ExitProcess(0);
}
