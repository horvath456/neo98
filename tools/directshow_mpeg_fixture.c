/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * DirectShow and MCI playing films (tools/test_directshow_mpeg_host.py).
 *
 * The program plays the films beside it in C:\DSHOW, written by ffmpeg's
 * testsrc (eight colour bars and a counter of seconds): MPEG-1 system
 * streams with a picture only (VIDEO.MPG, 352 by 240, and SMALL.MPG, 320 by
 * 240) and with sound (BOTH.MPG), and a Cinepak AVI with PCM sound
 * (CINEPAK.AVI). ffmpeg writes such an MPEG file with the bit rate of
 * "unknown" in its sequence header and a mux rate of about 110 MB/s, and
 * QUARTZ.DLL's MPEG-1 splitter takes a ring buffer of a hundred times the
 * mux rate from QUARTZ.VXD for its reading (53808 pages). For each film
 * through a filter graph of its own:
 *
 *   NAME render=hr                IGraphBuilder::RenderFile
 *   NAME filters=a|b|...          the filters of the graph, as EnumFilters gives them
 *   NAME size=width,height        IBasicVideo's source size (none: no picture)
 *   NAME pause=hr,state           Pause, then GetState (1: paused)
 *   NAME bars=c,c,c,c,c,c,c,c     the first frame of the paused film: for the
 *                                 eight bars along its top, which of red, green
 *                                 and blue are above half (bits 4, 2, 1),
 *                                 averaged over 4 by 4 pixels of the window
 *   NAME end=code,param           the first of EC_COMPLETE (1), EC_USERABORT
 *                                 (2) and EC_ERRORABORT (3) after Run, with its
 *                                 first parameter (the HRESULT of an error);
 *                                 0,0 when none came within 60 seconds
 *   NAME frames=drawn             IQualProp: 1 when the video renderer drew
 *                                 frames, and at least one per 4 the film has
 *                                 (drawn plus dropped), 0 otherwise
 *
 * and through MCI, which runs the same filters behind the ActiveMovie MCI
 * driver for the MPEG file and AVIVIDEO for the AVI:
 *
 *   mci-NAME=open,play,position   mciSendString's errors and the position at
 *                                 the end in tenths of a second
 *
 * Before them it writes
 *
 *   depth=bits                    the display's bits per pixel
 *
 * "DSHOW.EXE 8" first switches the display to 256 colours, the mode of
 * Windows 98 SE under QEMU; "DSHOW.EXE wmp" ends with Windows Media Player
 * playing VIDEO.MPG. C:\DSHOW\DONE.TXT says the program is done. When
 * C:\DSHOW\QTZVXD.EXE lies beside it (tools/quartz_vxd_fixture.c), the
 * program runs that first, so that one boot under QEMU measures both.
 *
 * Every line goes into C:\DSHOW\RESULT.TXT and to COM1, the last
 * "MEASURE_DONE": the same program measures the real Windows under QEMU.
 * "BURST NAME MS" on COM1 asks the measuring tool for screendumps while a
 * film plays.
 */
#define STRSAFE_NO_DEPRECATE /* dshow.h of older mingw-w64 bans lstrcat and wsprintf */
#include <initguid.h>
#include <windows.h>
#include <mmsystem.h>
#include <dshow.h>

DEFINE_GUID(IID_IQualProp_, 0x1bd0ecb0, 0xf8e2, 0x11ce, 0xaa, 0xc6, 0x00, 0x20, 0xaf, 0x0b, 0x99, 0xa3);

void *memset(void *p, int c, size_t n)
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
    char row[600];
    lstrcpynA(row, text, sizeof row - 2);
    lstrcatA(row, "\r\n");
    if (out != INVALID_HANDLE_VALUE)
        WriteFile(out, row, lstrlenA(row), &n, 0);
    if (serial != INVALID_HANDLE_VALUE)
        WriteFile(serial, row, lstrlenA(row), &n, 0);
}

static void pump(DWORD milliseconds)
{
    const DWORD start = GetTickCount();
    MSG msg;
    while (GetTickCount() - start < milliseconds)
    {
        while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        Sleep(20);
    }
}

/* The colour of each bar along the top of the first frame: the renderer's
 * window shows it once the graph is paused. */
