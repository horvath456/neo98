/* SPDX-License-Identifier: GPL-2.0-or-later
 * Copyright (C) 2026 Andreas Horvath
 *
 * The parts of printing a program rarely uses, measured on Windows 98 SE and
 * compared in Neo98 (tools/test_print_jobs_host.py).
 *
 *   PRJOBS.EXE part|driver|device|code
 *
 * part is one of
 *   caps    GetDeviceCaps of every index and the page escapes of the DC;
 *   esc     a document to C:\MEAS\<code>ESC.PRN with QUERYESCSUPPORT of a
 *           list of escapes and the answers and output of those the drivers
 *           know, through Escape and ExtEscape;
 *   reset   a document to C:\MEAS\<code>RES.PRN with ResetDC to landscape
 *           between the pages, and ResetDC inside a page and outside a
 *           document;
 *   band    a document to C:\MEAS\<code>BND.PRN with DI_APPBANDING: the
 *           program asks for the bands itself (NEXTBAND);
 *   spool   the printer paused, a document of the spooler's data type, one
 *           of RAW and one of the spooler's type with ResetDC to landscape
 *           between its pages; the spool files of each job are copied to
 *           C:\MEAS\SPOOL\<code><n>.*, the jobs listed, deleted, the printer
 *           resumed;
 *   despool a document of two pages in a device font of the spooler's data
 *           type, then the same of RAW, printed: the queue while SPOOL32 prints each, until it is
 *           empty, and the count of temporary metafiles (~EMF*.TMP);
 *   install the two printers of the measurement: Generic / Text Only on
 *           LPT1: (spool data type EMF) and Apple LaserWriter II NT on FILE:
 *           (RAW), as the Add Printer wizard leaves them.
 *
 * The lines go into C:\MEAS\<part><code>.TXT; the last is "done".
 */
#include <windows.h>
#include <winspool.h>

void *memset(void *p, int c, unsigned n)
{
    unsigned char *q = p;
    while (n--)
        *q++ = (unsigned char)c;
    return p;
}
void *memcpy(void *d, const void *s, unsigned n)
{
    unsigned char *a = d;
    const unsigned char *b = s;
    while (n--)
        *a++ = *b++;
    return d;
}

static HANDLE log_file = INVALID_HANDLE_VALUE;
static void say(const char *fmt, ...)
{
    char line[1024];
    DWORD n;
    va_list a;
    va_start(a, fmt);
    wvsprintfA(line, fmt, a);
    va_end(a);
    lstrcatA(line, "\r\n");
    if (log_file != INVALID_HANDLE_VALUE)
        WriteFile(log_file, line, lstrlenA(line), &n, 0);
}
static void hex(const char *tag, const void *data, int bytes)
{
    char line[400];
    const unsigned char *p = data;
    int n = 0;
    line[0] = 0;
    if (bytes > 64)
        bytes = 64;
    for (int i = 0; i < bytes; ++i)
        n += wsprintfA(line + n, "%02x", p[i]);
    say("%s %s", tag, line);
}

static char driver[64], device[128], code[8];
static DEVMODEA *devmode(DWORD orientation)
{
    HANDLE printer = 0;
    if (!OpenPrinterA(device, &printer, 0))
        return 0;
    LONG size = DocumentPropertiesA(0, printer, device, 0, 0, 0);
    DEVMODEA *dm = size > 0 ? (DEVMODEA *)GlobalAlloc(GPTR, size) : 0;
    if (dm && DocumentPropertiesA(0, printer, device, dm, 0, DM_OUT_BUFFER) < 0)
        dm = 0;
    if (dm && orientation)
    {
        dm->dmFields |= DM_ORIENTATION;
        dm->dmOrientation = (short)orientation;
        DocumentPropertiesA(0, printer, device, dm, dm, DM_IN_BUFFER | DM_OUT_BUFFER);
    }
    ClosePrinter(printer);
    return dm;
}
static HDC open_dc(void)
{
    HDC dc = CreateDCA(driver, device, 0, devmode(0));
    say("CreateDC %s %s = %d", driver, device, dc ? 1 : 0);
    return dc;
}
static int start(HDC dc, const char *file, DWORD type, const char *datatype)
{
    char output[64];
    DOCINFOA info;
    ZeroMemory(&info, sizeof info);
    info.cbSize = sizeof info;
    info.lpszDocName = "Measured job";
    if (file)
    {
        wsprintfA(output, "C:\\MEAS\\%s%s.PRN", code, file);
        info.lpszOutput = output;
    }
    info.lpszDatatype = datatype;
    info.fwType = type;
    int r = StartDocA(dc, &info);
    say("StartDoc %s type=%x = %d err=%u", file ? file : "(port)", (unsigned)type, r, r > 0 ? 0 : (unsigned)GetLastError());
    return r;
}
static void text(HDC dc, int y, const char *s)
{
    SetTextAlign(dc, TA_TOP | TA_LEFT);
    int r = TextOutA(dc, GetDeviceCaps(dc, LOGPIXELSX), y, s, lstrlenA(s));
    say("TextOut %d '%s' = %d", y, s, r);
}

