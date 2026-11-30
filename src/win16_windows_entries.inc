// SPDX-License-Identifier: GPL-2.0-or-later
// Entries of the 16-bit SHELL, USER and KEYBOARD that the 16-bit programs and
// libraries of Windows 98 itself reach (docs/WIN16-ENTRIES.md). Included by
// src/win16_shell.cpp. Each follows the code of the original module; where
// the original only hands the call to its 32-bit counterpart, so does this.
//
// SHELL   11 DragQueryFile, 12 DragFinish, 13 DragQueryPoint (Program Manager,
//         DESKCP16, MSVIDEO, RICHED); 38 FindEnvironmentString (DSKMAINT);
//         39 InternalExtractIcon (Program Manager)
// USER    295 to 298 and 317 the monitors (DESKCP16, WINOLDAP); 372
//         GetInternalIconHeader (Program Manager); 828 SystemParametersInfo32
//         (DESKCP16); 831 TranslateCharsetInfo (MAINCP16); 27 EnumProps
//         (OLESVR); 499 WNetErrorText (File Manager)
// KERNEL  403 FarSetOwner, 404 FarGetOwner (COMPOBJ); 452 LoadLibrary32, 453
//         GetProcAddress32, 486 FreeLibrary32 (DESKCP16)
// KEYBOARD 132 GetKBCodePage (DDEML)
namespace
{
// USER.EXE names a monitor by the offset of its record in its data segment:
// the first at 11A2h, the next 3Eh further. The native handles are opaque
// (src/x86_monitors.cpp); the 16-bit side gets the word of the original.
constexpr unsigned Monitor16First = 0x11a2, Monitor16Step = 0x3e, MonitorNative = 0x4d310000;
unsigned Monitor16(unsigned native)
{
    return native >= MonitorNative && native - MonitorNative < 64 ? Monitor16First + (native - MonitorNative) * Monitor16Step
                                                                  : 0;
}
unsigned MonitorNativeOf(unsigned word)
{
    return word >= Monitor16First && (word - Monitor16First) % Monitor16Step == 0
               ? MonitorNative + (word - Monitor16First) / Monitor16Step
               : 0;
}
} // namespace

// The drop handle of a 16-bit window is a global block that starts with the
// offset of its list of names: the 16-bit DROPFILESTRUCT (wSize 8, the point
// as two words, fInNonClientArea) or the 32-bit DROPFILES (pFiles, the point
// as two longs, fNC, fWide) a drop of a 32-bit program comes with; SHELL.DLL
// reads both. The names follow one after the other, the last with two zeros.
bool Application::Win16DropCall(unsigned ordinal, const Win16Frame &frame, unsigned &result, unsigned &words)
{
    switch (ordinal)
    {
    case 11: // DragQueryFile(hDrop, iFile, lpszFile, cb)
    {
        words = 5;
        const unsigned cb = frame.Word(0), buffer = frame.Pointer(1), wanted = frame.Word(3);
        auto *block = Win16GlobalBlock(frame.Word(4));
        result = 0;
        if (!block || !block->memory || block->size < 2)
            return true;
        const unsigned base = block->memory, end = base + block->size;
        unsigned at = base + Win16Word(base), index = 0;
        auto byte = [&](unsigned p) {
            unsigned char c = 0;
            if (p < end) Read(p, &c, 1);
            return unsigned(c);
        };
        // SHELL.DLL counts the names up to the one asked for; 0FFFFh asks
        // for the count.
        while ((wanted == 0xffff || index != wanted) && byte(at))
        {
            while (byte(at)) ++at;
            ++at;
            ++index;
        }
        if (wanted == 0xffff)
        {
            result = index;
            return true;
        }
        char name[260] = {};
        unsigned n = 0;
        for (unsigned p = at; byte(p) && n < sizeof name - 1; ++p) name[n++] = char(byte(p));
        // The short form of an existing file (INT 21h 7160h, CX=1, between
        // AnsiToOem and OemToAnsi); a name that is no file stays as it is.
        // The answer is the length of the name, also when cb cuts the copy.
        if (n)
            if (const unsigned scratch = Allocate(2 * 260))
            {
                Store(scratch, name, n + 1);
                const unsigned a[] = {scratch, scratch + 260, 260};
                const unsigned length = Api("GetShortPathNameA", a);
                // INT 21h 7160h answers the whole path, with its drive: "\"
                // of the drive is "C:\" (measured in Windows 98 SE).
                if (length && length < 260)
                {
                    const unsigned full[] = {scratch + 260, 260, scratch, 0};
                    const unsigned whole = Api("GetFullPathNameA", full);
                    if (whole && whole < 260) Read(scratch, name, whole + 1);
                    else Read(scratch + 260, name, length + 1);
                }
                Free(scratch);
            }
        result = strlen(name);
        if (result && cb && buffer)
        {
            const unsigned copy = result < cb - 1 ? result : cb - 1;
            Store(buffer, name, copy);
            const char zero = 0;
            Store(buffer + copy, &zero, 1);
        }
        return true;
    }
    case 12: // DragFinish(hDrop): GlobalFree of the block.
        words = 1;
        Win16GlobalFree(frame.Word(0));
        result = 0;
        return true;
    case 13: // DragQueryPoint(hDrop, lppt): TRUE when the drop was in the client area.
    {
        words = 3;
        const unsigned point = frame.Pointer(0);
        auto *block = Win16GlobalBlock(frame.Word(2));
        result = 0;
        if (!block || !block->memory || block->size < 8)
            return true;
        const unsigned base = block->memory;
        const bool small = Win16Word(base) == 8;
        if (point)
        {
            Win16Word(point, Win16Word(base + (small ? 2 : 4)));
            Win16Word(point + 2, Win16Word(base + (small ? 4 : 8)));
        }
        result = small ? Win16Word(base + 6) == 0 : (block->size >= 16 && Read32(base + 12) == 0);
        return true;
    }
    default:
        return false;
    }
}