static void bars(const char *name, int width, int height)
{
    char text[200];
    HWND window = FindWindowA("VideoRenderer", 0);
    HDC dc;
    RECT client;
    int bar, x, y;
    wsprintfA(text, "%s bars=", name);
    if (!window || !(dc = GetDC(window)))
    {
        lstrcatA(text, "none");
        line(text);
        return;
    }
    GetClientRect(window, &client);
    for (bar = 0; bar < 8; ++bar)
    {
        /* The middle of the bar, a little below the top of the picture, in
         * the window's coordinates (the window may stretch the picture). */
        const int cx = (int)((2 * bar + 1) * (long)client.right / 16), cy = (int)(8L * client.bottom / height);
        DWORD sum[3] = {0, 0, 0};
        int code = 0;
        char part[8];
        for (y = cy - 2; y < cy + 2; ++y)
            for (x = cx - 2; x < cx + 2; ++x)
            {
                const COLORREF c = GetPixel(dc, x, y);
                sum[0] += GetRValue(c);
                sum[1] += GetGValue(c);
                sum[2] += GetBValue(c);
            }
        code = (sum[0] > 16 * 128 ? 4 : 0) | (sum[1] > 16 * 128 ? 2 : 0) | (sum[2] > 16 * 128 ? 1 : 0);
        wsprintfA(part, bar ? ",%d" : "%d", code);
        lstrcatA(text, part);
    }
    ReleaseDC(window, dc);
    (void)width;
    line(text);
}

static void film(const char *name, const WCHAR *path, int seconds)
{
    char text[600], part[100];
    IGraphBuilder *graph = 0;
    IMediaControl *control = 0;
    IMediaEvent *events = 0;
    IBasicVideo *video = 0;
    IEnumFilters *list = 0;
    IBaseFilter *filter;
    IQualProp *quality = 0;
    HRESULT hr;
    long width = 0, height = 0, code = 0, drawn = 0, dropped = 0;
    LONG_PTR first = 0, second = 0;
    OAFilterState state = 0;
    DWORD start;
    int ended = 0;

    hr = CoCreateInstance(&CLSID_FilterGraph, 0, CLSCTX_INPROC_SERVER, &IID_IGraphBuilder, (void **)&graph);
    if (FAILED(hr))
    {
        wsprintfA(text, "%s graph=%lx", name, hr);
        line(text);
        return;
    }
    hr = graph->lpVtbl->RenderFile(graph, path, 0);
    wsprintfA(text, "%s render=%lx", name, hr);
    line(text);
    wsprintfA(text, "%s filters=", name);
    if (SUCCEEDED(graph->lpVtbl->EnumFilters(graph, &list)))
    {
        int count = 0;
        while (list->lpVtbl->Next(list, 1, &filter, 0) == S_OK)
        {
            FILTER_INFO info;
            if (SUCCEEDED(filter->lpVtbl->QueryFilterInfo(filter, &info)))
            {
                WideCharToMultiByte(CP_ACP, 0, info.achName, -1, part, sizeof part, 0, 0);
                if (count++)
                    lstrcatA(text, "|");
                if (lstrlenA(text) + lstrlenA(part) < (int)sizeof text - 4)
                    lstrcatA(text, part);
                if (info.pGraph)
                    info.pGraph->lpVtbl->Release(info.pGraph);
            }
            if (!quality)
                filter->lpVtbl->QueryInterface(filter, &IID_IQualProp_, (void **)&quality);
            filter->lpVtbl->Release(filter);
        }
        list->lpVtbl->Release(list);
    }
    line(text);
    if (FAILED(hr))
        goto done;
    graph->lpVtbl->QueryInterface(graph, &IID_IMediaControl, (void **)&control);
    graph->lpVtbl->QueryInterface(graph, &IID_IMediaEvent, (void **)&events);
    graph->lpVtbl->QueryInterface(graph, &IID_IBasicVideo, (void **)&video);
    if (video && SUCCEEDED(video->lpVtbl->GetVideoSize(video, &width, &height)))
        wsprintfA(text, "%s size=%ld,%ld", name, width, height);
    else
        wsprintfA(text, "%s size=none", name);
    line(text);
    if (!control || !events)
        goto done;
    hr = control->lpVtbl->Pause(control);
    if (SUCCEEDED(hr))
        hr = control->lpVtbl->GetState(control, 10000, &state);
    wsprintfA(text, "%s pause=%lx,%ld", name, hr, (long)state);
    line(text);
    if (width)
    {
        pump(500);
        bars(name, width, height);
    }
    wsprintfA(text, "BURST %s 1000", name);
    if (width && serial != INVALID_HANDLE_VALUE)
        line(text);
    hr = control->lpVtbl->Run(control);
    start = GetTickCount();
    while (!ended && GetTickCount() - start < 60000)
    {
        MSG msg;
        while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        while (events->lpVtbl->GetEvent(events, &code, &first, &second, 50) == S_OK)
        {
            if (code == EC_COMPLETE || code == EC_USERABORT || code == EC_ERRORABORT)
            {
                wsprintfA(text, "%s end=%ld,%lx", name, code, (long)first);
                ended = 1;
            }
            events->lpVtbl->FreeEventParams(events, code, first, second);
            if (ended)
                break;
        }
    }
    if (!ended)
        wsprintfA(text, "%s end=0,0", name);
    line(text);
    if (quality && width)
    {
        quality->lpVtbl->get_FramesDrawn(quality, (int *)&drawn);
        quality->lpVtbl->get_FramesDroppedInRenderer(quality, (int *)&dropped);
        wsprintfA(text, "%s frames=%d", name, drawn > 0 && (drawn + dropped) * 4 >= seconds * 15 ? 1 : 0);
        line(text);
    }
    control->lpVtbl->Stop(control);
done:
    if (quality)
        quality->lpVtbl->Release(quality);
    if (video)
        video->lpVtbl->Release(video);
    if (events)
        events->lpVtbl->Release(events);
    if (control)
        control->lpVtbl->Release(control);
    graph->lpVtbl->Release(graph);
}

