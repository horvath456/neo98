/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * Three things Ultimate Paint 2.88 (Borland C++Builder) and QuickTime 6.5 rely
 * on (tools/test_borland_quicktime_host.py). C:\BORQT.TXT gets name=value
 * lines (hexadecimal).
 */
#include <windows.h>

static HANDLE out = INVALID_HANDLE_VALUE;

static void put(const char *name, DWORD value)
{
    char line[120];
    DWORD n;
    wsprintfA(line, "%s=%lx\r\n", name, value);
    WriteFile(out, line, lstrlenA(line), &n, 0);
}

/* The exception handler of Borland's C++ library has no frame of its own: it
 * reads its arguments through the EBP of the function in KERNEL32 that calls
 * it, at EBP+8 to EBP+10h. This one keeps both ways to them. */
DWORD through_ebp[3], through_esp[3];
extern int borland_handler(void);
__asm__(".text\n.globl _borland_handler\n_borland_handler:\n"
        "movl 8(%ebp), %eax\n movl %eax, _through_ebp\n"
        "movl 12(%ebp), %eax\n movl %eax, _through_ebp+4\n"
        "movl 16(%ebp), %eax\n movl %eax, _through_ebp+8\n"
        "movl 4(%esp), %eax\n movl %eax, _through_esp\n"
        "movl 8(%esp), %eax\n movl %eax, _through_esp+4\n"
        "movl 12(%esp), %eax\n movl %eax, _through_esp+8\n"
        "xorl %eax, %eax\n ret\n"); /* ExceptionContinueExecution */

static void handler(void)
{
    DWORD frame[2];
    DWORD before, after;
    __asm__ volatile("movl %%fs:0, %0" : "=r"(before));
    frame[0] = before;
    frame[1] = (DWORD)borland_handler;
    __asm__ volatile("movl %0, %%fs:0" : : "r"(frame) : "memory");
    __asm__ volatile("movl %%ebp, %0" : "=r"(before));
    RaiseException(0xe1230001, 0, 0, 0);
    __asm__ volatile("movl %%ebp, %0" : "=r"(after));
    __asm__ volatile("movl %0, %%fs:0" : : "r"(frame[0]) : "memory");
    put("handler.record", through_ebp[0] == through_esp[0] && *(DWORD *)through_esp[0] == 0xe1230001);
    put("handler.frame", through_ebp[1] == through_esp[1] && through_esp[1] == (DWORD)frame);
    put("handler.context", through_ebp[2] == through_esp[2] && through_esp[2] != 0);
    put("handler.ebp_back", before == after);
}

static HWND found_list;
static BOOL CALLBACK find_list(HWND window, LPARAM unused)
{
    char name[32];
    (void)unused;
    if (GetClassNameA(window, name, sizeof name) && !lstrcmpiA(name, "ComboLBox") && IsWindowVisible(window))
        found_list = window;
    return TRUE;
}

/* The lines the open list of the box has room for. */
static DWORD dropped_lines(HWND box)
{
    RECT r = {0, 0, 0, 0};
    found_list = 0;
    SendMessageA(box, CB_SHOWDROPDOWN, TRUE, 0);
    EnumWindows(find_list, 0);
    if (found_list)
        GetClientRect(found_list, &r);
    SendMessageA(box, CB_SHOWDROPDOWN, FALSE, 0);
    return r.bottom / SendMessageA(box, CB_GETITEMHEIGHT, 0, 0);
}

/* The settings of QuickTime 6.5 make their box 20 pixels high, put the lines
 * in and give it a height of 300 then. */
static void combo(HINSTANCE instance)
{
    HWND frame = CreateWindowExA(0, "STATIC", "", WS_POPUP | WS_VISIBLE, 20, 20, 300, 60, 0, 0, instance, 0);
    HWND box = CreateWindowExA(0, "COMBOBOX", "", WS_CHILD | WS_VISIBLE | WS_VSCROLL | CBS_DROPDOWNLIST, 10, 10, 200,
                               20, frame, (HMENU)1, instance, 0);
    RECT small, high;
    char line[16];
    for (int i = 0; i < 14; ++i)
    {
        wsprintfA(line, "Line %d", i);
        SendMessageA(box, CB_ADDSTRING, 0, (LPARAM)line);
    }
    GetWindowRect(box, &small);
    SetWindowPos(box, 0, 0, 0, 200, 300, SWP_NOMOVE | SWP_NOZORDER);
    GetWindowRect(box, &high);
    put("combo.field_stays", small.bottom - small.top == high.bottom - high.top);
    put("combo.lines", dropped_lines(box));
    SetWindowPos(box, 0, 0, 0, 180, high.bottom - high.top, SWP_NOMOVE | SWP_NOZORDER);
    put("combo.lines_after_width", dropped_lines(box));
    DestroyWindow(frame);
}

/* A box of thin lines at 4 and 27 of 32, as the check boxes of QuickTime 6.5,
 * made half as large: four sides, and nothing inside or outside. */
static unsigned char picture[40 + 8 + 128 + 128];
static DWORD box_lines(HICON icon)
{
    ICONINFO info;
    DWORD seen = 0;
    HDC dc = CreateCompatibleDC(0);
    static const int points[][2] = {{8, 2}, {2, 8}, {13, 8}, {8, 13}, {13, 13}, {8, 8}, {0, 0}, {15, 15}};
    if (!icon || !GetIconInfo(icon, &info))
        return 0xffff;
    SelectObject(dc, info.hbmMask);
    for (int i = 0; i < 8; ++i)
        if (!GetPixel(dc, points[i][0], points[i][1]))
            seen |= 1 << i;
    DeleteDC(dc);
    DeleteObject(info.hbmMask);
    if (info.hbmColor)
        DeleteObject(info.hbmColor);
    return seen;
}

static void icon(void)
{
    BITMAPINFOHEADER *head = (BITMAPINFOHEADER *)picture;
    unsigned char *mask = picture + 40 + 8 + 128;
    head->biSize = 40;
    head->biWidth = 32;
    head->biHeight = 64;
    head->biPlanes = 1;
    head->biBitCount = 1;
    picture[44] = picture[45] = picture[46] = 255;
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x)
        {
            const int inside = x >= 4 && x <= 27 && y >= 4 && y <= 27;
            const int side = inside && (x == 4 || x == 27 || y == 4 || y == 27);
            if (!side)
                mask[y * 4 + x / 8] |= 128 >> (x & 7);
        }
    HICON whole = CreateIconFromResourceEx(picture, sizeof picture, TRUE, 0x30000, 32, 32, 0);
    put("icon.copied", box_lines(CopyImage(whole, IMAGE_ICON, 16, 16, 0)));
    put("icon.made_small", box_lines(CreateIconFromResourceEx(picture, sizeof picture, TRUE, 0x30000, 16, 16, 0)));
}

void mainCRTStartup(void)
{
    out = CreateFileA("C:\\BORQT.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    handler();
    combo(GetModuleHandleA(0));
    icon();
    put("done", 1);
    CloseHandle(out);
    ExitProcess(0);
}
