/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * High Contrast as USER and its helper ENABLE3.DLL do it in Windows 98 and
 * 95 (tools/test_high_contrast_host.py). SPI_GETHIGHCONTRAST before any
 * set, and the strings of SPI_GETSERIALKEYS and SPI_GETSOUNDSENTRY; then
 * High Contrast on and off twice, with SPIF_UPDATEINIFILE and
 * SPIF_SENDCHANGE: once with no "High Contrast Scheme" in the registry and
 * the structure naming "High Contrast White", once with "High Contrast
 * Scheme" set to "High Contrast White" and the structure naming "High
 * Contrast Black". Right after each set the window colour and the caption
 * height ("soon"), then after eight seconds of messages (the helper puts
 * the scheme into effect after the call) the window colours, the caption
 * height, Control Panel\Appearance "Current" and the values of
 * Control Panel\Accessibility\HighContrast.
 *
 * C:\CONTRAST.TXT (and COM1, when it opens) gets name=value lines; COM1
 * ends with MEASURE_DONE for the measurement in the real Windows.
 */
#include <windows.h>

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static const char White[] = "High Contrast White", Black[] = "High Contrast Black";
static const char HighContrast[] = "Control Panel\\Accessibility\\HighContrast";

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

static void number(const char *step, const char *name, DWORD value)
{
    char text[160];
    wsprintfA(text, "%s.%s=%lx", step, name, value);
    line(text);
}

static void text(const char *step, const char *name, const char *value)
{
    char buffer[400];
    wsprintfA(buffer, "%s.%s=%s", step, name, value);
    line(buffer);
}

static void pump(DWORD milliseconds)
{
    DWORD end = GetTickCount() + milliseconds;
    MSG m;
    while ((int)(end - GetTickCount()) > 0)
    {
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
        Sleep(20);
    }
}

/* A value of the registry, or "-" when it is not there. */
static void value(const char *step, const char *key, const char *name, const char *label)
{
    HKEY handle;
    char data[260];
    DWORD size = sizeof data, type = 0;
    lstrcpyA(data, "-");
    if (RegOpenKeyA(HKEY_CURRENT_USER, key, &handle) == ERROR_SUCCESS)
    {
        if (RegQueryValueExA(handle, name, 0, &type, (BYTE *)data, &size) != ERROR_SUCCESS || type != REG_SZ)
            lstrcpyA(data, "-");
        RegCloseKey(handle);
    }
    text(step, label, data);
}

/* NONCLIENTMETRICS of 340 bytes, as Windows 98 and 95 have it. */
static void state(const char *step)
{
    UINT metrics[85];
    metrics[0] = sizeof metrics;
    if (!SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof metrics, metrics, 0))
        metrics[5] = 0;
    number(step, "window", GetSysColor(COLOR_WINDOW));
    number(step, "text", GetSysColor(COLOR_WINDOWTEXT));
    number(step, "caption", GetSysColor(COLOR_ACTIVECAPTION));
    number(step, "caption_height", metrics[5]);
    value(step, "Control Panel\\Appearance", "Current", "current");
    value(step, HighContrast, "High Contrast Scheme", "scheme");
    value(step, HighContrast, "Pre-HighContrast Scheme", "kept");
    value(step, HighContrast, "Pre-High Contrast Scheme", "kept_spaced");
    value(step, HighContrast, "On", "on");
}

/* The strings of SERIALKEYS and SOUNDSENTRY: where the pointers point after
   a get, and what the caller's buffers hold. */