/* ---- caps ------------------------------------------------------------------ */
static void caps(void)
{
    HDC dc = open_dc();
    if (!dc)
        return;
    for (int i = 0; i <= 122; ++i)
        say("cap %d = %d", i, GetDeviceCaps(dc, i));
    static const int escapes[] = {GETPHYSPAGESIZE, GETPRINTINGOFFSET, GETSCALINGFACTOR};
    for (unsigned i = 0; i < 3; ++i)
    {
        POINT p = {-7, -7};
        int r = Escape(dc, escapes[i], 0, 0, &p);
        say("Escape %d = %d point=%d,%d", escapes[i], r, (int)p.x, (int)p.y);
        p.x = p.y = -7;
        r = ExtEscape(dc, escapes[i], 0, 0, sizeof p, (LPSTR)&p);
        say("ExtEscape %d = %d point=%d,%d", escapes[i], r, (int)p.x, (int)p.y);
    }
    TEXTMETRICA tm;
    GetTextMetricsA(dc, &tm);
    char face[64];
    GetTextFaceA(dc, sizeof face, face);
    say("font '%s' h=%d avg=%d", face, (int)tm.tmHeight, (int)tm.tmAveCharWidth);
    DeleteDC(dc);
}

/* ---- esc ------------------------------------------------------------------- */
static const int queried[] = {1,    2,    3,    4,    5,    6,    7,    8,    9,    10,   11,   12,   13,
                              14,   15,   16,   17,   18,   19,   20,   21,   22,   23,   24,   25,   26,
                              27,   28,   29,   30,   31,   32,   33,   34,   35,   36,   37,   38,   39,
                              40,   41,   42,   43,   44,   45,   46,   47,   48,   49,   50,   51,   52,
                              100,  101,  102,  103,  256,  257,  258,  259,  512,  513,  514,  515,
                              516,  517,  518,  519,  520,  521,  522,  523,  524,  2048, 2049, 3073,
                              3076, 4096, 4097, 4098, 4099, 4100, 4101, 4102, 4103, 4104, 4105, 4106,
                              4107, 4108, 4109, 4110, 4111, 4112, 4113, 4114, 4115, 4116, 4117, 4118,
                              4119, 4120, 4121, 4122, 4123, 4124, 4125, 4126, 4127, 4128, 4129, 4130,
                              4131, 4132, 4133, 4134, 4135, 4136, 4137, 4138, 4139, 4140};
