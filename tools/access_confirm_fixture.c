/* SPDX-License-Identifier: GPL-2.0-or-later
 *
 * The confirmation box of the accessibility hot keys
 * (tools/test_access_confirm_host.py, docs/ACCESSIBILITY.md).
 *
 * With its HOTKEYACTIVE flag a feature goes on and off by its hot key:
 * Shift five times StickyKeys, Right Shift held eight seconds FilterKeys,
 * Left Alt+Left Shift+Num Lock MouseKeys, Left Alt+Left Shift+Print Screen
 * High Contrast, Num Lock held five seconds ToggleKeys. With CONFIRMHOTKEY
 * too, Windows asks first in a box of the accessibility helper, and while
 * the box is open no program runs: this one cannot look at it. Each step
 * sets the flags of a feature and asks for one row of keys: the hot key, a
 * pause, a picture of the screen and the keys that answer the box. Then it
 * writes what came of it:
 *
 *   NAME.before=FLAGS
 *   NAME.after=flags:F;msgs:...;settings:...;fg:...;reg:On,HotKeyActive;
 *              numlock:N;accstat:A;held:H
 *
 * msgs are the messages of \\.\enable (wParam/lParam), settings the actions
 * of WM_SETTINGCHANGE, held 1 when this program stood still for more than a
 * second and a half meanwhile (the box was open).
 *
 * A row of keys is written as "KEYS name..." to COM1 and asked for with
 * C:\ACCONF\Kn.REQ, n counting from 1: QEMU's key names, name:MS held for MS
 * milliseconds (the keys after it come after its release), sleep:MS a pause,
 * shot:NAME a picture of the screen. Every line goes into
 * C:\ACCONF\RESULT.TXT and to COM1, the last "MEASURE_DONE": the same
 * program measures the real Windows under QEMU.
 */
#include <windows.h>
#include <tlhelp32.h>

void *memset(void *p, int c, size_t n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}
void *memcpy(void *to, const void *from, size_t n)
{
    unsigned char *q = to;
    const unsigned char *r = from;
    while (n--)
        *q++ = *r++;
    return to;
}

#define FIVE "shift shift shift shift shift"

static HANDLE out = INVALID_HANDLE_VALUE, serial = INVALID_HANDLE_VALUE, device = INVALID_HANDLE_VALUE;
static HWND window;
static UINT status_message;
static char text[2048];
static int key_requests;

static void put(HANDLE where, const char *row)
{
    DWORD n;
    if (where != INVALID_HANDLE_VALUE)
        WriteFile(where, row, lstrlenA(row), &n, 0);
}
static void line(const char *row)
{
    put(out, row);
    put(out, "\r\n");
    put(serial, row);
    put(serial, "\r\n");
}
static void serial_only(const char *row)
{
    put(serial, row);
    put(serial, "\r\n");
}

/* The messages of \\.\enable and the WM_SETTINGCHANGE actions, in order. */
static struct
{
    WPARAM w;
    LPARAM l;
} got[32];
static int got_count, got_total;
static UINT settings[16];
static int settings_count, settings_total;

static LRESULT CALLBACK procedure(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    if (status_message && m == status_message)
    {
        if (got_count < 32)
        {
            got[got_count].w = wp;
            got[got_count].l = lp;
            ++got_count;
        }
        ++got_total;
        return 0;
    }
    if (m == WM_SETTINGCHANGE)
    {
        if (settings_count < 16)
            settings[settings_count++] = (UINT)wp;
        ++settings_total;
    }
    return DefWindowProcA(w, m, wp, lp);
}

