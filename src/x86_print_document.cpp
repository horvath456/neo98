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
// port is one the spooler serves: GDI writes a journal with a metafile per
// page into the spooler's job, and GDI32's gdiPlaySpoolStream plays it in
// SPOOL32, where the same band loop gives the driver the pages
// (docs/PRINTER-DRAWING.md). PSCRIPT.DRV asks for neither: GDI calls it
// directly.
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
    DocRecording = 0x0010, DocPage = 0x0020, DocStarted = 0x0100, DocBandedByProgram = 0x0800
};
constexpr unsigned RcBanding = 0x0002, C1EmfCompliant = 0x0008;
// DC+101h bit 2: a page call of the document failed.
constexpr unsigned DocFailed = 0x0200;
// The records of an EMF journal (segment 8, 23B8h to 2714h): a tag of three
// letters with the version byte 2, then the record's size, header included.
constexpr unsigned JournalDevmode = 0x02000005, JournalStartDoc = 0x02445453, JournalStartPage = 0x02505453,
                   JournalMetafile = 0x024d5446, JournalEndPage = 0x02504e45, JournalEndDoc = 0x02444e45;
// The first eight bytes of a journal (GDI.EXE's data segment, 3C8h; GDI32's
// gdiPlaySpoolStream checks them).
constexpr unsigned char JournalSignature[8] = {0x1a, 0x1b, 0x1b, 'S', 'p', 'o', 'o', 'l'};
void Put32(unsigned char *p, unsigned v)
{
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}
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
    // KERNEL.97 with the drive of GetTempDrive: ~EMFxxxx.TMP in the
    // temporary folder.
    const unsigned path[] = {0x104, text};
    Api("GetTempPathA", path);
    const char *folder = ReadString(text);
    const unsigned drive = folder && folder[0] ? (unsigned char)folder[0] & ~0x20u : 'C';
    PutString(text + 0x108, "EMF");
    dc.page_file[0] = 0;
    if (Win16TempFileName(drive, text + 0x108, 0, text + 0x110))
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
int Application::PrintPlayBands(PrintDc &dc, unsigned page, bool spooler)
{
    // For SPOOL32 (gdiPlaySpoolStream, flag 1 of 4E0h) the page is the
    // DC's to band: EndPage then answers 1 without NEWFRAME (DC+101h bit 8),
    // the DC is inside a document call throughout, and the abort procedure
    // is GDI's own, which never aborts, and none afterwards.
    if (spooler)
    {
        dc.document |= DocBandedByProgram;
        dc.abort_procedure = 0;
        dc.in_call = true;
    }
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
        dc.in_call = spooler;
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
    if (spooler)
    {
        dc.abort_procedure = 0;
        dc.in_call = false;
    }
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
    const unsigned mode = PrintDocumentMode(dc, fwtype, datatype, output);
    dc.document = mode;
    // EMF spooling (segment 8, 0D91h): GDI writes the journal instead of
    // Control(STARTDOC); the driver gets the document only in SPOOL32.
    if (mode & DocEmf)
    {
        const int result = PrintSpoolStartDoc(dc, name, output);
        if (result > 0)
        {
            dc.document |= DocStarted;
            return 1;
        }
        return result;
    }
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
    // An EMF document starts the page in the journal first (24F6h).
    if (dc.document & DocEmf)
    {
        dc.in_call = true;
        const int started = PrintSpoolStartPage(dc);
        dc.in_call = false;
        if (started < 0)
        {
            dc.document |= DocFailed;
            return started;
        }
    }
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
    if (dc.document & DocBandedByProgram)
        result = 1;
    else if (dc.document & DocEmf)
    {
        result = PrintSpoolEndPage(dc);
        if (result < 0)
            dc.document |= DocFailed;
    }
    else if (dc.document & DocRecording)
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
    dc.document &= ~(DocPage | DocBandedByProgram);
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
    const int result = (dc.document & DocEmf) ? PrintSpoolEndDoc(dc) : PrintControl(dc, EscEndDoc, 0, 0);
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
    if (dc.document & DocEmf)
    {
        dc.in_call = true;
        const int result = PrintSpoolAbortDoc(dc);
        dc.in_call = false;
        dc.document = 0;
        return result;
    }
    if (dc.document & DocRecording)
        PrintDropPage(dc);
    dc.in_call = true;
    const int result = PrintControl(dc, EscAbortDoc, 0, 0);
    dc.in_call = false;
    dc.document = 0;
    return result;
}

