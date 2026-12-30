/* SPDX-License-Identifier: GPL-2.0-or-later */
/* An embedded Paint picture drawn from OLE's cache, as WordPad draws one that
   is not active (tools/test_ole_picture_host.py).

   OLEPIC.EXE writes C:\OLEPIC\PIC.BMP, 64 by 32 pixels, the top half red and
   the bottom half blue, and embeds it with OleCreateFromFile: OLE finds its
   class by the extension (Paint's "Paint.Picture"), starts Paint as the
   server and fills the cache with the presentation Paint draws, a metafile.
   The program draws the object with OleDraw into a window at twice its
   size and reads the middle of the top and of the bottom half; runs it
   (OleRun) and writes the records of that metafile (IDataObject::GetData,
   CF_METAFILEPICT); draws it again while Paint runs and after
   IOleObject::Close. Lines, to C:\OLEPIC\OUT.TXT and to COM1:

     create HRESULT
     run HRESULT
     picture MAPMODE XEXT,YEXT size=BYTES error=GETLASTERROR
     record FUNCTION WORDS
     draw STEP HRESULT top=RRGGBB bottom=RRGGBB

   The same program measures the real Windows under QEMU. */
#define COBJMACROS
#include <windows.h>
#include <ole2.h>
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
    char text[400];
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

enum { Width = 64, Height = 32 };

