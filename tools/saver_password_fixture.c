/* SPDX-License-Identifier: GPL-2.0-or-later */
/* The password of a screen saver (tools/test_saver_password_host.py).

   SSPWD.EXE drives Flying Windows (C:\WINDOWS\SYSTEM\FLYING~1.SCR) as Display
   Properties and the user would:

   1. "FLYING~1.SCR /a HWND", the Change button of the page: the dialog it
      opens is noted, its password fields get "abc", OK; the boxes that
      follow are noted and closed; then the value ScreenSave_Data of
      HKCU\Control Panel\Desktop.
   2. ScreenSaveUsePassword 1 there, as the page stores "Password protected".
   3. "FLYING~1.SCR /s": after four seconds whether it runs
      (SPI_GETSCREENSAVERRUNNING), then the pointer moves; the dialog that
      asks for the password is noted, "xyz" is typed and OK pressed (the box
      that follows is noted and closed), then "abc" and OK; whether the saver
      ended.

   Lines, to C:\SSPWD\OUT.TXT and to COM1:

     STEP dialog "TITLE" owner=OWNERCLASS
     STEP control CLASS ID STYLE "TEXT"
     STEP box "TITLE": "TEXT"
     STEP value NAME TYPE HEX
     STEP running=N ended=N
   The same program measures the real Windows under QEMU. */
#include <windows.h>
#include <stdarg.h>

#ifndef SPI_GETSCREENSAVERRUNNING
#define SPI_GETSCREENSAVERRUNNING 114
#endif

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}

static HANDLE out = INVALID_HANDLE_VALUE, com = INVALID_HANDLE_VALUE;
static void say(const char *format, ...)
{
    char text[600];
    DWORD n;
    va_list list;
    va_start(list, format);
    wvsprintfA(text, format, list);
    va_end(list);
    lstrcatA(text, "\r\n");
    WriteFile(out, text, lstrlenA(text), &n, 0);
    if (com != INVALID_HANDLE_VALUE)
        WriteFile(com, text, lstrlenA(text), &n, 0);
}
static void rest(DWORD ms)
{
    MSG m;
    DWORD until = GetTickCount() + ms;
    while ((long)(until - GetTickCount()) > 0)
    {
        /* The time may be over by now: a negative wait would never end. */
        long left = (long)(until - GetTickCount());
        MsgWaitForMultipleObjects(0, 0, FALSE, left > 0 ? left : 0, QS_ALLINPUT);
        while (PeekMessageA(&m, 0, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&m);
            DispatchMessageA(&m);
        }
    }
}

static HWND own, found;
static DWORD saver_process;
static HWND known[64];
static int knowns;
static BOOL CALLBACK find_dialog(HWND h, LPARAM l)
{
    char klass[32];
    int i;
    (void)l;
    GetClassNameA(h, klass, sizeof klass);
    if (!IsWindowVisible(h) || h == own || lstrcmpA(klass, "#32770"))
        return TRUE;
    for (i = 0; i < knowns; ++i)
        if (known[i] == h)
            return TRUE;
    found = h;
    return FALSE;
}
/* A dialog that came up since the last one noted, within ms. */
static HWND next_dialog(DWORD ms)
{
    DWORD until = GetTickCount() + ms;
    found = 0;
    while (!found && (long)(until - GetTickCount()) > 0)
    {
        rest(200);
        EnumWindows(find_dialog, 0);
    }
    if (found && knowns < 64)
        known[knowns++] = found;
    return found;
}

static const char *step_name;
static BOOL CALLBACK note_control(HWND h, LPARAM l)
{
    char klass[32], text[128];
    (void)l;
    GetClassNameA(h, klass, sizeof klass);
    GetWindowTextA(h, text, sizeof text);
    say("%s control %s %d %08lx \"%s\"", step_name, klass, GetDlgCtrlID(h), (unsigned long)GetWindowLongA(h, GWL_STYLE),
        text);
    return TRUE;
}
static void note_dialog(HWND d)
{
    char title[128], klass[32] = "";
    HWND owner = GetWindow(d, GW_OWNER);
    GetWindowTextA(d, title, sizeof title);
    if (owner)
        GetClassNameA(owner, klass, sizeof klass);
    say("%s dialog \"%s\" owner=%s", step_name, title, owner ? klass : "none");
    EnumChildWindows(d, note_control, 0);
}
/* A message box: its title and its static text. */
static char box_text[256];
static BOOL CALLBACK box_static(HWND h, LPARAM l)
{
    char klass[32];
    (void)l;
    GetClassNameA(h, klass, sizeof klass);
    if (!lstrcmpiA(klass, "Static") && GetWindowTextLengthA(h))
        GetWindowTextA(h, box_text, sizeof box_text);
    return TRUE;
}
static void note_boxes(DWORD ms)
{
    HWND b;
    while ((b = next_dialog(ms)) != 0)
    {
        char title[128];
        GetWindowTextA(b, title, sizeof title);
        box_text[0] = 0;
        EnumChildWindows(b, box_static, 0);
        say("%s box \"%s\": \"%s\"", step_name, title, box_text);
        PostMessageA(b, WM_COMMAND, IDOK, 0);
        rest(800);
    }
}
static BOOL CALLBACK fill_password(HWND h, LPARAM l)
{
    char klass[32];
    GetClassNameA(h, klass, sizeof klass);
    if (!lstrcmpiA(klass, "Edit") && (GetWindowLongA(h, GWL_STYLE) & ES_PASSWORD))
        SendMessageA(h, WM_SETTEXT, 0, l);
    return TRUE;
}
/* Posted: the dialog belongs to the saver's process, and what OK opens
   there would wait for us. */
