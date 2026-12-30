/* SPDX-License-Identifier: GPL-2.0-or-later */
/* WordPad's Print Preview and Page Setup, measured for the difference in
   docs/KNOWN-GAPS.md (no test compares them yet).

   WPPREV.EXE writes a document of a few lines in Times New Roman,
   C:\WPPREV\DOC.RTF, opens it in WordPad at 0,0 in a window of 640 by 480
   pixels and saves pictures of the screen within WordPad's window, 24 bits,
   C:\WPPREV\NAME.BMP: Print Preview (PREVIEW), after Zoom In (ZOOM1) and
   after a second Zoom In (ZOOM2); then the dialog of Page Setup as it opens
   (SETUP1) and after a click on Landscape (SETUP2). Lines, to
   C:\WPPREV\OUT.TXT and to COM1:

     printer NAME                          the default printer
     wordpad FRAME-RECT
     command NAME ID                       the menu item found by its text
     picture NAME RECT
     sample STEP RECT                      the rectangle of the dialog's sample
                                           page (rct1), in the dialog
     control STEP ID RECT                  the dialog's controls 1080 to 1087
                                           (rct1 to rct8)

   With the argument "install" and no printer, it first installs the
   PostScript printer "Apple LaserWriter Plus" on LPT1: through the spooler,
   as the Add Printer wizard does (its files must be in WINDOWS\SYSTEM), and
   makes it the default (the run under QEMU). The same program measures the
   real Windows under QEMU. */
#include <windows.h>
#include <winspool.h>
#include <stdarg.h>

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