static void mci(const char *name, const char *path, const char *type)
{
    char text[300], command[300], position[40];
    MCIERROR opened, played = 0;
    wsprintfA(command, "open %s type %s alias film", path, type);
    opened = mciSendStringA(command, 0, 0, 0);
    position[0] = 0;
    if (!opened)
    {
        played = mciSendStringA("play film wait", 0, 0, 0);
        mciSendStringA("set film time format milliseconds", 0, 0, 0);
        mciSendStringA("status film position", position, sizeof position, 0);
        mciSendStringA("close film", 0, 0, 0);
    }
    {
        /* Tenths of a second: the last frame's start or the end. */
        int value = 0, i;
        for (i = 0; position[i] >= '0' && position[i] <= '9'; ++i)
            value = value * 10 + position[i] - '0';
        wsprintfA(text, "mci-%s=%lu,%lu,%d", name, opened, played, (value + 50) / 100);
    }
    line(text);
}

static int has(const char *text, const char *word)
{
    const int n = lstrlenA(word);
    for (; *text; ++text)
    {
        int i = 0;
        while (i < n && text[i] == word[i])
            ++i;
        if (i == n && (!text[n] || text[n] == ' '))
            return 1;
    }
    return 0;
}

void mainCRTStartup(void)
{
    const char *command = GetCommandLineA();
    char text[100];
    HDC screen;
    CreateDirectoryA("C:\\DSHOW", 0);
    out = CreateFileA("C:\\DSHOW\\RESULT.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    if (has(command, " 8"))
    {
        /* 256 colours, the mode of the measured Windows 98 SE under QEMU. */
        DEVMODEA mode;
        ZeroMemory(&mode, sizeof mode);
        mode.dmSize = sizeof mode;
        mode.dmBitsPerPel = 8;
        mode.dmFields = DM_BITSPERPEL;
        ChangeDisplaySettingsA(&mode, 0);
        pump(2000);
    }
    {
        /* Under QEMU the ring buffers of tools/quartz_vxd_fixture.c are
         * measured in the same boot, when the program lies beside this one. */
        STARTUPINFOA start;
        PROCESS_INFORMATION process;
        char path[40];
        lstrcpyA(path, "C:\\DSHOW\\QTZVXD.EXE chain");
        ZeroMemory(&start, sizeof start);
        start.cb = sizeof start;
        if (GetFileAttributesA("C:\\DSHOW\\QTZVXD.EXE") != INVALID_FILE_ATTRIBUTES)
        {
            if (serial != INVALID_HANDLE_VALUE)
                CloseHandle(serial);
            if (CreateProcessA(0, path, 0, 0, FALSE, 0, 0, 0, &start, &process))
            {
                WaitForSingleObject(process.hProcess, 300000);
                CloseHandle(process.hProcess);
                CloseHandle(process.hThread);
            }
            serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
        }
    }
    screen = GetDC(0);
    wsprintfA(text, "depth=%d", GetDeviceCaps(screen, BITSPIXEL));
    ReleaseDC(0, screen);
    line(text);
    CoInitialize(0);
    film("video", L"C:\\DSHOW\\VIDEO.MPG", 2);
    film("small", L"C:\\DSHOW\\SMALL.MPG", 2);
    film("both", L"C:\\DSHOW\\BOTH.MPG", 2);
    film("cinepak", L"C:\\DSHOW\\CINEPAK.AVI", 2);
    CoUninitialize();
    mci("mpeg", "C:\\DSHOW\\VIDEO.MPG", "mpegvideo");
    mci("avi", "C:\\DSHOW\\CINEPAK.AVI", "avivideo");
    if (has(command, " wmp"))
    {
        /* Windows Media Player with the film, for the screendumps. */
        WinExec("\"C:\\Program Files\\Windows Media Player\\MPLAYER2.EXE\" /play C:\\DSHOW\\VIDEO.MPG", SW_SHOW);
        pump(3000);
        line("BURST wmp 1500");
        pump(2000);
    }
    line("MEASURE_DONE");
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    CloseHandle(CreateFileA("C:\\DSHOW\\DONE.TXT", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0));
    ExitProcess(0);
}