static void press_ok(HWND d)
{
    HWND ok = GetDlgItem(d, IDOK);
    if (ok)
        PostMessageA(ok, BM_CLICK, 0, 0);
    else
        PostMessageA(d, WM_COMMAND, IDOK, 0);
}

static void values(void)
{
    HKEY key;
    if (!RegOpenKeyExA(HKEY_CURRENT_USER, "Control Panel\\Desktop", 0, KEY_READ, &key))
    {
        static const char *const names[] = {"ScreenSave_Data", "ScreenSaveUsePassword"};
        int i;
        for (i = 0; i < 2; ++i)
        {
            unsigned char data[256];
            char hex[600];
            DWORD type = 0, size = sizeof data, k;
            if (RegQueryValueExA(key, names[i], 0, &type, data, &size))
            {
                say("%s value %s none", step_name, names[i]);
                continue;
            }
            hex[0] = 0;
            for (k = 0; k < size && k < 200; ++k)
                wsprintfA(hex + lstrlenA(hex), "%02x", data[k]);
            say("%s value %s %lu %s", step_name, names[i], (unsigned long)type, hex);
        }
        RegCloseKey(key);
    }
}

static HANDLE start(const char *command)
{
    STARTUPINFOA si;
    PROCESS_INFORMATION pi;
    char line[260];
    lstrcpyA(line, command);
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcessA(0, line, 0, 0, FALSE, 0, 0, 0, &si, &pi))
    {
        say("%s start failed %lu", step_name, (unsigned long)GetLastError());
        return 0;
    }
    saver_process = pi.dwProcessId;
    CloseHandle(pi.hThread);
    return pi.hProcess;
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    HANDLE p;
    HWND d;
    HKEY key;
    char line[200];
    DWORD one = 1, zero = 0;
    int running = 0;
    CreateDirectoryA("C:\\SSPWD", 0);
    out = CreateFileA("C:\\SSPWD\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    memset(&c, 0, sizeof c);
    c.hInstance = GetModuleHandleA(0);
    c.lpfnWndProc = DefWindowProcA;
    c.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    c.lpszClassName = "SaverOwner";
    RegisterClassA(&c);
    own = CreateWindowExA(0, "SaverOwner", "Owner", WS_OVERLAPPED | WS_CAPTION | WS_VISIBLE, 10, 10, 200, 100, 0, 0,
                          c.hInstance, 0);
    rest(1000);

    step_name = "change";
    wsprintfA(line, "C:\\WINDOWS\\SYSTEM\\FLYING~1.SCR /a %lu", (unsigned long)(ULONG_PTR)own);
    p = start(line);
    d = p ? next_dialog(15000) : 0;
    if (d)
    {
        note_dialog(d);
        EnumChildWindows(d, fill_password, (LPARAM) "abc");
        rest(300);
        press_ok(d);
        rest(1500);
        note_boxes(3000);
    }
    else
        say("change no dialog");
    if (p)
    {
        say("change ended=%d", WaitForSingleObject(p, 10000) == WAIT_OBJECT_0);
        CloseHandle(p);
    }
    values();

    step_name = "verify";
    if (!RegOpenKeyExA(HKEY_CURRENT_USER, "Control Panel\\Desktop", 0, KEY_WRITE, &key))
    {
        RegSetValueExA(key, "ScreenSaveUsePassword", 0, REG_DWORD, (BYTE *)&one, 4);
        RegCloseKey(key);
    }
    SetCursorPos(300, 300);
    p = start("C:\\WINDOWS\\SYSTEM\\FLYING~1.SCR /s");
    rest(4000);
    SystemParametersInfoA(SPI_GETSCREENSAVERRUNNING, 0, &running, 0);
    say("verify running=%d", running);
    {
        int i;
        for (i = 0; i < 6; ++i)
        {
            SetCursorPos(300 + 20 * (i + 1), 300 + 10 * (i + 1));
            mouse_event(MOUSEEVENTF_MOVE, 5, 5, 0, 0);
            rest(150);
        }
    }
    d = p ? next_dialog(8000) : 0;
    if (d)
    {
        note_dialog(d);
        EnumChildWindows(d, fill_password, (LPARAM) "xyz");
        rest(300);
        press_ok(d);
        rest(1500);
        note_boxes(2500);
        if (IsWindow(d) && IsWindowVisible(d))
        {
            say("verify the dialog stays");
            EnumChildWindows(d, fill_password, (LPARAM) "abc");
            rest(300);
            press_ok(d);
        }
        else
        {
            /* Asked again: a new dialog after another movement. */
            HWND again;
            mouse_event(MOUSEEVENTF_MOVE, 30, 30, 0, 0);
            again = next_dialog(6000);
            if (again)
            {
                say("verify asked again");
                EnumChildWindows(again, fill_password, (LPARAM) "abc");
                rest(300);
                press_ok(again);
            }
        }
        rest(2000);
        note_boxes(2000);
    }
    else
        say("verify no dialog");
    if (p)
    {
        const int ended = WaitForSingleObject(p, 8000) == WAIT_OBJECT_0;
        running = -1;
        SystemParametersInfoA(SPI_GETSCREENSAVERRUNNING, 0, &running, 0);
        say("verify running=%d ended=%d", running, ended);
        if (!ended)
            TerminateProcess(p, 0);
        CloseHandle(p);
    }
    if (!RegOpenKeyExA(HKEY_CURRENT_USER, "Control Panel\\Desktop", 0, KEY_WRITE, &key))
    {
        RegSetValueExA(key, "ScreenSaveUsePassword", 0, REG_DWORD, (BYTE *)&zero, 4);
        RegCloseKey(key);
    }
    DestroyWindow(own);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