// ResetDC of a printer DC, GDI.EXE: not inside a page, and only with a
// driver that knows RESETDEVICE. A new DC is made for the device with the
// new DEVMODE, Control(RESETDEVICE, old PDEVICE) hands it the job,
// Control(SETABORTPROC) gives it the program's handle, the document bits and
// the abort procedure move over, and the two DCs trade places: the program's
// handle has a new DC with its defaults (MM_TEXT, the default font) and the
// new page size, the old one is deleted (measured with PSCRIPT and the
// text-only printer, tools/print_jobs_fixture.c).
unsigned Application::PrinterResetDc(PrintDc &dc, unsigned devmode)
{
    if (dc.document & DocPage)
        return 0;
    Win16Word(dc.scratch.memory + 0x1f0, 0x80);
    if (PrintControl(dc, EscQueryEscSupport, dc.scratch.Far(0x1f0), 0) <= 0)
        return 0;
    const unsigned text = Allocate(0x200);
    if (!text)
        return 0;
    PutString(text, dc.driver->name);
    PutString(text + 0x40, dc.device);
    PutString(text + 0x80, dc.port);
    const unsigned fresh = PrinterCreateDC(text, text + 0x40, dc.port[0] ? text + 0x80 : 0, devmode, false);
    Free(text);
    PrintDc *other = fresh ? PrintFind(fresh) : nullptr;
    if (!other)
        return 0;
    if (PrintControl(*other, 0x80, dc.pdevice.Far(), 0) <= 0)
    {
        PrinterDeleteDC(fresh);
        return 0;
    }
    const unsigned hdc = dc.hdc;
    Win16Word(other->scratch.memory, hdc & 0xffff);
    PrintControl(*other, EscSetAbortProc, other->scratch.Far(0), 0);
    other->abort_procedure = dc.abort_procedure;
    other->job = dc.job;
    // In an EMF document the new DC writes its DEVMODE before its first
    // page and numbers its pages from 0 again; the job keeps the DC it was
    // opened with, so the abort procedure is not called any more (measured,
    // tools/print_jobs_fixture.c part spool).
    if (dc.document & DocEmf)
    {
        other->devmode_changed = true;
        PrintJobKeepDc(dc.job, fresh);
    }
    other->document = dc.document & (DocBanding | DocEmf | DocEmfOutput | DocAppBanding | DocStarted);
    dc.document = 0;
    dc.job = 0;
    if (!Gdi::SwapDeviceContexts(hdc, fresh))
    {
        PrinterDeleteDC(fresh);
        return 0;
    }
    other->hdc = hdc;
    dc.hdc = fresh;
    PrinterDeleteDC(fresh);
    return hdc;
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
        return PrinterResetDc(*dc, a[1]);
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
    case EscNextBand:
    {
        // GDI.EXE's NEXTBAND for a program that bands itself (DI_APPBANDING):
        // only inside a page; the driver names the band and the scaling
        // shifts, the band shifted by them becomes the visible region, and an
        // empty band ends the page: the shifts go back to zero and the next
        // band of the next page starts on a DC reset to its saved state. GDI32
        // turns the four WORDs into the program's RECT (measured: PSCRIPT
        // gives the whole sheet, then an empty band; the text-only printer its
        // page, then an empty band with the answer 2).
        if (!(dc->document & DocPage) || !(dc->document & DocStarted))
        {
            dc->in_call = false;
            return ~0u;
        }
        // The page is the program's to band: EndPage answers 1 without
        // NEWFRAME (DC+101h bit 8).
        dc->document |= DocBandedByProgram;
        const unsigned shifts = 0x1d0, band = 0x1d8;
        Write32(dc->scratch.memory + shifts, 0);
        for (unsigned i = 0; i < 8; i += 2)
            Win16Word(dc->scratch.memory + band + i, 0);
        result = PrintControl(*dc, EscNextBand, dc->scratch.Far(shifts), dc->scratch.Far(band));
        if (result <= 0)
            break;
        if (dc->band_reset)
        {
            PrintResetDc(*dc);
            dc->band_reset = false;
        }
        int rect[4];
        for (unsigned i = 0; i < 4; ++i)
            rect[i] = short(Win16Word(dc->scratch.memory + band + i * 2));
        if (rect[2] && rect[3])
        {
            const unsigned shift_x = Win16Word(dc->scratch.memory + shifts) & 31,
                           shift_y = Win16Word(dc->scratch.memory + shifts + 2) & 31;
            dc->band[0] = rect[0] >> shift_x;
            dc->band[1] = rect[1] >> shift_y;
            dc->band[2] = rect[2] >> shift_x;
            dc->band[3] = rect[3] >> shift_y;
            dc->band_active = true;
        }
        else
        {
            dc->band_active = false;
            dc->band_reset = true;
        }
        if (out)
            for (unsigned i = 0; i < 4; ++i)
                Write32(out + i * 4, unsigned(rect[i]));
        break;
    }
    case EscPassThrough:
    {
        // While the page of a banding printer records, GDI.EXE takes
        // PASSTHROUGH with data into the page's metafile and answers 1; the
        // bytes do not reach the printer's output (measured with the
        // text-only printer).
        if ((dc->document & DocRecording) && in)
        {
            result = 1;
            break;
        }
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
    {
        // GDI32 refuses these for an image of version 4.00 and later before
        // they get here; an older image takes the document path.
        dc->in_call = false;
        char text[160];
        snprintf(text, sizeof text, "Escape %u of a program for Windows 3.x on a printer DC is not built yet", escape);
        Fail(text);
        return 0;
    }
    default:
    {
        // Every other escape goes to the driver's Control with the caller's
        // buffers as they are (GDI.EXE passes them on): the strings of
        // GETTECHNOLOGY, the EXTTEXTMETRIC of GETEXTENDEDTEXTMETRICS, the
        // bins of ENUMPAPERBINS, the WORD and the bytes of POSTSCRIPT_DATA
        // and the other PostScript escapes, answered by the driver
        // (measured, tools/print_jobs_fixture.c).
        const unsigned in_far = PrintMapFlat(in), out_far = PrintMapFlat(out);
        if (escape >= 0x100 && escape <= 0xbff)
        {
            // The escapes of fonts (GETEXTENDEDTEXTMETRICS, GETPAIRKERNTABLE
            // and the others up to 0BFFh): GDI.EXE hands the driver a block of
            // its own as lpInData: its size 12h, the program's lpInData, the
            // realized font, the DRAWMODE and the TEXTXFORM; without a
            // realized font it answers 0 and the driver is not asked.
            dc->in_call = false;
            const bool font = PrintPrepare(*dc, false, false, true);
            dc->in_call = true;
            if (!font)
                result = 0;
            else
            {
                const unsigned block = dc->scratch.memory + 0x1e0;
                Win16Word(block, 0x12);
                Write32(block + 2, in_far);
                Write32(block + 6, dc->font.Far());
                Write32(block + 10, dc->drawmode.Far());
                Write32(block + 14, dc->xform.Far());
                result = PrintControl(*dc, escape, dc->scratch.Far(0x1e0), out_far);
            }
        }
        else
            result = PrintControl(*dc, escape, in_far, out_far);
        PrintUnmapFar(in_far);
        PrintUnmapFar(out_far);
        break;
    }
    }
    dc->in_call = false;
    return unsigned(result);
}
// ------------------------------------------------------- the EMF journal