static void pump(DWORD ms)
{
    DWORD end = GetTickCount() + ms;
    MSG msg;
    for (;;)
    {
        while (PeekMessageA(&msg, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if ((int)(end - GetTickCount()) <= 0)
            break;
        MsgWaitForMultipleObjects(0, 0, FALSE, 50, QS_ALLINPUT);
    }
}

static const char *process_name(DWORD id)
{
    static char name[MAX_PATH];
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 e;
    lstrcpyA(name, "?");
    e.dwSize = sizeof e;
    if (snap == INVALID_HANDLE_VALUE)
        return name;
    if (Process32First(snap, &e))
        do
        {
            if (e.th32ProcessID == id)
            {
                const char *p, *base = e.szExeFile;
                for (p = base; *p; ++p)
                    if (*p == '\\')
                        base = p + 1;
                lstrcpynA(name, base, sizeof name);
            }
        } while (Process32Next(snap, &e));
    CloseHandle(snap);
    return name;
}

static int accstat_running(void)
{
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    PROCESSENTRY32 e;
    int found = 0;
    e.dwSize = sizeof e;
    if (snap == INVALID_HANDLE_VALUE)
        return -1;
    if (Process32First(snap, &e))
        do
        {
            const char *name = e.szExeFile, *p;
            for (p = name; *p; ++p)
                if (*p == '\\')
                    name = p + 1;
            if (!lstrcmpiA(name, "ACCSTAT.EXE"))
                found = 1;
        } while (Process32Next(snap, &e));
    CloseHandle(snap);
    return found;
}

/* The features: the action of SystemParametersInfo, the size of the
 * structure, its name in the registry and in the box. */
enum
{
    STICKY,
    FILTER,
    MOUSE,
    CONTRAST,
    TOGGLE
};
static const struct
{
    UINT get, set, size;
    const char *key, *title;
} features[] = {
    {SPI_GETSTICKYKEYS, SPI_SETSTICKYKEYS, sizeof(STICKYKEYS), "Stickykeys", "StickyKeys"},
    {SPI_GETFILTERKEYS, SPI_SETFILTERKEYS, sizeof(FILTERKEYS), "KeyboardResponse", "FilterKeys"},
    {SPI_GETMOUSEKEYS, SPI_SETMOUSEKEYS, sizeof(MOUSEKEYS), "MouseKeys", "MouseKeys"},
    {SPI_GETHIGHCONTRAST, SPI_SETHIGHCONTRAST, sizeof(HIGHCONTRASTA), "HighContrast", "HighContrast"},
    {SPI_GETTOGGLEKEYS, SPI_SETTOGGLEKEYS, sizeof(TOGGLEKEYS), "ToggleKeys", "ToggleKeys"},
};
static DWORD structures[5][8], originals[5][8];

static DWORD flags_of(int f)
{
    structures[f][0] = features[f].size;
    SystemParametersInfoA(features[f].get, features[f].size, structures[f], 0);
    return structures[f][1];
}
static void set_flags(int f, DWORD flags)
{
    flags_of(f);
    structures[f][0] = features[f].size;
    structures[f][1] = flags;
    if (f == CONTRAST)
        structures[f][2] = 0;
    SystemParametersInfoA(features[f].set, features[f].size, structures[f], 0);
}

/* "On" and "HotKeyActive" of the feature's key in the registry, "-" for a
 * value that is not there. */
static void registry_flags(int f, char *at, int size)
{
    static const char *const names[] = {"On", "HotKeyActive"};
    HKEY key;
    char path[128], value[16];
    int i;
    wsprintfA(path, "Control Panel\\Accessibility\\%s", features[f].key);
    at[0] = 0;
    if (RegOpenKeyExA(HKEY_CURRENT_USER, path, 0, KEY_READ, &key))
        key = 0;
    for (i = 0; i < 2; ++i)
    {
        DWORD type, length = sizeof value;
        if (!key || RegQueryValueExA(key, names[i], 0, &type, (BYTE *)value, &length) || type != REG_SZ)
            lstrcpyA(value, "-");
        if (i)
            lstrcatA(at, ",");
        lstrcatA(at, value);
    }
    if (key)
        RegCloseKey(key);
    (void)size;
}

static void keys(const char *names)
{
    char request[64];
    HANDLE file;
    wsprintfA(text, "KEYS %s", names);
    serial_only(text);
    wsprintfA(request, "C:\\ACCONF\\K%d.REQ", ++key_requests);
    file = CreateFileA(request, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (file != INVALID_HANDLE_VALUE)
        CloseHandle(file);
}

/* A window by its process, class and title. */
static void window_name(HWND w, char *at, int size)
{
    char klass[64], title[64];
    DWORD process = 0;
    if (!w)
    {
        lstrcpyA(at, "none");
        return;
    }
    GetClassNameA(w, klass, sizeof klass);
    GetWindowTextA(w, title, sizeof title);
    GetWindowThreadProcessId(w, &process);
    wsprintfA(at, "%s/%s/%s", w == window ? "fixture" : process_name(process), klass, title);
    (void)size;
}

/* Turns of the message loop for `ms`; the longest time one took, which is
 * how long the program stood still. */
static DWORD watch(DWORD ms)
{
    DWORD begin = GetTickCount(), longest = 0;
    while (GetTickCount() - begin < ms)
    {
        DWORD before = GetTickCount(), took;
        pump(50);
        took = GetTickCount() - before;
        if (took > longest)
            longest = took;
    }
    return longest;
}

static void after(const char *step, int f, DWORD still)
{
    char *p, reg[64], fg[200];
    int i;
    pump(1500);
    wsprintfA(text, "%s.after=flags:%lx;msgs:", step, flags_of(f));
    p = text + lstrlenA(text);
    for (i = 0; i < got_count; ++i)
    {
        wsprintfA(p, "%s%lx/%lx", i ? " " : "", (unsigned long)got[i].w, (unsigned long)got[i].l);
        p += lstrlenA(p);
    }
    if (got_total > got_count)
    {
        wsprintfA(p, " +%d", got_total - got_count);
        p += lstrlenA(p);
    }
    lstrcpyA(p, ";settings:");
    p += lstrlenA(p);
    for (i = 0; i < settings_count; ++i)
    {
        wsprintfA(p, "%s%x", i ? " " : "", settings[i]);
        p += lstrlenA(p);
    }
    got_count = got_total = settings_count = settings_total = 0;
    window_name(GetForegroundWindow(), fg, sizeof fg);
    registry_flags(f, reg, sizeof reg);
    wsprintfA(p, ";fg:%s;reg:%s;numlock:%d;accstat:%d;held:%d", fg, reg, GetKeyState(VK_NUMLOCK) & 1,
              accstat_running(), still > 1500);
    line(text);
    wsprintfA(text, "STILL %s %lu ms", step, still);
    serial_only(text);
}

static void clear_messages(void)
{
    pump(300);
    got_count = got_total = settings_count = settings_total = 0;
}

/* One step: the flags, the row of keys (which takes about `ms`) and what
 * came of it. */
static void step(const char *name, int f, DWORD flags, const char *row, DWORD ms)
{
    DWORD still;
    set_flags(f, flags);
    SetForegroundWindow(window);
    pump(1000);
    clear_messages();
    wsprintfA(text, "%s.before=%lx", name, flags_of(f));
    line(text);
    keys(row);
    still = watch(ms + 4000);
    after(name, f, still);
}

/* The property sheet the Settings button opens: its title and page. */
static void settings_sheet(const char *name)
{
    DWORD begin = GetTickCount();
    HWND sheet = 0, tab;
    while (!sheet && GetTickCount() - begin < 20000)
    {
        sheet = FindWindowA("#32770", "Accessibility Properties");
        pump(200);
    }
    if (!sheet)
    {
        wsprintfA(text, "%s.sheet=none", name);
        line(text);
        return;
    }
    pump(1500);
    tab = FindWindowExA(sheet, 0, "SysTabControl32", 0);
    wsprintfA(text, "%s.sheet=%d", name, tab ? (int)SendMessageA(tab, 0x130b /* TCM_GETCURSEL */, 0, 0) : -1);
    line(text);
    PostMessageA(sheet, WM_CLOSE, 0, 0);
    pump(2000);
}

void mainCRTStartup(void)
{
    WNDCLASSA wc;
    DWORD in[3], result[3], returned;
    DWORD sticky, filter, mouse, contrast, toggle;
    int f;
    CreateDirectoryA("C:\\ACCONF", 0);
    out = CreateFileA("C:\\ACCONF\\RESULT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    serial = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    line("acconf.start");

    ZeroMemory(&wc, sizeof wc);
    wc.lpfnWndProc = procedure;
    wc.hInstance = GetModuleHandleA(0);
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor = LoadCursorA(0, IDC_ARROW);
    wc.lpszClassName = "AccessConfirm";
    RegisterClassA(&wc);
    window = CreateWindowExA(0, "AccessConfirm", "AccessConfirm", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 20, 20, 300, 160, 0,
                             0, wc.hInstance, 0);
    status_message = RegisterWindowMessageA("AccessStatusChange");
    /* The welcome box of the first start goes first. */
    {
        DWORD begin = GetTickCount();
        pump(3000);
        HWND welcome;
        while ((welcome = FindWindowA(0, "Welcome to Windows 98")) != 0 && GetTickCount() - begin < 90000)
        {
            PostMessageA(welcome, WM_CLOSE, 0, 0);
            pump(1000);
        }
    }
    SetForegroundWindow(window);
    pump(1000);

    for (f = 0; f < 5; ++f)
    {
        flags_of(f);
        CopyMemory(originals[f], structures[f], sizeof originals[f]);
    }
    sticky = originals[STICKY][1] & ~SKF_STICKYKEYSON;
    filter = originals[FILTER][1] & ~FKF_FILTERKEYSON;
    mouse = originals[MOUSE][1] & ~MKF_MOUSEKEYSON;
    contrast = originals[CONTRAST][1] & ~HCF_HIGHCONTRASTON;
    toggle = originals[TOGGLE][1] & ~TKF_TOGGLEKEYSON;
    wsprintfA(text, "flags=sticky:%lx,filter:%lx,mouse:%lx,contrast:%lx,toggle:%lx,numlock:%d", originals[STICKY][1],
              originals[FILTER][1], originals[MOUSE][1], originals[CONTRAST][1], originals[TOGGLE][1],
              GetKeyState(VK_NUMLOCK) & 1);
    line(text);
    device = CreateFileA("\\\\.\\enable", GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, FILE_ATTRIBUTE_READONLY, 0);
    if (device != INVALID_HANDLE_VALUE)
    {
        in[0] = 1;
        in[1] = (DWORD)(ULONG_PTR)window;
        in[2] = status_message;
        DeviceIoControl(device, 0x104, in, 12, result, 12, &returned, 0);
    }
    wsprintfA(text, "device=%d", device != INVALID_HANDLE_VALUE);
    line(text);

    /* StickyKeys: Cancel, OK, the hot key while it is on, the check box
     * with OK and with Cancel, Settings, without CONFIRMHOTKEY, and without
     * HOTKEYACTIVE. */
    step("sticky.cancel", STICKY, sticky | SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY | SKF_HOTKEYSOUND,
         FIVE " sleep:3000 shot:sticky esc", 6000);
    step("sticky.ok", STICKY, (sticky | SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY) & ~SKF_HOTKEYSOUND,
         FIVE " sleep:3000 ret", 6000);
    step("sticky.offkey", STICKY, flags_of(STICKY), FIVE " sleep:3000 shot:stickyoff esc", 6000);
    step("sticky.check", STICKY, sticky | SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY | SKF_HOTKEYSOUND,
         FIVE " sleep:3000 alt-t sleep:1000 shot:checked ret", 7000);
    step("sticky.checkcancel", STICKY, sticky | SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY,
         FIVE " sleep:3000 alt-t sleep:500 esc", 7000);
    step("sticky.settings", STICKY, sticky | SKF_HOTKEYACTIVE | SKF_CONFIRMHOTKEY, FIVE " sleep:3000 alt-s", 6000);
    settings_sheet("sticky.settings");
    step("sticky.direct", STICKY, (sticky | SKF_HOTKEYACTIVE | SKF_HOTKEYSOUND) & ~SKF_CONFIRMHOTKEY, FIVE, 3000);
    step("sticky.directoff", STICKY, flags_of(STICKY), FIVE, 3000);
    step("sticky.inactive", STICKY, sticky & ~SKF_HOTKEYACTIVE, FIVE " sleep:3000 shot:inactive esc", 6000);
    set_flags(STICKY, sticky);

    /* FilterKeys: Right Shift held ten seconds; a picture while it is held. */
    step("filter.ok", FILTER, filter | FKF_HOTKEYACTIVE | FKF_CONFIRMHOTKEY | FKF_HOTKEYSOUND,
         "shift_r:10000 sleep:9000 shot:filterheld sleep:3000 shot:filter ret", 13000);
    step("filter.offkey", FILTER, flags_of(FILTER), "shift_r:10000 sleep:12000 shot:filteroff esc", 13000);
    set_flags(FILTER, filter);

    /* MouseKeys: Left Alt+Left Shift+Num Lock. */
    step("mouse.ok", MOUSE, mouse | MKF_HOTKEYACTIVE | MKF_CONFIRMHOTKEY | MKF_HOTKEYSOUND,
         "alt-shift-num_lock sleep:3000 shot:mouse ret", 5000);
    step("mouse.offkey", MOUSE, flags_of(MOUSE), "alt-shift-num_lock sleep:3000 shot:mouseoff esc", 5000);
    set_flags(MOUSE, mouse);

    /* High Contrast: Left Alt+Left Shift+Print Screen. */
    step("contrast.ok", CONTRAST, contrast | HCF_HOTKEYACTIVE | HCF_CONFIRMHOTKEY | HCF_HOTKEYSOUND,
         "alt-shift-print sleep:3000 shot:contrast ret", 5000);
    pump(3000);
    wsprintfA(text, "contrast.colours=%lx,%lx", GetSysColor(COLOR_WINDOW), GetSysColor(COLOR_WINDOWTEXT));
    line(text);
    step("contrast.offkey", CONTRAST, flags_of(CONTRAST), "alt-shift-print sleep:3000 shot:contrastoff esc", 5000);
    pump(3000);
    wsprintfA(text, "contrast.colours2=%lx,%lx", GetSysColor(COLOR_WINDOW), GetSysColor(COLOR_WINDOWTEXT));
    line(text);
    if (flags_of(CONTRAST) & HCF_HIGHCONTRASTON)
    {
        set_flags(CONTRAST, contrast);
        pump(3000);
    }

    /* ToggleKeys: Num Lock held seven seconds; a picture while it is held. */
    step("toggle.ok", TOGGLE, toggle | TKF_HOTKEYACTIVE | TKF_CONFIRMHOTKEY | TKF_HOTKEYSOUND,
         "num_lock:7000 sleep:6000 shot:toggleheld sleep:3000 shot:toggle ret", 10000);
    set_flags(TOGGLE, toggle);

    for (f = 0; f < 5; ++f)
    {
        CopyMemory(structures[f], originals[f], sizeof originals[f]);
        if (f == CONTRAST)
            structures[f][2] = 0;
        SystemParametersInfoA(features[f].set, features[f].size, structures[f], 0);
    }
    pump(1000);
    if (device != INVALID_HANDLE_VALUE)
        CloseHandle(device);
    {
        HANDLE end = CreateFileA("C:\\ACCONF\\END.REQ", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        if (end != INVALID_HANDLE_VALUE)
            CloseHandle(end);
    }
    line("MEASURE_DONE");
    if (out != INVALID_HANDLE_VALUE)
        CloseHandle(out);
    if (serial != INVALID_HANDLE_VALUE)
        CloseHandle(serial);
    ExitProcess(0);
}