static void capture(const RECT *r, const char *name)
{
    BITMAPINFOHEADER info;
    BITMAPFILEHEADER file;
    HDC screen = GetDC(0), memory = CreateCompatibleDC(screen);
    const int width = r->right - r->left, height = r->bottom - r->top, stride = (width * 3 + 3) & ~3;
    void *bits = 0;
    HBITMAP bitmap;
    char path[64];
    DWORD n;
    HANDLE f;
    memset(&info, 0, sizeof info);
    info.biSize = sizeof info, info.biWidth = width, info.biHeight = height, info.biPlanes = 1, info.biBitCount = 24;
    bitmap = CreateDIBSection(screen, (BITMAPINFO *)&info, DIB_RGB_COLORS, &bits, 0, 0);
    if (bitmap && bits)
    {
        HGDIOBJ old = SelectObject(memory, bitmap);
        BitBlt(memory, 0, 0, width, height, screen, r->left, r->top, SRCCOPY);
        SelectObject(memory, old);
        GdiFlush();
        wsprintfA(path, "C:\\WPPREV\\%s.BMP", name);
        f = CreateFileA(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
        if (f != INVALID_HANDLE_VALUE)
        {
            memset(&file, 0, sizeof file);
            file.bfType = 0x4d42, file.bfOffBits = sizeof file + sizeof info;
            file.bfSize = file.bfOffBits + stride * height;
            WriteFile(f, &file, sizeof file, &n, 0);
            WriteFile(f, &info, sizeof info, &n, 0);
            WriteFile(f, bits, stride * height, &n, 0);
            CloseHandle(f);
        }
    }
    if (bitmap)
        DeleteObject(bitmap);
    DeleteDC(memory);
    ReleaseDC(0, screen);
    say("picture %s %d,%d,%d,%d", name, r->left, r->top, r->right, r->bottom);
}

static const char *argument(void)
{
    const char *line = GetCommandLineA();
    if (*line == '"')
    {
        ++line;
        while (*line && *line != '"')
            ++line;
        if (*line)
            ++line;
    }
    else
        while (*line && *line != ' ')
            ++line;
    while (*line == ' ')
        ++line;
    return line;
}

static void install(void)
{
    static const char model[] = "Apple LaserWriter Plus";
    DRIVER_INFO_3A driver;
    PRINTER_INFO_2A printer;
    HANDLE h;
    memset(&driver, 0, sizeof driver);
    driver.cVersion = 0x400;
    driver.pName = (char *)model;
    driver.pEnvironment = "Windows 4.0";
    driver.pDriverPath = "PSCRIPT.DRV";
    driver.pDataFile = "APPLE380.SPD";
    driver.pConfigFile = "PSCRIPT.DRV";
    driver.pHelpFile = "PSCRIPT.HLP";
    driver.pDependentFiles = "PSCRIPT.INI\0TESTPS.TXT\0FONTS.MFM\0ICONLIB.DLL\0PSMON.DLL\0";
    say("install driver %d %d", AddPrinterDriverA(0, 3, (BYTE *)&driver), (int)GetLastError());
    memset(&printer, 0, sizeof printer);
    printer.pPrinterName = (char *)model;
    printer.pPortName = "LPT1:";
    printer.pDriverName = (char *)model;
    printer.pPrintProcessor = "WinPrint";
    printer.pDatatype = "RAW";
    printer.pComment = "";
    printer.pLocation = "";
    printer.pSepFile = "";
    printer.pParameters = "";
    printer.pShareName = "";
    printer.Priority = 1;
    h = AddPrinterA(0, 2, (BYTE *)&printer);
    say("install printer %d %d", h != 0, (int)GetLastError());
    if (h)
        ClosePrinter(h);
    WriteProfileStringA("windows", "device", "Apple LaserWriter Plus,PSCRIPT,LPT1:");
    SendMessageTimeoutA(HWND_BROADCAST, WM_WININICHANGE, 0, (LPARAM) "windows", SMTO_ABORTIFHUNG, 5000, 0);
}

static HWND wordpad;
static BOOL CALLBACK find_wordpad(HWND h, LPARAM l)
{
    char title[128];
    (void)l;
    GetWindowTextA(h, title, sizeof title);
    if (IsWindowVisible(h) && !GetWindow(h, GW_OWNER))
    {
        const char *p;
        for (p = title; *p; ++p)
            if (!lstrcmpiA(p, "WordPad") || (p[0] == 'D' && p[1] == 'o' && p[2] == 'c' && p[3] == ' '))
            {
                wordpad = h;
                return FALSE;
            }
    }
    return TRUE;
}

/* The command of the first item of a popup of the menu bar whose text
   begins so (the ampersands left out). */
static UINT command_of(HMENU bar, const char *begins)
{
    int a, b;
    for (a = 0; a < GetMenuItemCount(bar); ++a)
    {
        HMENU popup = GetSubMenu(bar, a);
        if (!popup)
            continue;
        for (b = 0; b < GetMenuItemCount(popup); ++b)
        {
            char text[96], plain[96];
            int i, j = 0;
            GetMenuStringA(popup, b, text, sizeof text, MF_BYPOSITION);
            for (i = 0; text[i]; ++i)
                if (text[i] != '&')
                    plain[j++] = text[i];
            plain[j] = 0;
            for (i = 0; begins[i] && plain[i] == begins[i]; ++i)
                ;
            if (!begins[i])
                return GetMenuItemID(popup, b);
        }
    }
    return 0;
}

static HWND dialog;
static BOOL CALLBACK find_dialog(HWND h, LPARAM l)
{
    char klass[32];
    GetClassNameA(h, klass, sizeof klass);
    if (IsWindowVisible(h) && GetWindow(h, GW_OWNER) == (HWND)l && !lstrcmpA(klass, "#32770"))
    {
        dialog = h;
        return FALSE;
    }
    return TRUE;
}

static void controls(const char *step)
{
    int id;
    for (id = 1080; id <= 1087; ++id)
    {
        HWND c = GetDlgItem(dialog, id);
        RECT r;
        if (!c)
            continue;
        GetWindowRect(c, &r);
        MapWindowPoints(0, dialog, (POINT *)&r, 2);
        say("control %s %d %d,%d,%d,%d visible=%d", step, id, r.left, r.top, r.right, r.bottom, IsWindowVisible(c) != 0);
    }
}

void mainCRTStartup(void)
{
    static const char document[] =
        "{\\rtf1\\ansi\\deff0{\\fonttbl{\\f0\\froman Times New Roman;}}\\f0\\fs24 "
        "Typography gives every line its descenders: g j p q y.\\par "
        "A second line of the paragraph, jumping quickly over the dog.\\par "
        "Agw Agw Agw gjpqy gjpqy gjpqy gjpqy gjpqy gjpqy\\par "
        "\\fs40 Large type: gjpqy\\par \\fs24 The last line, plain again.\\par }";
    char device[200], path[MAX_PATH], line[MAX_PATH + 64];
    HANDLE f;
    DWORD n;
    RECT r;
    UINT preview, setup;
    int i;
    CreateDirectoryA("C:\\WPPREV", 0);
    out = CreateFileA("C:\\WPPREV\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    GetProfileStringA("windows", "device", "", device, sizeof device);
    if (!device[0] && !lstrcmpA(argument(), "install"))
    {
        install();
        GetProfileStringA("windows", "device", "", device, sizeof device);
    }
    say("printer %s", device);
    f = CreateFileA("C:\\WPPREV\\DOC.RTF", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    WriteFile(f, document, sizeof document - 1, &n, 0);
    CloseHandle(f);
    GetWindowsDirectoryA(path, sizeof path);
    path[3] = 0; /* the drive of Windows */
    wsprintfA(line, "\"%sProgram Files\\Accessories\\WORDPAD.EXE\" C:\\WPPREV\\DOC.RTF", path);
    say("start %d", WinExec(line, SW_SHOWNORMAL));
    for (i = 0; i < 60 && !wordpad; ++i)
    {
        rest(500);
        EnumWindows(find_wordpad, 0);
    }
    if (!wordpad)
    {
        say("no wordpad");
        goto end;
    }
    rest(2000);
    SetWindowPos(wordpad, HWND_TOP, 0, 0, 640, 480, 0);
    SetForegroundWindow(wordpad);
    SetCursorPos(799, 599);
    rest(2000);
    GetWindowRect(wordpad, &r);
    say("wordpad %d,%d,%d,%d", r.left, r.top, r.right, r.bottom);
    preview = command_of(GetMenu(wordpad), "Print Preview");
    setup = command_of(GetMenu(wordpad), "Page Setup");
    say("command preview %u", preview);
    say("command setup %u", setup);
    capture(&r, "EDIT");
    if (preview)
    {
        PostMessageA(wordpad, WM_COMMAND, preview, 0);
        rest(4000);
        GetWindowRect(wordpad, &r);
        capture(&r, "PREVIEW");
        PostMessageA(wordpad, WM_COMMAND, 0xe305 /* AFX_ID_PREVIEW_ZOOMIN */, 0);
        rest(3000);
        capture(&r, "ZOOM1");
        PostMessageA(wordpad, WM_COMMAND, 0xe305, 0);
        rest(3000);
        capture(&r, "ZOOM2");
        PostMessageA(wordpad, WM_COMMAND, 0xe300 /* AFX_ID_PREVIEW_CLOSE */, 0);
        rest(2000);
    }
    if (setup)
    {
        PostMessageA(wordpad, WM_COMMAND, setup, 0);
        for (i = 0; i < 20 && !dialog; ++i)
        {
            rest(500);
            EnumWindows(find_dialog, (LPARAM)wordpad);
        }
        if (dialog)
        {
            HWND sample = GetDlgItem(dialog, 1080);
            rest(1500);
            GetWindowRect(dialog, &r);
            capture(&r, "SETUP1");
            controls("portrait");
            if (GetDlgItem(dialog, 1057))
                SendMessageA(GetDlgItem(dialog, 1057), BM_CLICK, 0, 0);
            rest(2000);
            capture(&r, "SETUP2");
            controls("landscape");
            (void)sample;
            PostMessageA(dialog, WM_COMMAND, IDCANCEL, 0);
            rest(1500);
        }
        else
            say("no page setup");
    }
    PostMessageA(wordpad, WM_CLOSE, 0, 0);
    rest(2000);
end:
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