// The DEVMODE record (segment 8, 2554h): the DC's whole DEVMODE, at StartDoc
// always and at StartPage when SETCOPYCOUNT changed it.
void Application::PrintSpoolDevmode(PrintDc &dc, bool always)
{
    if (!dc.full_devmode.selector || (!always && !dc.devmode_changed))
        return;
    dc.devmode_changed = false;
    const unsigned bytes = Win16Word(dc.full_devmode.memory + 0x24) + Win16Word(dc.full_devmode.memory + 0x26);
    unsigned char header[8];
    Put32(header, JournalDevmode);
    Put32(header + 4, bytes + 8);
    PrintJournal(dc.job, header, sizeof header);
    PrintJournalFrom(dc.job, dc.full_devmode.memory, bytes);
}

// StartDoc of an EMF document (segment 8, 23B8h): OpenJob with the data type
// "EMF" (an image of Windows 4.0 or later gets AddJob and writes the
// spooler's NNNNN.SPL itself), the signature, the DEVMODE record and STD:
// the offsets of the document's name (10h) and of the output after it, the
// name, and the output when the program named one. A document without a
// name is "Untitled". Any failure answers SP_ERROR.
int Application::PrintSpoolStartDoc(PrintDc &dc, unsigned name, unsigned output)
{
    const unsigned untitled = name ? 0 : Allocate(16);
    if (!name && !untitled)
        return -1;
    if (untitled)
        PutString(untitled, "Untitled");
    const unsigned title = name ? name : untitled;
    const int job = PrintOpenJob(output, title, dc.hdc, "EMF");
    auto finish = [&](int answer) {
        if (untitled)
            Free(untitled);
        return answer;
    };
    if (job <= 0 || (job & 0x8000))
        return finish(-1);
    dc.job = unsigned(job);
    PrintJournal(dc.job, JournalSignature, sizeof JournalSignature);
    PrintSpoolDevmode(dc, true);
    const char *title_text = ReadString(title);
    const unsigned title_bytes = unsigned(strlen(title_text ? title_text : "")) + 1;
    const char *output_text = output ? ReadString(output) : nullptr;
    const unsigned output_bytes = output ? unsigned(strlen(output_text ? output_text : "")) + 1 : 0;
    unsigned char header[16];
    Put32(header, JournalStartDoc);
    Put32(header + 4, 0x10 + title_bytes + output_bytes);
    Put32(header + 8, 0x10);
    Put32(header + 12, 0x10 + title_bytes);
    PrintJournal(dc.job, header, sizeof header);
    if (PrintJournalFrom(dc.job, title, title_bytes) < 0)
    {
        PrintDeleteJob(dc.job);
        dc.job = 0;
        return finish(-1);
    }
    if (output_bytes)
        PrintJournalFrom(dc.job, output, output_bytes);
    return finish(1);
}