static void write_picture(void)
{
    static BYTE row[Width * 3];
    BITMAPFILEHEADER file;
    BITMAPINFOHEADER info;
    DWORD n;
    int x, y;
    HANDLE f = CreateFileA("C:\\OLEPIC\\PIC.BMP", GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    memset(&info, 0, sizeof info);
    info.biSize = sizeof info, info.biWidth = Width, info.biHeight = Height, info.biPlanes = 1, info.biBitCount = 24;
    memset(&file, 0, sizeof file);
    file.bfType = 0x4d42, file.bfOffBits = sizeof file + sizeof info;
    file.bfSize = file.bfOffBits + sizeof row * Height;
    WriteFile(f, &file, sizeof file, &n, 0);
    WriteFile(f, &info, sizeof info, &n, 0);
    for (y = 0; y < Height; ++y) /* bottom-up: the first rows are the bottom, blue */
    {
        for (x = 0; x < Width; ++x)
        {
            const int red = y >= Height / 2;
            row[x * 3] = red ? 0 : 255, row[x * 3 + 1] = 0, row[x * 3 + 2] = red ? 255 : 0;
        }
        WriteFile(f, row, sizeof row, &n, 0);
    }
    CloseHandle(f);
}

static void records(IOleObject *object)
{
    IDataObject *data = 0;
    FORMATETC format = {CF_METAFILEPICT, 0, DVASPECT_CONTENT, -1, TYMED_MFPICT};
    STGMEDIUM medium;
    HRESULT hr;
    memset(&medium, 0, sizeof medium);
    if (IOleObject_QueryInterface(object, &IID_IDataObject, (void **)&data) != S_OK)
    {
        say("picture no IDataObject");
        return;
    }
    hr = IDataObject_GetData(data, &format, &medium);
    if (hr == S_OK && medium.tymed == TYMED_MFPICT)
    {
        METAFILEPICT *picture = (METAFILEPICT *)GlobalLock(medium.hMetaFilePict);
        static BYTE bits[1 << 20];
        UINT size, at;
        SetLastError(0);
        size = GetMetaFileBitsEx(picture->hMF, sizeof bits, bits);
        say("picture %ld %ld,%ld size=%u error=%lu", picture->mm, picture->xExt, picture->yExt, size, GetLastError());
        for (at = 18; size && at + 6 <= size;)
        {
            const DWORD words = bits[at] | bits[at + 1] << 8 | bits[at + 2] << 16 | (DWORD)bits[at + 3] << 24;
            const WORD function = (WORD)(bits[at + 4] | bits[at + 5] << 8);
            say("record %04x %lu", function, (unsigned long)words);
            if (!function || words < 3)
                break;
            at += words * 2;
        }
        GlobalUnlock(medium.hMetaFilePict);
        ReleaseStgMedium(&medium);
    }
    else
        say("picture GetData %08lx", (unsigned long)hr);
    IDataObject_Release(data);
}

static int changed_depth;
static void draw(HWND window, IOleObject *object, const char *step)
{
    HDC dc = GetDC(window);
    RECT all = {0, 0, 300, 200}, place = {10, 10, 10 + Width * 2, 10 + Height * 2};
    HRESULT hr;
    COLORREF top, bottom;
    FillRect(dc, &all, (HBRUSH)GetStockObject(WHITE_BRUSH));
    hr = OleDraw((IUnknown *)object, DVASPECT_CONTENT, dc, &place);
    GdiFlush();
    top = GetPixel(dc, 10 + Width, 10 + Height / 2);
    bottom = GetPixel(dc, 10 + Width, 10 + Height * 3 / 2);
    say("draw %s %08lx top=%02x%02x%02x bottom=%02x%02x%02x", step, (unsigned long)hr, GetRValue(top), GetGValue(top),
        GetBValue(top), GetRValue(bottom), GetGValue(bottom), GetBValue(bottom));
    ReleaseDC(window, dc);
}

void mainCRTStartup(void)
{
    WNDCLASSA c;
    HWND window;
    IStorage *storage = 0;
    IOleObject *object = 0;
    HRESULT hr;
    CreateDirectoryA("C:\\OLEPIC", 0);
    out = CreateFileA("C:\\OLEPIC\\OUT.TXT", GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, 0, 0);
    com = CreateFileA("COM1", GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    write_picture();
    /* Windows 98 SE under QEMU was measured at 256 colours, where Paint gives
       its presentation a palette (RASTERCAPS has RC_PALETTE): the display
       goes to 8 bits per pixel for the run and back at the end. */
    {
        HDC screen = GetDC(0);
        const int depth = GetDeviceCaps(screen, BITSPIXEL) * GetDeviceCaps(screen, PLANES);
        ReleaseDC(0, screen);
        if (depth != 8)
        {
            DEVMODEA mode;
            memset(&mode, 0, sizeof mode);
            mode.dmSize = sizeof mode;
            mode.dmBitsPerPel = 8;
            mode.dmFields = DM_BITSPERPEL;
            changed_depth = ChangeDisplaySettingsA(&mode, 0) == DISP_CHANGE_SUCCESSFUL;
            rest(1500);
        }
    }
    memset(&c, 0, sizeof c);
    c.hInstance = GetModuleHandleA(0);
    c.lpfnWndProc = DefWindowProcA;
    c.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
    c.lpszClassName = "OlePicture";
    RegisterClassA(&c);
    window = CreateWindowExA(WS_EX_TOPMOST, "OlePicture", "", WS_POPUP | WS_VISIBLE, 0, 0, 300, 200, 0, 0,
                             c.hInstance, 0);
    rest(500);
    OleInitialize(0);
    hr = StgCreateDocfile(0, STGM_READWRITE | STGM_SHARE_EXCLUSIVE | STGM_CREATE | STGM_DELETEONRELEASE, 0,
                          &storage);
    if (hr == S_OK)
        hr = OleCreateFromFile(&CLSID_NULL, L"C:\\OLEPIC\\PIC.BMP", &IID_IOleObject, OLERENDER_DRAW, 0, 0, storage,
                               (void **)&object);
    say("create %08lx", (unsigned long)hr);
    if (hr == S_OK && object)
    {
        rest(1000);
        draw(window, object, "created");
        say("run %08lx", (unsigned long)OleRun((IUnknown *)object));
        rest(1000);
        records(object);
        draw(window, object, "running");
        hr = IOleObject_Close(object, OLECLOSE_NOSAVE);
        rest(2000);
        draw(window, object, "closed");
        IOleObject_Release(object);
    }
    if (storage)
        IStorage_Release(storage);
    OleUninitialize();
    DestroyWindow(window);
    if (changed_depth)
        ChangeDisplaySettingsA(0, 0);
    say("done");
    if (com != INVALID_HANDLE_VALUE)
        say("MEASURE_DONE");
    CloseHandle(out);
    ExitProcess(0);
}
