/* SPDX-License-Identifier: GPL-2.0-or-later
 * A window that takes the keyboard and writes what Windows says about its
 * layout and what characters the keys give (tools/test_keyboard_map_host.py).
 * C:\KEYMAP.TXT gets one line,
 *   layout=<GetKeyboardLayoutName> preload=<HKCU\Keyboard Layout\Preload\1>
 *   sharp=<VkKeyScan of sharp s> chars=<the WM_CHAR codes in hex>
 * when Return comes, or after 90 seconds without it. C:\READY.TXT says the
 * window has the focus and waits for keys. */
typedef unsigned U;
#define API __declspec(dllimport) __stdcall
typedef struct { U style; U (__stdcall *proc)(U,U,U,U); int ce,we;
    U instance,icon,cursor,background; const char *menu,*name; } Class;
typedef struct { U hwnd, message, w, l, time; int x, y; } Msg;
API void ExitProcess(U);
API U CreateFileA(const char*,U,U,void*,U,U,U);
API U WriteFile(U,const void*,U,U*,void*);
API U CloseHandle(U);
API U GetModuleHandleA(const char*);
API U RegisterClassA(const Class *);
API U CreateWindowExA(U,const char*,const char*,U,int,int,int,int,U,U,U,U);
API U DefWindowProcA(U,U,U,U);
API U DestroyWindow(U);
API void PostQuitMessage(int);
API int GetMessageA(Msg*,U,U,U);
API U TranslateMessage(const Msg*);
API U DispatchMessageA(const Msg*);
API U SetFocus(U);
API U SetTimer(U,U,U,void*);
API U GetKeyboardLayoutNameA(char*);
API short VkKeyScanA(char);
API U RegOpenKeyExA(U,const char*,U,U,U*);
API U RegQueryValueExA(U,const char*,U*,U*,unsigned char*,U*);
API U RegCloseKey(U);

static char characters[64];
static U count;

static void append(char *line, U *at, const char *text) { while (*text && *at < 250) line[(*at)++] = *text++; }
static void hex(char *line, U *at, U value, U digits)
{
    while (digits--) if (*at < 250) line[(*at)++] = "0123456789abcdef"[(value >> (digits * 4)) & 15];
}
static void store(const char *path, const char *text, U length)
{
    U written = 0, file = CreateFileA(path, 0x40000000u, 0, 0, 2, 0x80, 0);
    if (file == 0xffffffffu) return;
    WriteFile(file, text, length, &written, 0);
    CloseHandle(file);
}
static void report(void)
{
    char line[256], name[16] = {0}, preload[16] = {0};
    U at = 0, i, key = 0, size = sizeof preload - 1, type = 0;
    GetKeyboardLayoutNameA(name);
    if (!RegOpenKeyExA(0x80000001u, "Keyboard Layout\\Preload\\1", 0, 0x20019, &key))
    {
        RegQueryValueExA(key, "", 0, &type, (unsigned char *)preload, &size);
        RegCloseKey(key);
    }
    append(line, &at, "layout="); append(line, &at, name);
    append(line, &at, " preload="); append(line, &at, preload[0] ? preload : "none");
    append(line, &at, " sharp="); hex(line, &at, (unsigned short)VkKeyScanA((char)0xdf), 4);
    append(line, &at, " chars=");
    for (i = 0; i < count; ++i) hex(line, &at, (unsigned char)characters[i], 2);
    append(line, &at, "\r\n");
    store("C:\\KEYMAP.TXT", line, at);
}
static U __stdcall procedure(U h, U m, U w, U l)
{
    if (m == 0x102) /* WM_CHAR */
    {
        if (w == '\r') { report(); DestroyWindow(h); }
        else if (count < sizeof characters) characters[count++] = (char)w;
        return 0;
    }
    if (m == 0x113) { report(); DestroyWindow(h); return 0; } /* WM_TIMER */
    if (m == 2) { PostQuitMessage(0); return 0; }              /* WM_DESTROY */
    return DefWindowProcA(h, m, w, l);
}
void mainCRTStartup(void)
{
    Class klass = {0};
    Msg message;
    U window;
    klass.proc = procedure;
    klass.instance = GetModuleHandleA(0);
    klass.background = 6; /* COLOR_WINDOW + 1 */
    klass.name = "KeyboardMap";
    RegisterClassA(&klass);
    window = CreateWindowExA(0, "KeyboardMap", "Keyboard map", 0x10cf0000u /* WS_OVERLAPPEDWINDOW | WS_VISIBLE */,
                             0, 0, 800, 600, 0, 0, klass.instance, 0);
    SetFocus(window);
    SetTimer(window, 1, 90000, 0);
    store("C:\\READY.TXT", "ready\r\n", 7);
    while (GetMessageA(&message, 0, 0, 0) > 0)
    {
        TranslateMessage(&message);
        DispatchMessageA(&message);
    }
    ExitProcess(0);
}