// A drop posted or sent to a 16-bit window of another process. Windows 98
// copies the block of the drop into a global block of the 16-bit side, which
// the window frees with DragFinish, and frees the handle of the sender: a
// DROPFILES of a 32-bit program arrives whole (pFiles 14h, the point, fNC,
// fWide) in a block of its size rounded up to 32 bytes, wide names as they
// are, and the 32-bit handle is gone after PostMessage or SendMessage
// (measured, tools/windows_entries3_fixture.c). A 32-bit window gets a copy
// too, of the size rounded up to 32 bytes: a posted drop always, also to a
// window of the sender's own thread, after which the sender's handle is
// gone; a drop sent to a window of another process, the sender keeping its
// handle; a drop sent within the process is the sender's own block
// (measured, tools/shell_walk_fixture.c). Here every program is a
// process of its own, also a 16-bit one, so a drop of a 16-bit program to
// another one travels the same way. The bytes wait in the session under a
// token that stands in wParam until the receiving task reads or is sent the
// message (Win16CarriedDrop).
namespace
{
struct CarriedDrop
{
    unsigned token = 0, handle = 0, process = 0, size = 0;
    unsigned char *bytes = nullptr;
};
CarriedDrop carried_drops[16];
unsigned carried_drop_serial = 0, carried_drop_next = 0;
constexpr unsigned CarriedDropMark = 0xd2000000u;
} // namespace
unsigned Application::CarryDrop(unsigned hwnd, unsigned drop, bool sent)
{
    const unsigned process = User::WindowProcess(hwnd);
    // Windows 98 copies the block, whatever it holds, into a global block of
    // the receiving side (measured: a DROPFILESTRUCT of 16-bit and a
    // DROPFILES of 32-bit layout arrive byte for byte in a block of 128
    // bytes, and SHELL32's DragQueryFile reads both). A global block of a
    // 32-bit process is its own: the drop Explorer posts to Notepad, which
    // read it at address 0 and ended with an invalid page fault.
    const bool sixteen_bit_drop = win16.state && drop < 0x10000;
    const bool win16_window = Win16IsMark(User::Procedure(hwnd));
    if (!drop || !process)
        return drop;
    if (process == process_id && (sent || sixteen_bit_drop || win16_window))
        return drop;
    unsigned char *bytes = nullptr;
    unsigned size = 0;
    if (win16.state && drop < 0x10000)
    {
        auto *block = Win16GlobalBlock(drop);
        if (!block || !block->memory)
            return drop;
        size = block->size;
        bytes = static_cast<unsigned char *>(malloc(size ? size : 1));
        if (!bytes || !Read(block->memory, bytes, size))
        {
            free(bytes);
            return drop;
        }
        Win16GlobalFree(drop);
    }
    else
    {
        size = Api("GlobalSize", &drop);
        const unsigned at = size ? Api("GlobalLock", &drop) : 0;
        if (!at)
            return drop;
        bytes = static_cast<unsigned char *>(malloc(size));
        const bool read = bytes && Read(at, bytes, size);
        Api("GlobalUnlock", &drop);
        if (!read)
        {
            free(bytes);
            return drop;
        }
        // A sent drop stays the sender's to free, unless it went to a 16-bit
        // window.
        if (!sent || win16_window)
            Api("GlobalFree", &drop);
    }
    auto &slot = carried_drops[carried_drop_next++ % 16];
    free(slot.bytes);
    slot = {};
    slot.token = CarriedDropMark | (++carried_drop_serial & 0xffffff);
    slot.process = process;
    slot.size = size;
    slot.bytes = bytes;
    return slot.token;
}
// The 32-bit handle of a carried drop in the receiving process, a moveable
// block of the size the sender's had; the same handle for a message peeked
// before it is taken. Any other wParam is its own value.
unsigned Application::Win32CarriedDrop(unsigned token)
{
    if ((token & 0xff000000u) != CarriedDropMark)
        return token;
    for (auto &slot : carried_drops)
    {
        if (slot.token != token)
            continue;
        if (slot.handle || slot.process != process_id || !slot.bytes)
            return slot.handle;
        const unsigned a[] = {0x2042, (slot.size + 31) & ~31u}; // GMEM_MOVEABLE | GMEM_DDESHARE | GMEM_ZEROINIT
        const unsigned handle = Api("GlobalAlloc", a);
        const unsigned at = handle ? Api("GlobalLock", &handle) : 0;
        if (!at)
            return 0;
        Store(at, slot.bytes, slot.size);
        Api("GlobalUnlock", &handle);
        free(slot.bytes);
        slot.bytes = nullptr;
        slot.handle = handle;
        return handle;
    }
    return 0;
}
// The 16-bit handle of a carried drop in the receiving task; the same handle
// for a message peeked before it is taken. Any other wParam is its own word.
unsigned Application::Win16CarriedDrop(unsigned token)
{
    if ((token & 0xff000000u) != CarriedDropMark)
        return token & 0xffff;
    for (auto &slot : carried_drops)
    {
        if (slot.token != token)
            continue;
        if (slot.handle || slot.process != process_id || !slot.bytes)
            return slot.handle;
        const unsigned handle = Win16GlobalAlloc(2, slot.size);
        auto *block = handle ? Win16GlobalBlock(handle) : nullptr;
        if (!block || !block->memory)
            return 0;
        Store(block->memory, slot.bytes, slot.size);
        free(slot.bytes);
        slot.bytes = nullptr;
        slot.handle = handle;
        return handle;
    }
    return 0;
}

