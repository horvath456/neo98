/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Mouse trails (tools/test_mouse_trails_host.py).

   TRAILS.EXE set N   answers SPI_GETMOUSETRAILS, sets N with
                      SPIF_UPDATEINIFILE | SPIF_SENDCHANGE, answers it again
                      and writes C:\TRAILS.TXT; then opens a grey window over
                      the screen, "MouseTrails ready", until a key
   TRAILS.EXE get     what a new session answers and what is stored:
                      C:\TRAILS.TXT

   The lines: "get r=R value=V" for every answer, "set r=R changes=C
   action=A" for the set (the WM_SETTINGCHANGE that came and its wParam), and
   "stored=TEXT" for "MouseTrails" of HKEY_CURRENT_CONFIG\Display\Settings. */
#include <windows.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

#ifndef SPI_GETMOUSETRAILS
#define SPI_SETMOUSETRAILS 93
#define SPI_GETMOUSETRAILS 94
#endif

static HANDLE out = INVALID_HANDLE_VALUE;
static int changes, action;

static void line(const char *text)
{
    DWORD n;
    WriteFile(out, text, lstrlenA(text), &n, 0);
    WriteFile(out, "\r\n", 2, &n, 0);
}
static void get(void)
{
    char text[64];
    int value = -7, r = SystemParametersInfoA(SPI_GETMOUSETRAILS, 0, &value, 0);
    wsprintfA(text, "get r=%d value=%d", r, value);
    line(text);
}
static void stored(void)
{
    char text[64] = "absent", entry[120];
    DWORD size = sizeof text, type = 0;
    HKEY key;
    LONG opened = RegOpenKeyA(HKEY_CURRENT_CONFIG, "Display\\Settings", &key), queried = -1;
    if (!opened)
    {
        queried = RegQueryValueExA(key, "MouseTrails", 0, &type, (BYTE *)text, &size);
        if (queried) lstrcpyA(text, "absent");
        RegCloseKey(key);
    }
    wsprintfA(entry, "stored=%s", text);
    if (opened || queried) wsprintfA(entry + lstrlenA(entry), " open=%ld query=%ld", opened, queried);
    line(entry);
}
static LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (m == WM_SETTINGCHANGE)
    {
        ++changes;
        action = (int)wp;
    }
    if (m == WM_CHAR || m == WM_DESTROY)
    {
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcA(w, m, wp, lp);
}

void mainCRTStartup(void)
{
    const char *command = GetCommandLineA();
    const char *word = command + lstrlenA(command);
    WNDCLASSA k = {0};
    MSG message;
    HWND window;
    int count = 0;
    char text[80];
    out = CreateFileA("C:\\TRAILS.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    while (word > command && word[-1] != ' ') --word;
    k.lpfnWndProc = procedure;
    k.hInstance = GetModuleHandleA(0);
    k.hCursor = LoadCursorA(0, IDC_ARROW);
    k.hbrBackground = (HBRUSH)GetStockObject(GRAY_BRUSH);
    k.lpszClassName = "MouseTrails";
    RegisterClassA(&k);
    /* "depth16" in the command: the walk in a mode of 16 bits per pixel,
       which the display shows converted. */
    {
        const char *p;
        for (p = command; *p; ++p)
            if (p[0] == 'd' && p[1] == 'e' && p[2] == 'p' && p[3] == 't' && p[4] == 'h' && p[5] == '1' && p[6] == '6')
            {
                DEVMODEA mode;
                memset(&mode, 0, sizeof mode);
                mode.dmSize = sizeof mode;
                mode.dmBitsPerPel = 16;
                mode.dmFields = DM_BITSPERPEL;
                wsprintfA(text, "depth16 r=%ld", (long)ChangeDisplaySettingsA(&mode, 0));
                line(text);
                break;
            }
    }
    window = CreateWindowA("MouseTrails", "MouseTrails", WS_POPUP, 0, 0, GetSystemMetrics(SM_CXSCREEN),
                           GetSystemMetrics(SM_CYSCREEN), 0, 0, k.hInstance, 0);
    if (word[0] >= '0' && word[0] <= '9')
    {
        while (*word >= '0' && *word <= '9') count = count * 10 + (*word++ - '0');
        get();
        changes = action = 0;
        wsprintfA(text, "set r=%d", SystemParametersInfoA(SPI_SETMOUSETRAILS, count, 0, SPIF_UPDATEINIFILE | SPIF_SENDCHANGE));
        wsprintfA(text + lstrlenA(text), " changes=%d action=%d", changes, action);
        line(text);
        get();
        stored();
        ShowWindow(window, SW_SHOW);
        SetForegroundWindow(window);
        SetFocus(window);
        SetWindowTextA(window, "MouseTrails ready");
        while (GetMessageA(&message, 0, 0, 0) > 0)
        {
            TranslateMessage(&message);
            DispatchMessageA(&message);
        }
    }
    else
    {
        get();
        stored();
    }
    CloseHandle(out);
    ExitProcess(0);
}
