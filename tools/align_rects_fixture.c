/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * USER32's AlignRects with one to four rectangles (tools/test_align_rects_host.py):
 * sixteen arrangements of monitors side by side, with gaps, overlapping,
 * far apart and on top of each other, each with the flags 0, 1, 2, 4, 8, 16
 * and 80000000h and the primary index 0; a few with other primary indexes
 * (1, 2, 5) and one with no rectangle. One line each: the answer, the last
 * error and the rectangles afterwards.
 *
 * C:\ALIGN.TXT and COM1 get the lines, the last on COM1 "MEASURE_DONE":
 * the same program measures the real Windows under QEMU.
 */
#include <windows.h>

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE;
static void line(const char *text)
{
    DWORD n;
    char row[600];
    lstrcpynA(row, text, sizeof row - 2);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}

typedef BOOL(WINAPI *Align)(RECT *, DWORD, DWORD, DWORD);
static Align align;

static void ask(const char *name, int count, const int *edges, DWORD primary, DWORD flags)
{
    RECT r[8];
    char text[600];
    int i, n;
    BOOL answer;
    for (i = 0; i < count; ++i)
        SetRect(&r[i], edges[4 * i], edges[4 * i + 1], edges[4 * i + 2], edges[4 * i + 3]);
    SetLastError(0);
    answer = align(r, count, primary, flags);
    n = wsprintfA(text, "ar.%s p%d f%d=%d,%d:", name, (int)primary, (int)flags, answer, (int)GetLastError());
    for (i = 0; i < count; ++i)
        n += wsprintfA(text + n, " %d,%d,%d,%d", (int)r[i].left, (int)r[i].top, (int)r[i].right, (int)r[i].bottom);
    line(text);
}

void mainCRTStartup(void)
{
    static const int one[] = {0, 0, 640, 480}, side[] = {0, 0, 640, 480, 640, 0, 1280, 480},
                     gap[] = {0, 0, 640, 480, 700, 50, 1340, 530}, overlap[] = {100, 100, 740, 580, 600, 300, 1240, 780},
                     below[] = {0, 0, 640, 480, 0, 500, 640, 980},
                     three[] = {0, 0, 640, 480, 640, 0, 1280, 480, 1280, 0, 1920, 480},
                     left[] = {0, 0, 800, 600, -640, 0, 0, 480}, quarter[] = {0, 0, 640, 480, 320, 240, 960, 720},
                     four[] = {0, 0, 640, 480, 640, 0, 1440, 600, 1440, 0, 2464, 768, 0, 480, 640, 960},
                     off[] = {10, 20, 650, 500, 700, 40, 1340, 520}, distant[] = {0, 0, 640, 480, 1000, 1000, 1640, 1480},
                     mixed[] = {-100, -100, 540, 380, 560, -90, 1200, 390, 30, 400, 670, 880},
                     gap1[] = {0, 0, 640, 480, 641, 0, 1281, 480}, lap10[] = {0, 0, 640, 480, 630, 0, 1270, 480},
                     alike[] = {0, 0, 640, 480, 0, 0, 640, 480}, one5[] = {5, 7, 645, 487};
    static const DWORD flags[] = {0, 1, 2, 4, 8, 16, 0x80000000};
    int i;
    out = CreateFileA("C:\\ALIGN.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    align = (Align)GetProcAddress(GetModuleHandleA("USER32.DLL"), "AlignRects");
    if (align)
    {
        for (i = 0; i < 7; ++i)
        {
            DWORD f = flags[i];
            ask("one", 1, one, 0, f);
            ask("side", 2, side, 0, f);
            ask("gap", 2, gap, 0, f);
            ask("overlap", 2, overlap, 0, f);
            ask("below", 2, below, 0, f);
            ask("three", 3, three, 0, f);
            ask("left", 2, left, 0, f);
            ask("quarter", 2, quarter, 0, f);
            ask("four", 4, four, 0, f);
            ask("off", 2, off, 0, f);
            ask("far", 2, distant, 0, f);
            ask("mixed", 3, mixed, 0, f);
            ask("gap1", 2, gap1, 0, f);
            ask("lap10", 2, lap10, 0, f);
            ask("same", 2, alike, 0, f);
            ask("one5", 1, one5, 0, f);
        }
        ask("side", 2, side, 1, 0);
        ask("gap", 2, gap, 1, 0);
        ask("mixed", 3, mixed, 2, 0);
        ask("far", 2, distant, 1, 0);
        ask("left", 2, left, 1, 0);
        ask("zero", 0, one, 0, 0);
        ask("mixed", 3, mixed, 5, 0);
    }
    else
        line("ar none");
    line("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