static void call(HDC dc, const char *tag, int escape, int in_bytes, const void *in, int out_bytes, int extended)
{
    unsigned char out[256];
    for (int i = 0; i < (int)sizeof out; ++i)
        out[i] = 0xcd;
    int r = extended ? ExtEscape(dc, escape, in_bytes, (LPCSTR)in, out_bytes, out_bytes ? (LPSTR)out : 0)
                     : Escape(dc, escape, in_bytes, (LPCSTR)in, out_bytes ? out : 0);
    say("%s %s %d in=%d = %d err=%u", extended ? "ExtEscape" : "Escape", tag, escape, in_bytes, r,
        (unsigned)GetLastError());
    if (out_bytes)
        hex(" out", out, out_bytes);
}
static void esc(void)
{
    HDC dc = open_dc();
    if (!dc)
        return;
    for (unsigned i = 0; i < sizeof queried / sizeof queried[0]; ++i)
    {
        int q = queried[i];
        int r = Escape(dc, QUERYESCSUPPORT, sizeof q, (LPCSTR)&q, 0);
        int r2 = ExtEscape(dc, QUERYESCSUPPORT, sizeof q, (LPCSTR)&q, 0, 0);
        say("query %d = %d ext %d", q, r, r2);
    }
    if (start(dc, "ESC", 0, 0) <= 0)
    {
        DeleteDC(dc);
        return;
    }
    say("StartPage = %d", StartPage(dc));
    text(dc, 300, "Before the escapes");
    int one = 1, two = 2;
    WORD word = 1;
    struct
    {
        WORD count;
        char bytes[40];
    } pass;
    pass.count = 26;
    lstrcpyA(pass.bytes, "%% passed through by GDI\r\n");
    call(dc, "GETTECHNOLOGY", 20, 0, 0, 64, 1);
    call(dc, "GETTECHNOLOGY", 20, 0, 0, 64, 0);
    call(dc, "SETCOPYCOUNT", 17, 4, &two, 4, 1);
    call(dc, "SETCOPYCOUNT", 17, 4, &one, 4, 0);
    call(dc, "GETCOLORTABLE", 5, 4, &one, 4, 1);
    call(dc, "DRAFTMODE", 7, 2, &word, 0, 1);
    call(dc, "FLUSHOUTPUT", 6, 0, 0, 0, 1);
    call(dc, "GETPENWIDTH", 16, 0, 0, 4, 1);
    call(dc, "SELECTPAPERSOURCE", 18, 2, &word, 0, 1);
    call(dc, "GETDEVICEUNITS", 42, 0, 0, 16, 1);
    call(dc, "GETEXTENDEDTEXTMETRICS", 256, 2, &word, 0x34, 1);
    call(dc, "GETPAIRKERNTABLE", 258, 0, 0, 64, 1);
    call(dc, "GETSETPRINTORIENT", 30, 0, 0, 20, 1);
    call(dc, "ENUMPAPERBINS", 31, 2, &word, 64, 1);
    call(dc, "GETSETPAPERBINS", 29, 0, 0, 8, 1);
    call(dc, "EPSPRINTING", 33, 2, &word, 0, 1);
    call(dc, "POSTSCRIPT_DATA", 37, sizeof pass, &pass, 0, 1);
    call(dc, "POSTSCRIPT_DATA", 37, sizeof pass, &pass, 0, 0);
    call(dc, "POSTSCRIPT_IGNORE", 38, 2, &word, 0, 1);
    call(dc, "PASSTHROUGH", 19, sizeof pass, &pass, 0, 1);
    call(dc, "POSTSCRIPT_PASSTHROUGH", 4115, sizeof pass, &pass, 0, 1);
    call(dc, "MFCOMMENT", 15, 6, "hello", 0, 1);
    text(dc, 600, "After the escapes");
    say("EndPage = %d", EndPage(dc));
    say("EndDoc = %d", EndDoc(dc));
    DeleteDC(dc);
}

