/* SPDX-License-Identifier: GPL-2.0-or-later */
/* grBufferSwap(2) shows a picture for two pictures of the monitor, 33 ms at
   60 Hz, counted from the swap before. A program that takes 25 ms for each of
   its pictures is in time and does not wait longer for that. The fastest of
   some rounds counts, for a busy computer. */
#define mainCRTStartup baseline_mainCRTStartup
#include "glide_fixture.c"
#undef mainCRTStartup
API U CreateFileA(const char *, U, U, void *, U, U, U);
API U WriteFile(U, const void *, U, U *, void *);
API U CloseHandle(U);
API U GetTickCount(void);
API int wsprintfA(char *, const char *, ...);
static U rounds(U interval, U work)
{
    U best = ~0u;
    for (U n = 0; n < 5; ++n)
    {
        grBufferSwap(interval);
        const U start = GetTickCount();
        for (U i = 0; i < 20; ++i)
        {
            const U begun = GetTickCount();
            while (GetTickCount() - begun < work) {}
            grBufferSwap(interval);
        }
        const U took = GetTickCount() - start;
        if (took < best) best = took;
    }
    return best;
}
void mainCRTStartup(void)
{
    U glide = LoadLibraryA("glide2x.dll"), done;
    if (!glide) fail(1);
    GLIDE_FUNCTIONS(RESOLVE)
    struct {U style; void *proc; int extra[2]; U instance, icon, cursor, brush; const char *menu, *name;} wc = {0};
    wc.proc = (void *)window_proc; wc.name = "PaceFixture"; RegisterClassA(&wc);
    const U hwnd = CreateWindowExA(0, "PaceFixture", "Glide pace", 0x90000000, 0, 0, 640, 480, 0, 0, 0, 0);
    grGlideInit(); grSstSelect(0);
    if (!grSstWinOpen(hwnd, 7, 0, 0, 0, 2, 1)) fail(4);
    char line[80];
    const U quick = rounds(2, 0), slow = rounds(2, 25), length = wsprintfA(line, "quick %u slow %u\r\n", quick, slow);
    const U report = CreateFileA("C:\\PACE.TXT", 0x40000000, 0, 0, 2, 0, 0);
    if (report == ~0u) fail(5);
    WriteFile(report, line, length, &done, 0); CloseHandle(report);
    grSstWinClose();
    ExitProcess(0);
}