// StartPage of an EMF document (segment 8, 24F6h): a changed DEVMODE, the
// job's STARTSPOOLPAGE, then STP with the page's number from 0 and the word
// 2. Answers what WRITESPOOL answers.
int Application::PrintSpoolStartPage(PrintDc &dc)
{
    PrintSpoolDevmode(dc, false);
    unsigned char record[16] = {};
    Put32(record, JournalStartPage);
    Put32(record + 4, sizeof record);
    record[8] = (unsigned char)dc.page_number;
    record[9] = (unsigned char)(dc.page_number >> 8);
    record[10] = 2;
    dc.page_number = (dc.page_number + 1) & 0xffff;
    PrintStartSpoolPage(dc.job);
    return PrintJournal(dc.job, record, sizeof record);
}

// EndPage of an EMF document (segment 8, 25CAh): the page's metafile is
// closed into its temporary file, which stays; FTM names the file, ENP ends
// the page, and ENDSPOOLPAGE gives the answer. SPOOL32 plays the file.
int Application::PrintSpoolEndPage(PrintDc &dc)
{
    dc.document &= ~DocRecording;
    const unsigned page = EnhancedDetach(dc.hdc);
    if (!page)
        return -1;
    const unsigned name_bytes = unsigned(strlen(dc.page_file)) + 1;
    unsigned char header[8];
    Put32(header, JournalMetafile);
    Put32(header + 4, 8 + name_bytes);
    PrintJournal(dc.job, header, sizeof header);
    PrintJournal(dc.job, dc.page_file, name_bytes);
    Put32(header, JournalEndPage);
    Put32(header + 4, 8);
    PrintJournal(dc.job, header, sizeof header);
    const int result = PrintEndSpoolPage(dc.job);
    EnhancedDelete(page);
    dc.page_file[0] = 0;
    return result;
}

// EndDoc of an EMF document (segment 8, 26D4h): END and CLOSEJOB.
int Application::PrintSpoolEndDoc(PrintDc &dc)
{
    unsigned char record[8];
    Put32(record, JournalEndDoc);
    Put32(record + 4, 8);
    PrintJournal(dc.job, record, sizeof record);
    return PrintCloseJob(dc.job);
}