/* ---- reset ----------------------------------------------------------------- */
static void dims(HDC dc, const char *tag)
{
    say("%s horz=%d vert=%d physw=%d physh=%d offx=%d offy=%d", tag, GetDeviceCaps(dc, HORZRES),
        GetDeviceCaps(dc, VERTRES), GetDeviceCaps(dc, PHYSICALWIDTH), GetDeviceCaps(dc, PHYSICALHEIGHT),
        GetDeviceCaps(dc, PHYSICALOFFSETX), GetDeviceCaps(dc, PHYSICALOFFSETY));
}
static void reset(void)
{
    HDC dc = open_dc();
    if (!dc)
        return;
    DEVMODEA *landscape = devmode(DMORIENT_LANDSCAPE), *portrait = devmode(DMORIENT_PORTRAIT);
    dims(dc, "created");
    SelectObject(dc, GetStockObject(ANSI_VAR_FONT));
    SetMapMode(dc, MM_LOMETRIC);
    HDC r = ResetDCA(dc, landscape);
    say("ResetDC outside = %d same=%d err=%u map=%d font=%d", r ? 1 : 0, r == dc, (unsigned)GetLastError(),
        GetMapMode(dc), GetCurrentObject(dc, OBJ_FONT) == GetStockObject(ANSI_VAR_FONT));
    dims(dc, "outside");
    r = ResetDCA(dc, portrait);
    say("ResetDC back = %d", r ? 1 : 0);
    SetMapMode(dc, MM_TEXT);
    if (start(dc, "RES", 0, 0) <= 0)
    {
        DeleteDC(dc);
        return;
    }
    say("StartPage = %d", StartPage(dc));
    text(dc, 300, "Page 1, portrait");
    SetLastError(0);
    r = ResetDCA(dc, landscape);
    say("ResetDC in page = %d err=%u", r ? 1 : 0, (unsigned)GetLastError());
    dims(dc, "in page");
    say("EndPage = %d", EndPage(dc));
    SetLastError(0);
    r = ResetDCA(dc, landscape);
    say("ResetDC between = %d err=%u", r ? 1 : 0, (unsigned)GetLastError());
    dims(dc, "between");
    say("StartPage = %d", StartPage(dc));
    dims(dc, "page 2");
    text(dc, 300, "Page 2, landscape");
    say("EndPage = %d", EndPage(dc));
    r = ResetDCA(dc, portrait);
    say("ResetDC before 3 = %d", r ? 1 : 0);
    say("StartPage = %d", StartPage(dc));
    text(dc, 300, "Page 3, portrait again");
    say("EndPage = %d", EndPage(dc));
    say("EndDoc = %d", EndDoc(dc));
    DeleteDC(dc);
}

/* ---- band ------------------------------------------------------------------ */
static int aborts;
/* What a call answered, kept before the line that also names aborts is put
 * together: the order of a call's arguments is the compiler's. */
static int answer;
static BOOL CALLBACK abort_proc(HDC dc, int error)
{
    (void)dc;
    (void)error;
    ++aborts;
    return TRUE;
}
static void band(void)
{
    HDC dc = open_dc();
    if (!dc)
        return;
    say("SetAbortProc = %d", SetAbortProc(dc, abort_proc));
    if (start(dc, "BND", DI_APPBANDING, 0) <= 0)
    {
        DeleteDC(dc);
        return;
    }
    answer = StartPage(dc);
    say("StartPage = %d aborts=%d", answer, aborts);
    for (int i = 0; i < 40; ++i)
    {
        RECT r = {-7, -7, -7, -7};
        int answer = i & 1 ? Escape(dc, NEXTBAND, 0, 0, &r) : ExtEscape(dc, NEXTBAND, 0, 0, sizeof r, (LPSTR)&r);
        say("NEXTBAND %d = %d band=%d,%d,%d,%d aborts=%d", i, answer, (int)r.left, (int)r.top, (int)r.right,
            (int)r.bottom, aborts);
        if (answer <= 0 || IsRectEmpty(&r))
            break;
        text(dc, 300, "Banded by the program");
        Rectangle(dc, 100, 400, 1000, 900);
    }
    answer = EndPage(dc);
    say("EndPage = %d aborts=%d", answer, aborts);
    answer = EndDoc(dc);
    say("EndDoc = %d aborts=%d", answer, aborts);
    DeleteDC(dc);
}