static void strings(void)
{
    SERIALKEYSA serial;
    SOUNDSENTRYA sentry;
    char active[64], port[64], effect[64];
    lstrcpyA(active, "unchanged");
    lstrcpyA(port, "unchanged");
    lstrcpyA(effect, "unchanged");
    serial.cbSize = sizeof serial;
    serial.lpszActivePort = active;
    serial.lpszPort = port;
    number("serial", "get", SystemParametersInfoA(SPI_GETSERIALKEYS, sizeof serial, &serial, 0));
    text("serial", "active_pointer", !serial.lpszActivePort ? "none" : serial.lpszActivePort == active ? "buffer"
                                     : "other");
    text("serial", "active", active);
    text("serial", "port_pointer", !serial.lpszPort ? "none" : serial.lpszPort == port ? "buffer" : "other");
    text("serial", "port", port);
    sentry.cbSize = sizeof sentry;
    sentry.lpszWindowsEffectDLL = effect;
    number("sentry", "get", SystemParametersInfoA(SPI_GETSOUNDSENTRY, sizeof sentry, &sentry, 0));
    text("sentry", "effect_pointer", !sentry.lpszWindowsEffectDLL ? "none"
                                     : sentry.lpszWindowsEffectDLL == effect ? "buffer" : "other");
    text("sentry", "effect", effect);
}

/* Right after the call: what Windows has changed by then. */
static void soon(const char *step)
{
    UINT metrics[85];
    metrics[0] = sizeof metrics;
    if (!SystemParametersInfoA(SPI_GETNONCLIENTMETRICS, sizeof metrics, metrics, 0))
        metrics[5] = 0;
    number(step, "soon_window", GetSysColor(COLOR_WINDOW));
    number(step, "soon_caption_height", metrics[5]);
}

static void get(const char *step, const char *passed)
{
    HIGHCONTRASTA contrast;
    char buffer[256];
    lstrcpyA(buffer, "unchanged");
    contrast.cbSize = sizeof contrast;
    contrast.lpszDefaultScheme = buffer;
    number(step, "get", SystemParametersInfoA(SPI_GETHIGHCONTRAST, sizeof contrast, &contrast, 0));
    number(step, "flags", contrast.dwFlags);
    text(step, "pointer", !contrast.lpszDefaultScheme ? "none" : contrast.lpszDefaultScheme == buffer ? "buffer"
                          : contrast.lpszDefaultScheme == passed ? "passed" : "other");
    text(step, "buffer", buffer);
}

static void set(const char *step, BOOL on, const char *name)
{
    HIGHCONTRASTA contrast;
    char buffer[256];
    buffer[0] = 0;
    contrast.cbSize = sizeof contrast;
    contrast.lpszDefaultScheme = buffer;
    SystemParametersInfoA(SPI_GETHIGHCONTRAST, sizeof contrast, &contrast, 0);
    contrast.cbSize = sizeof contrast;
    contrast.dwFlags = on ? contrast.dwFlags | HCF_HIGHCONTRASTON : contrast.dwFlags & ~HCF_HIGHCONTRASTON;
    contrast.lpszDefaultScheme = (char *)name;
    number(step, "set", SystemParametersInfoA(SPI_SETHIGHCONTRAST, sizeof contrast, &contrast,
                                              SPIF_UPDATEINIFILE | SPIF_SENDCHANGE));
    soon(step);
    pump(8000);
    state(step);
}

void mainCRTStartup(void)
{
    static WNDCLASSA klass;
    HKEY key;
    out = CreateFileA("C:\\CONTRAST.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    klass.lpfnWndProc = DefWindowProcA;
    klass.hInstance = GetModuleHandleA(0);
    klass.lpszClassName = "HighContrastFixture";
    RegisterClassA(&klass);
    CreateWindowA("HighContrastFixture", "High Contrast", WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, 0, 0, klass.hInstance, 0);
    pump(300);
    get("start", 0);
    strings();
    state("start");
    set("a_on", TRUE, White);
    get("a_on", White);
    set("a_off", FALSE, White);
    if (RegCreateKeyA(HKEY_CURRENT_USER, HighContrast, &key) == ERROR_SUCCESS)
    {
        RegSetValueExA(key, "High Contrast Scheme", 0, REG_SZ, (const BYTE *)White, sizeof White);
        RegCloseKey(key);
    }
    set("b_on", TRUE, Black);
    set("b_off", FALSE, Black);
    line("done=1");
    if (com != INVALID_HANDLE_VALUE)
    {
        DWORD n;
        WriteFile(com, "MEASURE_DONE\r\n", 14, &n, 0);
    }
    CloseHandle(out);
    ExitProcess(0);
}
