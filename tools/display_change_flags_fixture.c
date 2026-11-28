/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Which flags ChangeDisplaySettingsA accepts (tools/test_display_change_flags_host.py).
   Each call names the current mode and carries CDS_TEST, so nothing changes;
   the answer is DISP_CHANGE_SUCCESSFUL (0) or DISP_CHANGE_BADFLAGS (-4).
   C:\CDSFLAGS.TXT (and COM1, when it opens) gets name=value lines; COM1 ends
   with MEASURE_DONE for the measurement in the real Windows. */
#include <windows.h>

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;

static void line(const char *text)
{
    DWORD n;
    WriteFile(out, text, lstrlenA(text), &n, 0);
    WriteFile(out, "\r\n", 2, &n, 0);
    if (com != INVALID_HANDLE_VALUE)
    {
        WriteFile(com, text, lstrlenA(text), &n, 0);
        WriteFile(com, "\r\n", 2, &n, 0);
    }
}

void mainCRTStartup(void)
{
    static const DWORD extra[] = {0, 1, 4, 8, 0x10, 0x20, 0x40, 0x08000000, 0x10000000, 0x20000000, 0x40000000,
                                  0x80000000};
    static DEVMODEA mode;
    char text[64];
    unsigned i;
    out = CreateFileA("C:\\CDSFLAGS.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    HDC screen = GetDC(0);
    mode.dmSize = sizeof mode;
    mode.dmFields = DM_BITSPERPEL | DM_PELSWIDTH | DM_PELSHEIGHT;
    mode.dmBitsPerPel = GetDeviceCaps(screen, BITSPIXEL) * GetDeviceCaps(screen, PLANES);
    mode.dmPelsWidth = GetDeviceCaps(screen, HORZRES);
    mode.dmPelsHeight = GetDeviceCaps(screen, VERTRES);
    ReleaseDC(0, screen);
    line("current=1");
    for (i = 0; i < sizeof extra / sizeof *extra; ++i)
    {
        wsprintfA(text, "test_%lx=%ld", extra[i], ChangeDisplaySettingsA(&mode, CDS_TEST | extra[i]));
        line(text);
    }
    line("done=1");
    if (com != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    ExitProcess(0);
}
