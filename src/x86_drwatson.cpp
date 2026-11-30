// SPDX-License-Identifier: GPL-2.0-or-later
// \\.\DRWATSON.VXD, the VxD of Dr. Watson (DRWATSON.EXE). The program writes
// it from its resources (type 20) into the system folder, opens it and ends
// at once when that fails; with it, it sits in the tray and keeps a log of
// the faults of programs (C:\WINDOWS\DRWATSON\WATSONxx.WLG).
//
// What the VxD does, read in its code and measured in Windows 98 SE
// (tools/shell_walk_fixture.c): DeviceIoControl with
//   1  registers the caller: 18h bytes in (the window, three addresses in
//      KERNEL, GetCommandLineA, UnhandledExceptionFilter), 8 bytes out (the
//      linear address of the system VM's memory and the first DDB of VMM);
//      one caller at a time, a second gets ERROR_BUSY;
//   2  and the closing of the handle end the registration;
//   3  frees a fault record (4 bytes in, the record);
//   4  answers VXDLDR's list of the dynamically loaded VxDs (4 bytes out);
//   5  answers the linear base of a selector (4 bytes in and out), FFFFFFFFh
//      for one that is not;
// all with no bytes counted as returned. When a program faults, the VxD
// takes ECh bytes of its heap: 0Ch bytes of KERNEL32's frame (A8h, the
// number of the processor's exception, 0), the CONTEXT of the thread (CCh
// bytes), the process, the thread, the selector of the thread's TIB, the
// program's command line and its EXCEPTION_RECORD, and posts WM_USER+1 with
// it to the window. Dr. Watson then
// shows its own box in place of Windows' (KERNEL32's template and text, the
// program's command line as caption, "Details..."), writes its log and frees
// the record; the program's box goes unseen (measured: the screen shows Dr.
// Watson's box only).
//
// Here the VxD has nothing of VMM to hand out: the addresses of rule 1 and
// the list of rule 4 are 0, so Dr. Watson's lists of the kernel's drivers
// stay empty. The fault box of a program (src/x86_fault_box.inc) gives the
// record to the registered window instead of showing Windows' box (below).
#include "x86_app.h"
#include <stdio.h>
#include <string.h>
namespace X86
{
namespace
{
// The registration: one for the machine, as in the VxD.
struct DrWatsonRegistration
{
    unsigned hwnd = 0, process = 0;
    // The TIB of the thread of the last fault and its FS: rule 5 answers
    // its base, from which Dr. Watson reads the TIB.
    unsigned fault_fs = 0, fault_tib = 0;
} drwatson;
constexpr unsigned DrWatsonRecordBytes = 0xec, DrWatsonContextBytes = 0xcc;
} // namespace

bool Application::DrWatsonVxdOpen()
{
    unsigned handle = 0, status = 0;
    if (files.Open("C:\\WINDOWS\\SYSTEM\\DRWATSON.VXD", 1, 1, 3, 0, handle, status)) return false;
    files.Close(handle);
    return true;
}

unsigned Application::DrWatsonVxdControl(const unsigned *a)
{
    // a: handle, code, in, in bytes, out, out bytes, returned, overlapped
    const unsigned code = a[1], in = a[2], in_bytes = a[3], out = a[4], out_bytes = a[5];
    if (a[6] && virtual_memory.Access(a[6], 4, true)) Write32(a[6], 0);
    switch (code)
    {
    case 0: // DIOC_OPEN
        return 0;
    case 1:
    {
        if (in_bytes != 0x18 || out_bytes != 8 || !virtual_memory.Access(in, 0x18, false) ||
            !virtual_memory.Access(out, 8, true))
            return 87;
        if (drwatson.process && drwatson.process != process_id && User::ProcessContextOf(drwatson.process))
            return 0xaa; // ERROR_BUSY
        drwatson.hwnd = Read32(in);
        drwatson.process = process_id;
        Write32(out, 0);
        Write32(out + 4, 0);
        if (log)
        {
            char line[80];
            snprintf(line, sizeof line, "DRWATSON registered window=%x", drwatson.hwnd);
            log(line);
        }
        return 0;
    }
    case 2:
    case 0xffffffffu: // DIOC_CLOSEHANDLE
        DrWatsonRelease();
        return 0;
    case 3:
        if (in_bytes != 4 || !virtual_memory.Access(in, 4, false)) return 87;
        if (const unsigned record = Read32(in)) Free(record);
        return 0;
    case 4:
        if (out_bytes != 4 || !virtual_memory.Access(out, 4, true)) return 87;
        Write32(out, 0);
        return 0;
    case 5:
    {
        if (in_bytes != 4 || out_bytes != 4 || !virtual_memory.Access(in, 4, false) ||
            !virtual_memory.Access(out, 4, true))
            return 87;
        const unsigned selector = Read32(in) & 0xffff;
        unsigned base = 0xffffffffu;
        if (selector && selector == drwatson.fault_fs) base = drwatson.fault_tib;
        else if (win16.state && selector) base = Win16Linear(selector, 0);
        Write32(out, base ? base : 0xffffffffu);
        return 0;
    }
    default:
        return 50;
    }
}

void Application::DrWatsonRelease()
{
    if (drwatson.process == process_id) drwatson = {};
}

// The fault of a program of this process while Dr. Watson listens: the
// record to its window, the text of the fault (KERNEL32's string 104) to its
// box, then wait until the box is gone. False leaves the fault to the box of
// KERNEL32.
bool Application::DrWatsonFault(unsigned code, const unsigned *context, unsigned exception_record, const char *text)
{
    if (!drwatson.process || drwatson.process == process_id || !User::IsWindow(drwatson.hwnd)) return false;
    auto *doctor = static_cast<Application *>(User::ProcessContextOf(drwatson.process));
    if (!doctor || doctor->state == Failed || doctor->state == Exited) return false;
    // The processor's exception behind the code: a page fault for an
    // access violation, a general protection fault for a privileged
    // instruction, the divide error, the invalid opcode, the breakpoint.
    const unsigned number = code == 0xc0000094u ? 0 : code == 0x80000003u ? 3 : code == 0xc000001du ? 6
                          : code == 0xc0000096u ? 13 : code == 0xc0000005u || code == 0xc00000fdu ? 14 : 13;
    unsigned record[DrWatsonRecordBytes / 4] = {};
    record[0] = 0xa8;
    record[1] = number;
    memcpy(record + 3, context, DrWatsonContextBytes);
    record[0xd8 / 4] = process_id;
    record[0xdc / 4] = ThreadId();
    record[0xe0 / 4] = context[36] & 0xffff; // FS, the thread's TIB
    record[0xe8 / 4] = exception_record;     // in the program's memory
    drwatson.fault_fs = context[36] & 0xffff;
    drwatson.fault_tib = Teb();
    // The command line: on Windows 98 a pointer into the shared memory
    // where KERNEL32 keeps it, here a copy in Dr. Watson's memory.
    const unsigned block = doctor->Allocate(DrWatsonRecordBytes + 1024);
    if (!block) return false;
    {
        const unsigned line = Api("GetCommandLineA", nullptr);
        char text[1024] = {};
        for (unsigned i = 0; line && i + 1 < sizeof text; ++i)
        {
            unsigned char c = 0;
            if (!virtual_memory.Access(line + i, 1, false) || !Read(line + i, &c, 1) || !c) break;
            text[i] = (char)c;
        }
        doctor->Store(block + DrWatsonRecordBytes, text, sizeof text);
        record[0xe4 / 4] = block + DrWatsonRecordBytes;
    }
    doctor->Store(block, record, sizeof record);
    if (log)
    {
        char line[96];
        snprintf(line, sizeof line, "DRWATSON fault %08x record=%x window=%x", code, block, drwatson.hwnd);
        log(line);
    }
    User::PostMessage(drwatson.hwnd, 0x401, 0, block);
    // Dr. Watson's box for the fault: a visible dialog of its process with
    // the static 3 of KERNEL32's template. On Windows 98 Dr. Watson finds
    // KERNEL32's box (a topmost dialog of the process Toolhelp names
    // KERNEL32.DLL), copies the text of its static 3 into its own, hides it
    // and enables its own Close. Here the box of KERNEL32 is never shown
    // while Dr. Watson listens, and the program hands the text over itself.
    // Without Dr. Watson's box within ten seconds the fault goes on to the
    // box of KERNEL32; once its box is gone, the program ends as after
    // Close.
    const unsigned doctor_process = drwatson.process;
    auto find = [&]() -> unsigned {
        for (unsigned h = User::GetWindow(User::GetDesktopWindow(), 5); h; h = User::GetWindow(h, 2))
            if (User::WindowProcess(h) == doctor_process && User::IsVisible(h) && User::GetDlgItem(h, 3)) return h;
        return 0;
    };
    unsigned box = 0;
    const unsigned length = unsigned(strlen(text));
    const unsigned copy = Allocate(length + 1 > 64 ? length + 1 : 64);
    if (copy) Store(copy, text, length + 1);
    for (unsigned waited = 0; state != Failed && state != Exited; waited += 100)
    {
        const unsigned now = User::ProcessContextOf(doctor_process) ? find() : 0;
        if (now)
        {
            // Dr. Watson shows its progress in the static while it collects
            // and empties it afterwards; Windows' text goes back each time,
            // as Dr. Watson copies it whenever its box is activated.
            const unsigned item[] = {now, 3};
            const unsigned label = Api("GetDlgItem", item);
            const unsigned ask[] = {label, 0x0e, 0, 0}; // WM_GETTEXTLENGTH
            if (copy && label && !Api("SendMessageA", ask))
            {
                const unsigned set[] = {label, 0x0c, 0, copy}; // WM_SETTEXT
                Api("SendMessageA", set);
            }
            if (!box)
            {
                const unsigned button[] = {now, 1};
                const unsigned close[] = {Api("GetDlgItem", button), 1};
                Api("EnableWindow", close);
                User::PostMessage(now, 0x8064, 0, 0);
            }
            box = now;
        }
        else if (box || waited >= 10000)
            break;
        const unsigned ms = 100;
        Api("Sleep", &ms);
    }
    if (copy) Free(copy);
    return box != 0;
}
} // namespace X86
