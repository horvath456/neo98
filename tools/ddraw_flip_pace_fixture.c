/* SPDX-License-Identifier: GPL-2.0-or-later
 * A flip chain flipped as fast as the program can, with DDFLIP_NOVSYNC, the
 * way Expendable flips without looking at the caps. Writes what it measured
 * to C:\FLIPPACE.TXT: the dwCaps2 of the driver, the frames, the
 * milliseconds they took, whether DirectDraw took DDFLIP_NOVSYNC, the
 * frequency DirectDraw names for the monitor, and the milliseconds of as
 * many vertical blanks (WaitForVerticalBlank). */
#define COBJMACROS
#include <windows.h>
#include <ddraw.h>

void *memset(void *destination, int value, size_t count)
{
    volatile BYTE *out = destination;
    for (size_t i = 0; i < count; ++i) out[i] = (BYTE)value;
    return destination;
}

enum { Frames = 120 };

void mainCRTStartup(void)
{
    WNDCLASSA c = {0};
    IDirectDraw *dd = NULL;
    IDirectDrawSurface *front = NULL;
    DDSURFACEDESC d = {0};
    DDCAPS caps = {0};
    char text[128];
    DWORD written = 0;
    c.lpfnWndProc = DefWindowProcA;
    c.lpszClassName = "FlipPace";
    RegisterClassA(&c);
    HWND w = CreateWindowExA(0, c.lpszClassName, "flip pace", WS_POPUP | WS_VISIBLE, 0, 0, 640, 480, NULL, NULL, NULL, NULL);
    if (!w || DirectDrawCreate(NULL, &dd, NULL)) ExitProcess(1);
    if (IDirectDraw_SetCooperativeLevel(dd, w, DDSCL_EXCLUSIVE | DDSCL_FULLSCREEN)) ExitProcess(2);
    if (IDirectDraw_SetDisplayMode(dd, 640, 480, 16)) ExitProcess(3);
    caps.dwSize = sizeof caps;
    HRESULT answer = IDirectDraw_GetCaps(dd, &caps, NULL);
    /* DirectX 3, the one Windows 95 OSR2 installs, takes only its own DDCAPS
     * (316 bytes) or that of DirectX 1 (172) and answers DDERR_INVALIDPARAMS
     * for the larger one of a later SDK (docs/DIRECTX-VERSIONS.md). */
    if (answer == DDERR_INVALIDPARAMS)
    {
        caps.dwSize = sizeof(DDCAPS_DX3);
        answer = IDirectDraw_GetCaps(dd, &caps, NULL);
    }
    if (answer) ExitProcess(4);
    d.dwSize = sizeof d;
    d.dwFlags = DDSD_CAPS | DDSD_BACKBUFFERCOUNT;
    d.ddsCaps.dwCaps = DDSCAPS_PRIMARYSURFACE | DDSCAPS_FLIP | DDSCAPS_COMPLEX;
    d.dwBackBufferCount = 1;
    if (IDirectDraw_CreateSurface(dd, &d, &front, NULL)) ExitProcess(5);
    /* The first flip sets the phase; the time of the following ones counts.
     * DirectX 3, the one Windows 95 OSR2 installs, has no DDFLIP_NOVSYNC and
     * answers DDERR_INVALIDPARAMS for it; there the chain flips with
     * DDFLIP_WAIT alone, which waits for the retrace. */
    DWORD flags = DDFLIP_WAIT | DDFLIP_NOVSYNC;
    answer = IDirectDrawSurface_Flip(front, NULL, flags);
    if (answer == DDERR_INVALIDPARAMS)
    {
        flags = DDFLIP_WAIT;
        answer = IDirectDrawSurface_Flip(front, NULL, flags);
    }
    if (answer) ExitProcess(6);
    const DWORD start = GetTickCount();
    for (unsigned i = 0; i < Frames; ++i)
        if (IDirectDrawSurface_Flip(front, NULL, flags)) ExitProcess(7);
    const DWORD elapsed = GetTickCount() - start;
    DWORD hertz = 0, blanks = 0;
    if (IDirectDraw_GetMonitorFrequency(dd, &hertz)) hertz = 0;
    IDirectDraw_WaitForVerticalBlank(dd, DDWAITVB_BLOCKBEGIN, NULL);
    const DWORD first = GetTickCount();
    for (unsigned i = 0; i < Frames; ++i)
        if (IDirectDraw_WaitForVerticalBlank(dd, DDWAITVB_BLOCKEND, NULL) ||
            IDirectDraw_WaitForVerticalBlank(dd, DDWAITVB_BLOCKBEGIN, NULL)) ExitProcess(9);
    blanks = GetTickCount() - first;
    IDirectDrawSurface_Release(front);
    IDirectDraw_RestoreDisplayMode(dd);
    IDirectDraw_Release(dd);
    wsprintfA(text, "caps2=%08lx frames=%u ms=%lu novsync=%u hz=%lu blanks=%lu\r\n", caps.dwCaps2, (unsigned)Frames, elapsed,
              (unsigned)((flags & DDFLIP_NOVSYNC) != 0), hertz, blanks);
    HANDLE file = CreateFileA("C:\\FLIPPACE.TXT", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, 0, NULL);
    if (file == INVALID_HANDLE_VALUE) ExitProcess(8);
    WriteFile(file, text, lstrlenA(text), &written, NULL);
    CloseHandle(file);
    ExitProcess(0);
}