/* ---- spool ----------------------------------------------------------------- */
static void jobs(HANDLE printer, const char *tag)
{
    DWORD need = 0, count = 0;
    EnumJobsA(printer, 0, 20, 2, 0, 0, &need, &count);
    JOB_INFO_2A *list = need ? (JOB_INFO_2A *)GlobalAlloc(GPTR, need) : 0;
    if (!list || !EnumJobsA(printer, 0, 20, 2, (LPBYTE)list, need, &need, &count))
    {
        say("%s EnumJobs failed err=%u", tag, (unsigned)GetLastError());
        return;
    }
    for (DWORD i = 0; i < count; ++i)
        say("%s job %u doc='%s' type='%s' processor='%s' status=%x pages=%u size=%u", tag, (unsigned)list[i].JobId,
            list[i].pDocument, list[i].pDatatype ? list[i].pDatatype : "", list[i].pPrintProcessor ? list[i].pPrintProcessor : "",
            (unsigned)list[i].Status, (unsigned)list[i].TotalPages, (unsigned)list[i].Size);
}
static void copy_spool(const char *tag)
{
    WIN32_FIND_DATAA found;
    char from[MAX_PATH], to[MAX_PATH];
    CreateDirectoryA("C:\\MEAS\\SPOOL", 0);
    HANDLE f = FindFirstFileA("C:\\WINDOWS\\SPOOL\\PRINTERS\\*.*", &found);
    if (f == INVALID_HANDLE_VALUE)
    {
        say("%s no spool files", tag);
        return;
    }
    do
    {
        if (found.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            continue;
        wsprintfA(from, "C:\\WINDOWS\\SPOOL\\PRINTERS\\%s", found.cFileName);
        wsprintfA(to, "C:\\MEAS\\SPOOL\\%s%s", tag, found.cFileName);
        say("%s spool file %s %u bytes copy=%d", tag, found.cFileName, (unsigned)found.nFileSizeLow,
            CopyFileA(from, to, FALSE));
    } while (FindNextFileA(f, &found));
    FindClose(f);
}
static void page(HDC dc)
{
    answer = StartPage(dc);
    say("StartPage = %d aborts=%d", answer, aborts);
    text(dc, 300, "A page through the spooler");
    say("Rectangle = %d", Rectangle(dc, 100, 400, 1000, 900));
    say("Ellipse = %d", Ellipse(dc, 200, 1000, 900, 1400));
    SelectObject(dc, GetStockObject(ANSI_FIXED_FONT));
    text(dc, 1500, "Fixed font line");
    answer = EndPage(dc);
    say("EndPage = %d aborts=%d", answer, aborts);
}
static void spool(void)
{
    HANDLE printer = 0;
    say("OpenPrinter = %d", OpenPrinterA(device, &printer, 0));
    say("pause = %d err=%u", SetPrinterA(printer, 0, 0, PRINTER_CONTROL_PAUSE), (unsigned)GetLastError());
    /* The third document is the first with ResetDC to landscape between
       its pages. */
    static const char *types[] = {0, "RAW", 0};
    for (unsigned t = 0; t < 3; ++t)
    {
        char tag[16];
        wsprintfA(tag, "%s%u", code, t);
        HDC dc = open_dc();
        if (!dc)
            continue;
        aborts = 0;
        say("SetAbortProc = %d", SetAbortProc(dc, abort_proc));
        DWORD begin = GetTickCount();
        if (start(dc, 0, 0, types[t]) > 0)
        {
            page(dc);
            if (t == 2)
            {
                HDC reset = ResetDCA(dc, devmode(DMORIENT_LANDSCAPE));
                say("ResetDC landscape = %d same=%d", reset ? 1 : 0, reset == dc);
            }
            page(dc);
            answer = EndDoc(dc);
            say("EndDoc = %d aborts=%d", answer, aborts);
        }
        say("%s took %u ms", tag, (unsigned)(GetTickCount() - begin));
        DeleteDC(dc);
        Sleep(3000);
        jobs(printer, tag);
        copy_spool(tag);
        DWORD need = 0, count = 0;
        EnumJobsA(printer, 0, 20, 1, 0, 0, &need, &count);
        JOB_INFO_1A *list = need ? (JOB_INFO_1A *)GlobalAlloc(GPTR, need) : 0;
        if (list && EnumJobsA(printer, 0, 20, 1, (LPBYTE)list, need, &need, &count))
            for (DWORD i = 0; i < count; ++i)
                say("%s delete job %u = %d", tag, (unsigned)list[i].JobId,
                    SetJobA(printer, list[i].JobId, 0, 0, JOB_CONTROL_DELETE));
        Sleep(2000);
    }
    say("resume = %d", SetPrinterA(printer, 0, 0, PRINTER_CONTROL_RESUME));
    ClosePrinter(printer);
}

/* ---- despool --------------------------------------------------------------- */
static void temp_files(const char *tag)
{
    WIN32_FIND_DATAA found;
    char path[MAX_PATH], pattern[MAX_PATH];
    unsigned count = 0;
    GetTempPathA(sizeof path, path);
    wsprintfA(pattern, "%s~EMF*.TMP", path);
    HANDLE f = FindFirstFileA(pattern, &found);
    if (f != INVALID_HANDLE_VALUE)
    {
        do
            ++count;
        while (FindNextFileA(f, &found));
        FindClose(f);
    }
    say("%s temporary metafiles %u", tag, count);
}
/* The queue while SPOOL32 prints it: a line whenever what EnumJobs shows
   changes, until the queue is empty. */
static void watch(HANDLE printer, const char *tag)
{
    char last[400], now[400];
    lstrcpyA(last, "?");
    for (unsigned tick = 0; tick < 1200; ++tick)
    {
        DWORD need = 0, count = 0;
        EnumJobsA(printer, 0, 20, 2, 0, 0, &need, &count);
        JOB_INFO_2A *list = need ? (JOB_INFO_2A *)GlobalAlloc(GPTR, need) : 0;
        int n = 0;
        now[0] = 0;
        if (list && EnumJobsA(printer, 0, 20, 2, (LPBYTE)list, need, &need, &count))
            for (DWORD i = 0; i < count && n < 300; ++i)
                n += wsprintfA(now + n, "[type='%s' status=%x pages=%u printed=%u size=%u] ",
                               list[i].pDatatype ? list[i].pDatatype : "", (unsigned)list[i].Status,
                               (unsigned)list[i].TotalPages, (unsigned)list[i].PagesPrinted, (unsigned)list[i].Size);
        if (list)
            GlobalFree(list);
        if (lstrcmpA(now, last))
        {
            say("%s queue %s", tag, now[0] ? now : "empty");
            lstrcpyA(last, now);
        }
        if (!now[0])
            return;
        Sleep(100);
    }
    say("%s queue still busy", tag);
}
static int CALLBACK device_font(const LOGFONTA *font, const TEXTMETRICA *metric, DWORD type, LPARAM data)
{
    (void)metric;
    if (!(type & DEVICE_FONTTYPE))
        return 1;
    *(LOGFONTA *)data = *font;
    return 0;
}
/* A page the text-only printer has something to print on: lines in its
   first device font. */
static void text_page(HDC dc, unsigned number)
{
    LOGFONTA font;
    char line[80];
    ZeroMemory(&font, sizeof font);
    answer = StartPage(dc);
    say("StartPage = %d aborts=%d", answer, aborts);
    EnumFontFamiliesA(dc, 0, device_font, (LPARAM)&font);
    HFONT made = font.lfFaceName[0] ? CreateFontIndirectA(&font) : 0;
    say("device font '%s' = %d", font.lfFaceName, made ? 1 : 0);
    HGDIOBJ old = made ? SelectObject(dc, made) : 0;
    /* The text-only page is 66 lines of 6 to the inch. */
    const int inch = GetDeviceCaps(dc, LOGPIXELSY);
    wsprintfA(line, "Page %u through the spooler", number);
    text(dc, inch, line);
    text(dc, inch * 2, "A second line, further down");
    say("Rectangle = %d", Rectangle(dc, 100, inch * 3, 1000, inch * 4));
    if (made)
    {
        SelectObject(dc, old);
        DeleteObject(made);
    }
    answer = EndPage(dc);
    say("EndPage = %d aborts=%d", answer, aborts);
}
static void despool(void)
{
    HANDLE printer = 0;
    say("OpenPrinter = %d", OpenPrinterA(device, &printer, 0));
    static const char *types[] = {0, "RAW"};
    temp_files("before");
    for (unsigned t = 0; t < 2; ++t)
    {
        char tag[16];
        wsprintfA(tag, "%s%u", code, t);
        HDC dc = open_dc();
        if (!dc)
            continue;
        aborts = 0;
        say("SetAbortProc = %d", SetAbortProc(dc, abort_proc));
        if (start(dc, 0, 0, types[t]) > 0)
        {
            text_page(dc, 1);
            text_page(dc, 2);
            answer = EndDoc(dc);
            say("EndDoc = %d aborts=%d", answer, aborts);
        }
        DeleteDC(dc);
        watch(printer, tag);
        temp_files(tag);
    }
    ClosePrinter(printer);
}

/* ---- install --------------------------------------------------------------- */
static void install(void)
{
    DRIVER_INFO_3A di;
    PRINTER_INFO_2A pi;
    MONITOR_INFO_2A mi;
    HANDLE h;
    ZeroMemory(&di, sizeof di);
    di.cVersion = 0x400;
    di.pName = "Generic / Text Only";
    di.pDriverPath = "TTY.DRV";
    di.pDataFile = "TTY.DRV";
    di.pConfigFile = "TTY.DRV";
    di.pHelpFile = "TTY.HLP";
    di.pDependentFiles = "TTY.DRV\0TTY.HLP\0UNIDRV.DLL\0UNIDRV.HLP\0ICONLIB.DLL\0";
    di.pDefaultDataType = "EMF";
    say("AddPrinterDriver tty %d err=%u", AddPrinterDriverA(0, 3, (LPBYTE)&di), (unsigned)GetLastError());
    ZeroMemory(&pi, sizeof pi);
    pi.pPrinterName = "Generic / Text Only";
    pi.pPortName = "LPT1:";
    pi.pDriverName = "Generic / Text Only";
    pi.pPrintProcessor = "WinPrint";
    pi.pDatatype = "EMF";
    pi.Priority = 1;
    h = AddPrinterA(0, 2, (LPBYTE)&pi);
    say("AddPrinter tty %d err=%u", h ? 1 : 0, (unsigned)GetLastError());
    if (h)
        ClosePrinter(h);
    ZeroMemory(&mi, sizeof mi);
    mi.pName = "PostScript Language Monitor";
    mi.pDLLName = "PSMON.DLL";
    say("AddMonitor %d err=%u", AddMonitorA(0, 2, (LPBYTE)&mi), (unsigned)GetLastError());
    ZeroMemory(&di, sizeof di);
    di.cVersion = 0x400;
    di.pName = "Apple LaserWriter II NT";
    di.pDriverPath = "PSCRIPT.DRV";
    di.pDataFile = "LWNT_470.SPD";
    di.pConfigFile = "PSCRIPT.DRV";
    di.pHelpFile = "PSCRIPT.HLP";
    di.pDependentFiles =
        "LWNT_470.SPD\0PSCRIPT.DRV\0PSCRIPT.HLP\0PSCRIPT.INI\0TESTPS.TXT\0APPLE380.SPD\0FONTS.MFM\0ICONLIB.DLL\0PSMON.DLL\0";
    di.pMonitorName = "PostScript Language Monitor";
    say("AddPrinterDriver ps %d err=%u", AddPrinterDriverA(0, 3, (LPBYTE)&di), (unsigned)GetLastError());
    ZeroMemory(&pi, sizeof pi);
    pi.pPrinterName = "Apple LaserWriter II NT";
    pi.pPortName = "FILE:";
    pi.pDriverName = "Apple LaserWriter II NT";
    pi.pPrintProcessor = "WinPrint";
    pi.pDatatype = "RAW";
    pi.Priority = 1;
    h = AddPrinterA(0, 2, (LPBYTE)&pi);
    say("AddPrinter ps %d err=%u", h ? 1 : 0, (unsigned)GetLastError());
    if (h)
        ClosePrinter(h);
}

static char *field(char *p, char *into, int size)
{
    int n = 0;
    while (*p && *p != '|')
    {
        if (n + 1 < size)
            into[n++] = *p;
        ++p;
    }
    into[n] = 0;
    return *p ? p + 1 : p;
}
void WINAPI mainCRTStartup(void)
{
    char *line = GetCommandLineA(), part[16], name[64];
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
    line = field(line, part, sizeof part);
    line = field(line, driver, sizeof driver);
    line = field(line, device, sizeof device);
    field(line, code, sizeof code);
    CreateDirectoryA("C:\\MEAS", 0);
    wsprintfA(name, "C:\\MEAS\\%s%s.TXT", part, code);
    log_file = CreateFileA(name, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    if (!lstrcmpA(part, "caps"))
        caps();
    else if (!lstrcmpA(part, "esc"))
        esc();
    else if (!lstrcmpA(part, "reset"))
        reset();
    else if (!lstrcmpA(part, "band"))
        band();
    else if (!lstrcmpA(part, "spool"))
        spool();
    else if (!lstrcmpA(part, "despool"))
        despool();
    else if (!lstrcmpA(part, "install"))
        install();
    say("done");
    CloseHandle(log_file);
    ExitProcess(0);
}