// AbortDoc of an EMF document (segment 8, 2678h): a page still recording is
// ended, gdiPlaySpoolStream(NULL, NULL, journal, 0, NULL, NULL) deletes the
// page files the journal names, and DELETEJOB drops the job.
int Application::PrintSpoolAbortDoc(PrintDc &dc)
{
    if (dc.document & DocRecording)
        PrintSpoolEndPage(dc);
    char file[264];
    if (PrintSpoolFileName(dc.job, file, sizeof file))
        if (const unsigned text = Allocate(sizeof file))
        {
            PutString(text, file);
            const unsigned play[] = {0, 0, text, 0, 0, 0};
            PrintPlaySpoolStream(play);
            Free(text);
        }
    return PrintDeleteJob(dc.job);
}

// --------------------------------------------- gdiPlaySpoolStream, GDI32

// gdiPlaySpoolStream(lpPrinter, lpPort, lpData, JobId, lpcbData, hdc), the
// print processor of SPOOLSS in SPOOL32 (GDI32, 73E1h). SPOOLSS reads the
// job of an EMF document in pieces of 4 KB and hands each over with the DC
// the previous call answered, starting with none; the count comes back as
// the bytes the call took, and the rest is handed over again with more. The
// first piece starts with the signature. Without lpcbData lpData names a
// journal file, and without lpPrinter the call only deletes the page files
// the journal names (the cleanup of a cancelled job) and answers TRUE.
// After a call that played, the page files of the records it took are
// deleted (GDI32 74C0h): a page's file goes once it is printed.
unsigned Application::PrintPlaySpoolStream(const unsigned *a)
{
    const unsigned printer = a[0], port = a[1], data = a[2], job_id = a[3], count_slot = a[4];
    unsigned hdc = a[5];
    unsigned records = 0, end = 0xffffffffu, owned = 0, error = 0, result = 0;
    if (log && !count_slot)
    {
        char line[320];
        const char *file = data ? ReadString(data) : nullptr;
        snprintf(line, sizeof line, "PRINT journal file %s%s", file ? file : "(none)", printer ? "" : " (cleanup)");
        log(line);
    }
    bool checked = true;
    if (count_slot)
    {
        records = data;
        if (!hdc)
        {
            Write32(count_slot, Read32(count_slot) - 8);
            checked = false;
        }
    }
    else
    {
        // The file mapped as a whole; here read into a block of its size.
        const unsigned scratch = Allocate(8);
        const unsigned open[] = {data, 0x80000000u, 1, 0, 3, 0, 0};
        const unsigned file = data && scratch ? Api("CreateFileA", open) : ~0u;
        if (file == ~0u)
        {
            if (scratch)
                Free(scratch);
            return 0;
        }
        const unsigned query[] = {file, 0};
        const unsigned size = Api("GetFileSize", query);
        owned = size && size != ~0u ? Allocate(size) : 0;
        bool ok = false;
        if (owned)
        {
            const unsigned read[] = {file, owned, size, scratch, 0};
            ok = Api("ReadFile", read) && Read32(scratch) == size;
        }
        const unsigned close[] = {file};
        Api("CloseHandle", close);
        Free(scratch);
        if (!ok)
        {
            if (owned)
                Free(owned);
            return 0;
        }
        records = owned;
        end = owned + size;
        checked = false;
    }
    if (!checked)
    {
        unsigned char signature[8] = {};
        if (!Read(records, signature, sizeof signature) || memcmp(signature, JournalSignature, sizeof signature))
        {
            error = 13;
            goto done;
        }
        records += 8;
    }
    if (printer)
    {
        result = unsigned(PrintPlayJournal(printer, port, job_id, records, count_slot, hdc));
        if (!result)
            error = last_error;
    }
    else if (hdc)
    {
        const unsigned args[] = {hdc};
        Api("AbortDoc", args);
        Api("DeleteDC", args);
    }
    if (count_slot)
        end = records + Read32(count_slot);
    if (!printer || result)
    {
        // The page files of the records the call took go: a page's file
        // once the page is played, or all the journal names.
        for (unsigned p = records; p + 8 <= end;)
        {
            const unsigned tag = Read32(p), size = Read32(p + 4);
            if (tag == JournalEndDoc)
                break;
            if (tag == JournalMetafile)
            {
                const unsigned remove[] = {p + 8};
                Api("DeleteFileA", remove);
            }
            if (size < 8)
                break;
            p += size;
        }
    }
done:
    if (count_slot && !a[5])
        Write32(count_slot, Read32(count_slot) + 8);
    if (owned)
        Free(owned);
    if (!printer)
        return 1;
    if (!result && error)
        last_error = error;
    return result;
}