bool Application::Win16WindowsEntry(const char *module, unsigned ordinal, const Win16Frame &frame, unsigned &result,
                                    unsigned &words)
{
    const auto same = [](const char *a, const char *b) { return !strcmp(a, b); };
    if (same(module, "SHELL"))
    {
        if (ordinal >= 11 && ordinal <= 13)
            return Win16DropCall(ordinal, frame, result, words);
        if (ordinal == 38) // FindEnvironmentString(lpszName): the far pointer of the value
        {
            words = 2;
            result = 0;
            const unsigned name = frame.Pointer(0);
            const unsigned selector = win16.state->environment_selector;
            const unsigned base = selector ? Win16Linear(selector, 0) : 0;
            if (!name || !base)
                return true;
            const unsigned scratch = Allocate(0x28);
            if (!scratch)
                return true;
            auto byte = [&](unsigned offset) {
                unsigned char c = 0;
                Read(base + offset, &c, 1);
                return char(c);
            };
            // SHELL.DLL copies at most 27h characters of a name and compares
            // it with lstrcmpi (USER.471); a longer name never matches.
            for (unsigned at = 0; at < 0x8000 && byte(at);)
            {
                char entry[0x28] = {};
                unsigned n = 0;
                while (byte(at + n) && byte(at + n) != '=' && n < 0x27) entry[n] = byte(at + n), ++n;
                if (byte(at + n) == '=')
                {
                    Store(scratch, entry, sizeof entry);
                    const unsigned a[] = {scratch, name};
                    if (!Api("lstrcmpiA", a))
                    {
                        result = (selector << 16) | (at + n + 1);
                        break;
                    }
                }
                while (byte(at)) ++at;
                ++at;
            }
            Free(scratch);
            return true;
        }
        if (ordinal == 39) // InternalExtractIcon(hInst, lpszFile, nIconIndex, nIcons)
        {
            words = 5;
            const unsigned count = frame.Word(0), first = frame.Word(1), file = frame.Pointer(2),
                           instance = frame.Word(4);
            result = 0;
            if (!count)
                return true;
            // SHELL.DLL: a zero-filled fixed block of a word per icon, the
            // icons from nIconIndex on, as many as asked and the file has;
            // nIconIndex -1 puts the number of icons into the first word.
            const unsigned handle = Win16GlobalAlloc(0x40, count * 2);
            auto *block = handle ? Win16GlobalBlock(handle) : nullptr;
            if (!block)
                return true;
            const unsigned total_args[] = {instance, file, 0xffffffffu};
            const unsigned total = Api("ExtractIconA", total_args);
            if (first == 0xffff)
            {
                Win16Word(block->memory, total);
                result = handle;
                return true;
            }
            const unsigned n = total < count ? total : count;
            for (unsigned i = 0; i < n; ++i)
            {
                const unsigned a[] = {instance, file, (first + i) & 0xffff};
                const unsigned native = Api("ExtractIconA", a);
                const unsigned word = native <= 1 ? native : Win16ImageAlias(native, instance, false, 0, nullptr);
                if (native > 1 && !word)
                {
                    const unsigned destroy[] = {native};
                    Api("DestroyIcon", destroy);
                }
                Win16Word(block->memory + i * 2, word);
            }
            result = handle;
            return true;
        }
        return false;
    }
    if (same(module, "KERNEL"))
    {
        switch (ordinal)
        {
        case 403: // FarSetOwner(selector, owner)
        case 404: // FarGetOwner(selector)
        {
            // The owner of a block is the PDB of its task or the module
            // that holds it (Win16Block::owner, zero for the task).
            words = ordinal == 403 ? 2 : 1;
            auto *block = Win16GlobalBlock(frame.Word(ordinal == 403 ? 1 : 0));
            const unsigned pdb = win16.state->prefix;
            result = 0;
            if (!block)
                return true;
            if (ordinal == 404)
                result = block->owner ? block->owner : pdb;
            else
                block->owner = frame.Word(0) == pdb ? 0 : frame.Word(0);
            return true;
        }
        case 452: // LoadLibrary32(lpszLibFile), the module of the 32-bit side
        case 486: // FreeLibrary32(hInstance)
        {
            words = 2;
            const unsigned a[] = {ordinal == 452 ? frame.Pointer(0) : frame.Long(0)};
            CpuContext *saved = nullptr;
            unsigned top = 0;
            if (!Win16FlatEnter(saved, top))
                return false;
            result = Api(ordinal == 452 ? "LoadLibraryA" : "FreeLibrary", a);
            Win16FlatLeave(saved, top);
            return true;
        }
        case 453: // GetProcAddress32(hInstance, lpszProc)
        {
            words = 4;
            const unsigned name = frame.Long(0);
            const unsigned a[] = {frame.Long(2), name >> 16 ? frame.Pointer(0) : name};
            result = Api("GetProcAddress", a);
            return true;
        }
        default:
            return false;
        }
    }
    if (same(module, "KEYBOARD"))
    {
        if (ordinal == 132) // GetKBCodePage: the OEM code page the driver loaded
        {
            words = 0;
            result = Api("GetOEMCP", nullptr) & 0xffff;
            return true;
        }
        return false;
    }
    if (!same(module, "USER"))
        return false;
    switch (ordinal)
    {
    case 27: // EnumProps(hwnd, lpEnumFunc): the properties through a 16-bit callback
    {
        // In the order they were set, a string atom spelled out; the answer
        // is -1 for a window without properties and 0 otherwise, also when
        // every callback answered TRUE (measured in Windows 98 SE).
        words = 3;
        const unsigned procedure = frame.Long(0);
        const unsigned walked = procedure ? EnumProperties(frame.Word(2), 1, 0, false, procedure) : 0;
        result = walked == 0xffffffffu ? 0xffff : 0;
        return true;
    }
    case 499: // WNetErrorText(wError, lpBuffer, cbBuffer)
    {
        // USER.EXE: WN_NET_ERROR (2) asks the network driver for its own
        // error and text, which without a network give nothing; any other
        // error is string 113h + error of USER's table, and an error without
        // a string gets string 113h, the general text, with the error's
        // number put in by wsprintf, written whole whatever cbBuffer says
        // (measured in Windows 98 SE: 98 bytes into a buffer of 6). The
        // answer is the length.
        words = 4;
        const unsigned error = frame.Word(3), buffer = frame.Pointer(1), capacity = frame.Word(0);
        result = 0;
        if (error == 2 || !buffer)
            return true;
        const unsigned user = Win16SystemModule("USER");
        result = Win16LoadStringInto(user, 0x113 + error, buffer, capacity);
        if (result)
            return true;
        const unsigned scratch = Allocate(100);
        if (!scratch)
            return false;
        Win16LoadStringInto(user, 0x113, scratch, 100);
        char format[100] = {}, text[300] = {};
        Read(scratch, format, sizeof format - 1);
        Free(scratch);
        // The general text has one insert, the number as %4.4X. The text is
        // data of the drive, so only an insert of a number with its width
        // and precision is formatted, and %% is a percent.
        unsigned n = 0;
        bool inserted = false;
        for (unsigned i = 0; format[i] && n < sizeof text - 16;)
        {
            if (format[i] != '%')
            {
                text[n++] = format[i++];
                continue;
            }
            unsigned j = i + 1;
            char spec[16] = "%";
            unsigned k = 1;
            while (k < sizeof spec - 2 && ((format[j] >= '0' && format[j] <= '9') || format[j] == '.'))
                spec[k++] = format[j++];
            const char kind = format[j];
            if (kind == '%' && j == i + 1)
            {
                text[n++] = '%';
                i = j + 1;
            }
            else if (!inserted && (kind == 'X' || kind == 'x' || kind == 'u' || kind == 'd'))
            {
                spec[k++] = kind;
                spec[k] = 0;
                n += snprintf(text + n, sizeof text - n, spec, error);
                inserted = true;
                i = j + 1;
            }
            else
                text[n++] = format[i++];
        }
        text[n < sizeof text ? n : sizeof text - 1] = 0;
        result = strlen(text);
        Store(buffer, text, result + 1);
        return true;
    }
    case 295: // MonitorFromPoint(pt, dwFlags), the point as x then y
    {
        words = 3;
        const unsigned a[] = {(unsigned)(int)(short)frame.Word(1), (unsigned)(int)(short)frame.Word(2), frame.Word(0)};
        result = Monitor16(Api("MonitorFromPoint", a));
        return true;
    }
    case 296: // MonitorFromRect(lprc, dwFlags), a 16-bit RECT
    {
        words = 3;
        const unsigned rect = frame.Pointer(1);
        unsigned scratch = 0;
        if (rect && (scratch = Allocate(16)))
        {
            Gdi::RECT r{};
            Win16ReadRect(rect, r);
            Store(scratch, &r, sizeof r);
        }
        const unsigned a[] = {scratch, frame.Word(0)};
        result = Monitor16(Api("MonitorFromRect", a));
        if (scratch) Free(scratch);
        return true;
    }
    case 297: // MonitorFromWindow(hwnd, dwFlags)
    {
        words = 2;
        const unsigned a[] = {frame.Word(1), frame.Word(0)};
        result = Monitor16(Api("MonitorFromWindow", a));
        return true;
    }
    case 317: // EnumDisplayMonitors(hdc, lprc, lpfnEnum, dwData): the callback
              // (hMonitor, hdc, lprcMonitor, dwData) for each monitor whose
              // area meets the rectangle, with that part of it; the answer is
              // TRUE when every callback answered TRUE (measured: one call
              // with the screen's rectangle and the data).
    {
        words = 7;
        const unsigned rect = frame.Pointer(4), procedure = frame.Long(2), data = frame.Long(0);
        result = 0;
        if (!procedure)
            return true;
        Gdi::RECT limit{};
        if (rect)
            Win16ReadRect(rect, limit);
        const unsigned block = Win16GlobalAlloc(Win98NeTask::ZeroInit, 16);
        auto *place = block ? Win16GlobalBlock(block) : nullptr;
        const unsigned info = Allocate(0x28);
        if (!place || !info)
        {
            if (block) Win16GlobalFree(block);
            if (info) Free(info);
            return true;
        }
        const unsigned count_metric[] = {80}; // SM_CMONITORS
        unsigned monitors = Api("GetSystemMetrics", count_metric);
        if (!monitors) monitors = 1;
        result = 1;
        for (unsigned i = 0; i < monitors && i < 64 && state != Failed && state != Exited; ++i)
        {
            Write32(info, 0x28);
            const unsigned a[] = {MonitorNative + i, info};
            if (!Api("GetMonitorInfoA", a))
                continue;
            Gdi::RECT area{(int)Read32(info + 4), (int)Read32(info + 8), (int)Read32(info + 12), (int)Read32(info + 16)};
            if (rect)
            {
                if (limit.left > area.left) area.left = limit.left;
                if (limit.top > area.top) area.top = limit.top;
                if (limit.right < area.right) area.right = limit.right;
                if (limit.bottom < area.bottom) area.bottom = limit.bottom;
                if (area.left >= area.right || area.top >= area.bottom)
                    continue;
            }
            Win16WriteRect(place->memory, area);
            const unsigned push[] = {Monitor16(MonitorNative + i), frame.Word(6), place->selector, 0, data >> 16,
                                     data & 0xffff};
            if (!(Win16CallPascal(procedure, push, 6, ~0u) & 0xffff))
            {
                result = 0;
                break;
            }
        }
        Free(info);
        Win16GlobalFree(block);
        return state != Failed;
    }
    case 298: // GetMonitorInfo(hMonitor, lpmi): the 32-bit MONITORINFO(EX), 28h or 48h bytes
    {
        words = 3;
        const unsigned a[] = {MonitorNativeOf(frame.Word(2)), frame.Pointer(0)};
        result = a[0] && a[1] ? Api("GetMonitorInfoA", a) : 0;
        return true;
    }
    case 372: // GetInternalIconHeader(lpIcon, lpDest): the 12-byte header, none of an animated one
    {
        words = 4;
        const unsigned icon = frame.Pointer(2), dest = frame.Pointer(0);
        unsigned char header[12] = {};
        Read(icon, header, sizeof header);
        if (!memcmp(header, "anih", 4))
        {
            result = 0;
            return true;
        }
        Store(dest, header, sizeof header);
        result = 1;
        return true;
    }
    case 828: // SystemParametersInfo32(uiAction, uiParam, pvParam, fWinIni)
    {
        // USER.EXE's SystemParametersInfo with the action as a long: the same
        // body as USER.483, with the 16-bit structures (SPI_GETWORKAREA
        // writes a 16-bit RECT, measured in Windows 98 SE). For
        // SPI_SETMOUSESPEED and the set actions from 1000h to 3FFFh pvParam
        // is the value itself, which USER.EXE does not check as a pointer.
        words = 6;
        const unsigned action = frame.Long(4);
        if (action == 0x71 || ((action & 0x3000) && (action & 1)))
        {
            const unsigned a[] = {action, frame.Word(3), frame.Long(1), frame.Word(0)};
            result = Api("SystemParametersInfoA", a);
            return true;
        }
        // The frame of USER.483 behind a return address: fWinIni, pvParam,
        // uiParam, uiAction.
        const unsigned stack = Allocate(16);
        if (!stack)
            return false;
        const unsigned short frame483[7] = {0,
                                            0,
                                            (unsigned short)frame.Word(0),
                                            (unsigned short)frame.Word(1),
                                            (unsigned short)frame.Word(2),
                                            (unsigned short)frame.Word(3),
                                            (unsigned short)(action & 0xffff)};
        Store(stack, frame483, sizeof frame483);
        const Win16Frame narrow{*this, stack, frame.ip, frame.cs};
        unsigned narrow_words = 0;
        const bool answered = Win16UserCall(483, narrow, result, narrow_words);
        Free(stack);
        return answered;
    }
    case 831: // TranslateCharsetInfo(lpSrc, lpCs, dwFlags)
    {
        // lpSrc is the value for a character set, a code page or a locale,
        // a far pointer to a FONTSIGNATURE for TCI_SRCFONTSIG (3). The
        // CHARSETINFO is the 16-bit one: ciCharset and ciACP as words, then
        // the FONTSIGNATURE (measured in Windows 98 SE; MAINCP16 reads its
        // fsCsb at offset 14h).
        words = 6;
        const unsigned flags = frame.Long(0), source = frame.Long(4), out = frame.Pointer(2);
        const unsigned scratch = Allocate(32);
        if (!scratch)
            return false;
        const unsigned a[] = {flags == 3 ? frame.Pointer(4) : source, scratch, flags};
        result = GdiApi("TranslateCharsetInfo", a);
        if (result && out)
        {
            unsigned char info[32] = {};
            Read(scratch, info, sizeof info);
            Win16Word(out, info[0] | info[1] << 8);
            Win16Word(out + 2, info[4] | info[5] << 8);
            Store(out + 4, info + 8, 24);
        }
        Free(scratch);
        return true;
    }
    default:
        return false;
    }
}
