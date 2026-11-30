// SPDX-License-Identifier: GPL-2.0-or-later
// The document of a printer DC: StartDoc, StartPage, EndPage, EndDoc,
// AbortDoc, SetAbortProc and Escape on a DC whose device is a 16-bit printer
// driver. GDI.EXE turns each of them into a Control call of the driver; the driver
// writes its output through the job API of src/x86_print_spool.cpp.
// A driver whose GDIINFO asks for banding (dpRaster & RC_BANDING, the
// universal driver UNIDRV and its minidrivers such as TTY.DRV) makes GDI
// record each page into an enhanced metafile on the printer DC and play it
// back band by band at EndPage: Control(NEXTBAND) names a band, GDI makes it
// the visible region and plays the page into it (segment 8, 4E0h). A printer
// whose spool data type is EMF hands the pages to the spooler instead when the
// port is one the spooler serves; Neo98 bands those in the program, as Windows
// 98 does with the spool setting RAW. PSCRIPT.DRV asks for neither: GDI
// calls it directly.
#include "x86_print.h"
#include "gdi.h"
#include <stdio.h>
#include <string.h>
namespace X86
{
using namespace Print;
namespace
{
// The escapes of the document (GDI escape numbers).
enum : unsigned
{
    EscNewFrame = 1, EscAbortDoc = 2, EscNextBand = 3, EscQueryEscSupport = 8, EscSetAbortProc = 9,
    EscStartDoc = 10, EscEndDoc = 11, EscGetPhysPageSize = 12, EscGetPrintingOffset = 13,
    EscGetScalingFactor = 14, EscPassThrough = 19
};
// The document bits of GDI's DC+100h: RC_BANDING and EMF spooling, the
// program bands itself (DI_APPBANDING), the page records into a metafile, a
// page open, the document started; DC+100h bit 1000h, the printer spools EMF.
enum : unsigned
{
    DocBanding = 0x0001, DocEmf = 0x0002, DocEmfOutput = 0x0004, DocAppBanding = 0x0008,
    DocRecording = 0x0010, DocPage = 0x0020, DocStarted = 0x0100
};
constexpr unsigned RcBanding = 0x0002, C1EmfCompliant = 0x0008;
} // namespace

// MapLS for the flat thunks of GDI32 (SMapLS_IP_EBP_n): a selector whose base
// is the flat address, so the 16-bit driver reads and writes the caller's
// memory itself. NULL stays NULL.
unsigned Application::PrintMapFlat(unsigned flat)
{
    if (!flat || !Win16HostedReady())
        return 0;
    const unsigned selector = Win16Segment(flat, 0xffff, false, false);
    return selector ? selector << 16 : 0;
}
void Application::PrintUnmapFar(unsigned far)
{
    if (far)
        Win16FreeSelector(far >> 16);
}

// Control(lpPDevice, wFunction, lpInData, lpOutData), DDI ordinal 3.
int Application::PrintControl(PrintDc &dc, unsigned escape, unsigned in_far, unsigned out_far)
{
    bool ok = false;
    const unsigned push[] = {dc.pdevice.selector, 0, escape, in_far >> 16, in_far & 0xffff, out_far >> 16,
                             out_far & 0xffff};
    const int result = short(PrintCall(*dc.driver, DdiControl, push, 7, ok) & 0xffff);
    return ok ? result : -1;
}

// GDI: the document bits of StartDoc (segment 8, 113Ah). DI_APPBANDING
// of fwType, RC_BANDING of the driver, and EMF spooling when the printer's
// data type is EMF, the output is a port the spooler serves (not FILE: and
// not a file, 146Ah), fwType has neither DI_ROPS_READ_DESTINATION nor GDI's
// own bits, the driver is C1_EMF_COMPLIANT, and a program for Windows 3.10 or
// older is not one that scales (Control(GETSCALINGFACTOR) nonzero). A
// datatype of DOCINFO other than "EMF" marks fwType with 20000h.
unsigned Application::PrintDocumentMode(PrintDc &dc, unsigned fwtype, unsigned datatype, unsigned output)
{
    unsigned char info[0x70] = {};
    Read(dc.gdiinfo.memory, info, sizeof info);
    const unsigned raster = info[0x26] | info[0x27] << 8, caps1 = info[0x5e] | info[0x5f] << 8;
    if (datatype)
    {
        const char *type = ReadString(datatype);
        if (!type || strlen(type) != 3 || (type[0] | 0x20) != 'e' || (type[1] | 0x20) != 'm' ||
            (type[2] | 0x20) != 'f')
            fwtype |= 0x20000;
    }
    unsigned mode = 0;
    if (fwtype & 1)
        mode |= DocAppBanding;
    else if (raster & RcBanding)
        mode |= DocBanding;
    if (fwtype & 0x10000)
        mode |= DocEmfOutput;
    if (!dc.emf_datatype || (fwtype & 0x30002))
        return mode;
    const char *port = output ? ReadString(output) : nullptr;
    if (PrintClassifyPort(port && *port ? port : dc.port) != 0 || !(caps1 & C1EmfCompliant))
        return mode;
    mode |= DocEmf;
    if (ExpectedWindowsVersion() <= 0x30a)
    {
        Write32(dc.scratch.memory + 0x1f0, 0);
        if (PrintControl(dc, EscGetScalingFactor, 0, dc.scratch.Far(0x1f0)) > 0 && Read32(dc.scratch.memory + 0x1f0))
            mode &= ~DocEmf;
    }
    return mode;
}

// RestoreDC(hdc, 0) and SaveDC(hdc) of GDI (segment 1, 34CEh and 2C5Ah): the
// DC goes back to the state it had when CreateDC saved it once, and is saved
// again. StartPage does this on a banding DC, between bands, and EndPage for
// a program of Windows 3.10 or older.
void Application::PrintResetDc(PrintDc &dc)
{
    const unsigned restore[] = {dc.hdc, 1}, save[] = {dc.hdc};
    GdiApi("RestoreDC", restore);
    GdiApi("SaveDC", save);
}

// GDI, segment 8, 1336h: the page records into an enhanced metafile in a
// temporary file, made with the printer DC as reference device and the page
// as frame (100 * dpHorzSize by 100 * dpVertSize hundredths of a millimetre).
bool Application::PrintRecordPage(PrintDc &dc)
{
    const unsigned text = Allocate(0x220);
    if (!text)
        return false;
    const unsigned path[] = {0x104, text};
    Api("GetTempPathA", path);
    PutString(text + 0x108, "EMF");
    const unsigned name[] = {text, text + 0x108, 0, text + 0x110};
    dc.page_file[0] = 0;
    if (Api("GetTempFileNameA", name))
        snprintf(dc.page_file, sizeof dc.page_file, "%s", ReadString(text + 0x110));
    Free(text);
    unsigned char info[8] = {};
    Read(dc.gdiinfo.memory, info, sizeof info);
    const int frame[4] = {0, 0, 100 * short(info[4] | info[5] << 8), 100 * short(info[6] | info[7] << 8)};
    if (!EnhancedAttach(dc.hdc, dc.page_file[0] ? dc.page_file : nullptr, frame))
        return false;
    dc.document |= DocRecording;
    return true;
}

// True while the page of a banding printer DC records: GDI32's drawing calls
// and USER's text and fills go into the page's metafile, not to the driver.
bool Application::PrintRecording(unsigned hdc)
{
    PrintDc *dc = PrintFind(hdc);
    return dc && (dc->document & DocRecording) && EnhancedAttached(hdc);
}

// The end of a recorded page without playing it.
void Application::PrintDropPage(PrintDc &dc)
{
    if (const unsigned page = EnhancedDetach(dc.hdc))
        EnhancedDelete(page);
    if (dc.page_file[0])
    {
        if (const unsigned text = Allocate(0x110))
        {
            PutString(text, dc.page_file);
            Api("DeleteFileA", &text);
            Free(text);
        }
        dc.page_file[0] = 0;
    }
    dc.document &= ~DocRecording;
}

// GDI, segment 8, 4E0h: the page plays back band by band. The DC is reset,
// Control(NEXTBAND) gives a band and the driver's scaling shifts of the
// graphics resolution; GDI intersects the visible region with the band shifted
// down by them and plays the page's metafile into the whole page
// (0, 0, dpHorzRes, dpVertRes); then the DC is reset for the next band. An
// empty band ends the page. A playback that fails keeps its error, and EndPage
// then answers -1 with it.
int Application::PrintPlayBands(PrintDc &dc, unsigned page)
{
    unsigned char info[0x0c] = {};
    Read(dc.gdiinfo.memory, info, sizeof info);
    const unsigned bounds = dc.scratch.memory + 0x1c0, shifts = 0x1d0, band = 0x1d8;
    Write32(bounds, 0);
    Write32(bounds + 4, 0);
    Write32(bounds + 8, unsigned(int(short(info[8] | info[9] << 8))));
    Write32(bounds + 12, unsigned(int(short(info[10] | info[11] << 8))));
    Write32(dc.scratch.memory + shifts, 0);
    unsigned error = 0;
    int result = -1;
    PrintResetDc(dc);
    for (;;)
    {
        for (unsigned i = 0; i < 8; i += 2)
            Win16Word(dc.scratch.memory + band + i, 0);
        dc.in_call = true;
        result = PrintControl(dc, EscNextBand, dc.scratch.Far(shifts), dc.scratch.Far(band));
        dc.in_call = false;
        if (result <= 0)
            break;
        int rect[4];
        for (unsigned i = 0; i < 4; ++i)
            rect[i] = short(Win16Word(dc.scratch.memory + band + i * 2));
        if (!(rect[2] - rect[0]) || !(rect[3] - rect[1]))
            break;
        const unsigned shift_x = Win16Word(dc.scratch.memory + shifts) & 31,
                       shift_y = Win16Word(dc.scratch.memory + shifts + 2) & 31;
        dc.band[0] = rect[0] >> shift_x;
        dc.band[1] = rect[1] >> shift_y;
        dc.band[2] = rect[2] >> shift_x;
        dc.band[3] = rect[3] >> shift_y;
        dc.band_active = true;
        if (log)
        {
            char text[160];
            snprintf(text, sizeof text, "PRINT band %d,%d,%d,%d shift %u,%u answer %d", rect[0], rect[1], rect[2],
                     rect[3], shift_x, shift_y, result);
            log(text);
        }
        if (!error)
        {
            last_error = 0;
            emf_play_continue = true;
            if (!EnhancedPlayHandle(dc.hdc, page, bounds))
                error = last_error;
            emf_play_continue = false;
        }
        dc.band_active = false;
        if (state == Failed || state == Exited)
            break;
        PrintResetDc(dc);
    }
    Write32(dc.scratch.memory + shifts, 0);
    if (result > 0 && error)
    {
        last_error = error;
        return -1;
    }
    return result;
}

// StartDoc, GDI with the core, and the conversion of GDI32

int Application::PrinterStartDoc(PrintDc &dc, unsigned docinfo)
{
    if (dc.document & DocStarted)
        return -1;
    // a DOCINFOA of 14h bytes carries name, output, datatype and
    // fwType; any other size only name and output. then keeps name and
    // output and clears the rest.
    unsigned name = 0, output = 0, datatype = 0, fwtype = 0;
    if (docinfo)
    {
        const unsigned size = Read32(docinfo);
        name = Read32(docinfo + 4);
        output = Read32(docinfo + 8);
        if (size == 0x14)
        {
            datatype = Read32(docinfo + 0xc);
            fwtype = Read32(docinfo + 0x10);
        }
    }
    unsigned mode = PrintDocumentMode(dc, fwtype, datatype, output);
    if (mode & DocAppBanding)
    {
        Fail("StartDoc with DI_APPBANDING (the program bands through NEXTBAND) is not built yet");
        return -1;
    }
    // EMF spooling (GDI, segment 8, 23B8h and on): the pages go to the
    // spooler as metafiles, which it plays into the printer in SPOOL32. Neo98
    // bands them in the program and spools what the driver writes, as Windows
    // 98 does when the printer's spool format is RAW.
    mode &= ~(DocEmf | DocEmfOutput);
    dc.document = mode;
    const unsigned name_far = PrintMapFlat(name), output_far = PrintMapFlat(output);
    // DOCINFO of 16 bits in the scratch block: cbSize 12h, the two far
    // pointers, no datatype, no fwType.
    const unsigned info = dc.scratch.memory + 0x100;
    Win16Word(info, 0x12);
    Write32(info + 2, name_far);
    Write32(info + 6, output_far);
    Write32(info + 10, 0);
    Write32(info + 14, 0);
    unsigned char gdiinfo[2] = {};
    Read(dc.gdiinfo.memory, gdiinfo, 2);
    const unsigned version = gdiinfo[0] | gdiinfo[1] << 8;
    dc.in_call = true;
    const int result = PrintControl(dc, EscStartDoc, name_far, version > 0x300 ? dc.scratch.Far(0x100) : 0);
    dc.in_call = false;
    PrintUnmapFar(name_far);
    PrintUnmapFar(output_far);
    if (result > 0)
    {
        dc.document |= DocStarted;
        return 1;
    }
    return result;
}

// StartPage, GDI (segment 8, F6Ah): no driver call. A banding DC starts
// recording the page; for a program of Windows 4.0 it is reset to its state
// at CreateDC first, so a page begins with the default objects and mapping
// whatever the program selected before.
int Application::PrinterStartPage(PrintDc &dc)
{
    if (!(dc.document & DocStarted))
        return -1;
    if (!(dc.document & (DocAppBanding | DocRecording)) && (dc.document & (DocBanding | DocEmf)))
    {
        if (ExpectedWindowsVersion() > 0x30a)
            PrintResetDc(dc);
        if (!PrintRecordPage(dc))
            return -1;
    }
    dc.document |= DocPage;
    return 1;
}

// EndPage, GDI (segment 8, 1058h): Control(NEWFRAME), or on a banding DC
// the page's metafile played band by band, then deleted. A program of
// Windows 3.10 or older finds its DC reset afterwards.
int Application::PrinterEndPage(PrintDc &dc)
{
    if (!(dc.document & DocPage))
        return -1;
    int result = -1;
    dc.in_call = true;
    if (dc.document & DocRecording)
    {
        const unsigned page = EnhancedDetach(dc.hdc);
        dc.document &= ~DocRecording;
        if (page)
        {
            result = PrintPlayBands(dc, page);
            EnhancedDelete(page);
        }
        PrintDropPage(dc);
    }
    else
        result = PrintControl(dc, EscNewFrame, 0, 0);
    dc.in_call = false;
    dc.document &= ~DocPage;
    if (ExpectedWindowsVersion() <= 0x30a)
        PrintResetDc(dc);
    return result;
}

// EndDoc, GDI (segment 8, E5Ah): Control(ENDDOC). A page still open is
// ended for a program of Windows 3.10 or older and an error for a later one;
// a page still recording is dropped.
int Application::PrinterEndDoc(PrintDc &dc)
{
    if (!(dc.document & DocStarted))
        return -1;
    if (dc.document & DocPage)
    {
        if (ExpectedWindowsVersion() > 0x30a)
            return -1;
        PrinterEndPage(dc);
    }
    dc.in_call = true;
    const int result = PrintControl(dc, EscEndDoc, 0, 0);
    dc.in_call = false;
    if (dc.document & DocRecording)
        PrintDropPage(dc);
    dc.document = 0;
    return result;
}

// AbortDoc, GDI: the abort procedure goes, an open page is ended
// first, then Control(ABORTDOC).
int Application::PrinterAbortDoc(PrintDc &dc)
{
    if (!(dc.document & DocStarted))
        return -1;
    dc.abort_procedure = 0;
    if (dc.document & DocPage)
        PrinterEndPage(dc);
    if (dc.document & DocRecording)
        PrintDropPage(dc);
    dc.in_call = true;
    const int result = PrintControl(dc, EscAbortDoc, 0, 0);
    dc.in_call = false;
    dc.document = 0;
    return result;
}

// The document group of GDI32 for a printer DC. GDI32 turns a
// negative StartDoc answer into the Win32 error and answers SP_ERROR; the
// page and document calls hand the sign-extended word back.
unsigned Application::PrinterDocumentApi(ApiName name, const unsigned *a)
{
    PrintDc *dc = PrintFind(a[0]);
    if (!dc)
        return ~0u;
    if (API_IS(name, "SetAbortProc"))
    {
        // wraps the procedure with AllocSLCallback; Windows 98 stores it
        // at DC+D0h and answers TRUE. QUERYABORT calls it back.
        dc->abort_procedure = a[1];
        return 1;
    }
    if (dc->information)
        return ~0u;
    if (API_IS(name, "StartDocA"))
    {
        const int result = PrinterStartDoc(*dc, a[1]);
        if (result >= 0)
            return unsigned(result);
        switch (result)
        {
        case -1:
            if (!last_error)
                last_error = 87;
            break;
        case -4:
            last_error = 0x70;
            break;
        case -5:
            last_error = 8;
            break;
        case -3:
            last_error = 0x3f;
            break;
        default:
            break;
        }
        return ~0u;
    }
    if (API_IS(name, "StartPage"))
        return unsigned(PrinterStartPage(*dc));
    if (API_IS(name, "EndPage"))
        return unsigned(PrinterEndPage(*dc));
    if (API_IS(name, "EndDoc"))
        return unsigned(PrinterEndDoc(*dc));
    if (API_IS(name, "AbortDoc"))
        return unsigned(PrinterAbortDoc(*dc));
    if (API_IS(name, "ResetDCA"))
    {
        Fail("ResetDC on a printer DC (GDI, Control(RESETDEVICE)) is not built yet");
        return 0;
    }
    return ~0u;
}

// Escape and ExtEscape on a printer DC once GDI32 has let the number through
// (src/x86_gdi_device.cpp). converts the data of each escape between
// the 32-bit and the 16-bit form; GDI then calls Control with DC+FEh
// bit 10h set around it.
unsigned Application::PrinterEscape(unsigned hdc, unsigned escape, unsigned in_bytes, unsigned in,
                                    unsigned out)
{
    PrintDc *dc = PrintFind(hdc);
    if (!dc)
        return ~0u;
    const unsigned scratch = dc->scratch.memory + 0x200;
    int result = 0;
    dc->in_call = true;
    switch (escape)
    {
    case EscQueryEscSupport:
    {
        // An INT of 32 bits becomes the WORD the driver reads.
        unsigned queried = 0;
        if (!in || !Read(in, &queried, in_bytes >= 4 ? 4 : 2))
        {
            dc->in_call = false;
            return 0;
        }
        Win16Word(scratch, queried & 0xffff);
        result = PrintControl(*dc, escape, dc->scratch.Far(0x200), 0);
        break;
    }
    case EscGetPhysPageSize:
    case EscGetPrintingOffset:
    case EscGetScalingFactor:
    {
        // A POINT of two WORDs from the driver, two LONGs for the caller.
        Win16Word(scratch, 0);
        Win16Word(scratch + 2, 0);
        result = PrintControl(*dc, escape, 0, dc->scratch.Far(0x200));
        if (out)
        {
            Write32(out, unsigned(int(short(Win16Word(scratch)))));
            Write32(out + 4, unsigned(int(short(Win16Word(scratch + 2)))));
        }
        break;
    }
    case EscPassThrough:
    {
        // A WORD count and the bytes, the same in both forms.
        const unsigned in_far = PrintMapFlat(in);
        result = PrintControl(*dc, escape, in_far, 0);
        PrintUnmapFar(in_far);
        break;
    }
    case EscNewFrame:
    case EscStartDoc:
    case EscEndDoc:
    case EscAbortDoc:
    case EscSetAbortProc:
    case EscNextBand:
        // GDI32 refuses these for an image of version 4.00 and later before
        // they get here; an older image takes the document path.
    default:
    {
        dc->in_call = false;
        char text[160];
        snprintf(text, sizeof text,
                 "Escape %u on a printer DC needs the conversion of GDI32, which is not built yet", escape);
        Fail(text);
        return 0;
    }
    }
    dc->in_call = false;
    return unsigned(result);
}
} // namespace X86