// The records of one call (GDI32, 7587h): STD makes the DC (CreateDC with
// the printer's name and the DEVMODE record of the same call), gives it the
// job (SetDCInfo index 3) and starts a document with fwType 30001h, which
// bands in this process and writes into the job; STP and ENP are StartPage
// and EndPage, FTM plays the page's metafile band by band (4E0h with flag
// 1), END ends the document and deletes the DC. A call ends after ENP, after
// END, at a record that does not fit, or at a failure, which aborts the
// document and deletes the page file of the record. Answers the DC, or 0.
int Application::PrintPlayJournal(unsigned printer, unsigned port, unsigned job_id, unsigned p, unsigned count_slot,
                                  unsigned &hdc)
{
    int ok = 1;
    unsigned devmode = 0, metafile = 0;
    unsigned end = 0xffffffffu;
    if (count_slot)
    {
        end = p + Read32(count_slot);
        Write32(count_slot, 0);
    }
    for (;;)
    {
        if (end < p + 8)
            break;
        const unsigned size = Read32(p + 4);
        if (size < 8 || p + size > end)
            break;
        const unsigned tag = Read32(p);
        if (log)
        {
            const char name[4] = {char(tag), char(tag >> 8), char(tag >> 16), 0};
            const char *text = tag == JournalMetafile ? ReadString(p + 8) : nullptr;
            char line[320];
            snprintf(line, sizeof line, "PRINT journal %s %u%s%s", tag == JournalDevmode ? "DEVMODE" : name, size,
                     text ? " " : "", text ? text : "");
            log(line);
        }
        switch (tag)
        {
        case JournalDevmode:
            if (hdc)
            {
                const unsigned args[] = {hdc, p + 8};
                Api("ResetDCA", args);
            }
            else
                devmode = p + 8;
            break;
        case JournalEndDoc:
        {
            const unsigned args[] = {hdc};
            ok = int(Api("EndDoc", args));
            Api("DeleteDC", args);
            break;
        }
        case JournalStartDoc:
        {
            const unsigned create[] = {0, printer, 0, devmode};
            hdc = Api("CreateDCA", create);
            if (!hdc)
            {
                ok = 0;
                break;
            }
            if (PrintDc *dc = PrintFind(hdc))
                dc->spool_job_id = job_id;
            const unsigned info = Allocate(0x14);
            if (!info)
            {
                ok = 0;
                break;
            }
            const unsigned values[5] = {0x14, p + Read32(p + 8), port, 0, 0x30001};
            Store(info, values, sizeof values);
            const unsigned args[] = {hdc, info};
            ok = int(Api("StartDocA", args));
            Free(info);
            break;
        }
        case JournalMetafile:
        {
            metafile = EnhancedOpenFile(p + 8);
            if (!metafile)
            {
                last_error = 13;
                ok = 0;
                break;
            }
            PrintDc *dc = PrintFind(hdc);
            ok = dc ? short(PrintPlayBands(*dc, metafile, true)) : 0;
            const unsigned drop[] = {metafile};
            GdiApi("DeleteEnhMetaFile", drop);
            metafile = 0;
            break;
        }
        case JournalEndPage:
        {
            const unsigned args[] = {hdc};
            ok = int(Api("EndPage", args));
            break;
        }
        case JournalStartPage:
        {
            const unsigned args[] = {hdc};
            ok = int(Api("StartPage", args));
            break;
        }
        default:
            ok = 0;
            break;
        }
        if (count_slot)
        {
            Write32(count_slot, Read32(count_slot) + size);
            if (tag == JournalEndPage)
                break;
        }
        if (ok <= 0 || tag == JournalEndDoc)
            break;
        p += size;
        if (end == p)
            break;
    }
    if (ok > 0)
        return int(hdc);
    const unsigned error = last_error;
    if (hdc)
    {
        const unsigned args[] = {hdc};
        Api("AbortDoc", args);
        Api("DeleteDC", args);
    }
    if (metafile)
    {
        const unsigned drop[] = {metafile};
        GdiApi("DeleteEnhMetaFile", drop);
    }
    if (end >= p + 8 && Read32(p) == JournalMetafile)
    {
        const unsigned remove[] = {p + 8};
        Api("DeleteFileA", remove);
    }
    last_error = error;
    return 0;
}
} // namespace X86
