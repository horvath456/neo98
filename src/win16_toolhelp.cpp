// SPDX-License-Identifier: GPL-2.0-or-later
// TOOLHELP.DLL and VER.DLL for 16-bit callers. Both modules are ours
// (DllRoutes::Win16System).
//
// VER.DLL: the routines src/x86_version16.cpp already serves for the flat
// thunks of VERSION.DLL. The 32-bit stubs push exactly the Pascal frame a
// 16-bit caller pushes (far pointers as dwords, UINT as a word), so a 16-bit
// call hands its argument block to the same provider. In the tree MSVIDEO,
// DDRAW16, WINFILE and MAINCP16 import VER.6, 7, 8, 10 and 11; SETUPX takes
// all eight named routines, 2 and 3 among them, through GetProcAddress.
//
// TOOLHELP.DLL: every entry (docs/WIN16-TOOLHELP.md). The registrations the
// tree imports, NotifyRegister and NotifyUnregister (WSASRV.EXE),
// InterruptRegister and InterruptUnregister (DISPDIB.DLL): TOOLHELP and
// Windows 98 keep one record per task in a list: a second registration of
// the same task answers FALSE, a task of zero is the current one, and
// Unregister answers whether it found one. The records are kept the same way
// here, and the events and faults reach the registered procedures. The walks
// of tasks, modules, the global and local heaps, classes and stacks, and
// the memory, timer and task entries follow TOOLHELP's code.
#include "win16_machine.h"
#include "dll_routes.h"
#include "win98_ne_task.h"
#include "win98_shell_about.h"
#include "gdi.h"
#include "user.h"
#include "x86_app.h"
#include <stdio.h>
#include <string.h>
namespace X86
{
// The modules of TOOLHELP's module list and of the module databases of the
// global heap walk (src/win16_toolhelp.cpp, Win16ToolhelpCall): the
// modules Windows loaded when it started, as far as the port stands in for
// them, the modules this process loaded and the modules of our side they
// import.
unsigned Application::ToolhelpModules(ToolhelpModuleRow *rows, unsigned capacity)
{
    auto &machine = *win16.state;
    unsigned count = 0;
    static const char *const boot[] = {"KERNEL", "SYSTEM", "KEYBOARD", "MOUSE", "DISPLAY", "SOUND", "COMM",
                                       "GDI", "USER", "MMSYSTEM", "SHELL", "COMMCTRL", "COMMDLG", "VER"};
    const auto system = [&](const char *name) {
        if (count == capacity) return;
        const unsigned handle = Win16SystemModule(name);
        if (!handle) return;
        for (unsigned i = 0; i < count; ++i)
            if (rows[i].handle == handle) return;
        auto &r = rows[count++];
        r.handle = handle;
        r.usage = 1;
        snprintf(r.name, sizeof r.name, "%s", name);
        Win16SystemModulePath(handle, r.path, sizeof r.path);
    };
    for (const char *name : boot) system(name);
    for (unsigned i = 0; i < machine.module_count && count < capacity; ++i)
    {
        const auto &m = machine.modules[i];
        if (!m.handle) continue;
        auto &r = rows[count++];
        r.handle = m.handle;
        r.usage = m.references ? m.references : 1;
        snprintf(r.name, sizeof r.name, "%s", m.name);
        snprintf(r.path, sizeof r.path, "%s", m.path);
    }
    // The modules of the 16-bit programs of other processes, under handles
    // of this process that name their files.
    const unsigned processes = User::ProcessContextCount();
    for (unsigned p = processes; p-- > 0 && count < capacity;)
    {
        auto *app = static_cast<Application *>(User::ProcessContextAt(p));
        if (!app || app == this || app->state == Exited || app->state == Failed || !app->win16.state ||
            app->win16.state->hosted)
            continue;
        const auto &other = *app->win16.state;
        for (unsigned i = 0; i < other.module_count && count < capacity; ++i)
        {
            const auto &m = other.modules[i];
            if (!m.handle || !m.name[0])
                continue;
            bool listed = false;
            for (unsigned k = 0; k < count && !listed; ++k)
                listed = !strcmp(rows[k].name, m.name);
            for (unsigned k = 0; k < machine.module_count && !listed; ++k)
                listed = !strcmp(machine.modules[k].name, m.name);
            const unsigned handle = listed ? 0 : Win16ForeignModule(m.name, m.path);
            if (!handle)
                continue;
            auto &r = rows[count++];
            r.handle = handle;
            r.usage = m.references ? m.references : 1;
            snprintf(r.name, sizeof r.name, "%s", m.name);
            snprintf(r.path, sizeof r.path, "%s", m.path);
        }
        // and the modules of our side they import, loaded for them
        for (unsigned i = 0; i < other.module_count; ++i)
            for (unsigned k = 1; other.modules[i].handle && k <= other.modules[i].image.Modules(); ++k)
            {
                char imported[16] = {};
                other.modules[i].image.ModuleName(k, imported, sizeof imported);
                if (imported[0] && DllRoutes::Win16System(imported))
                    system(imported);
            }
    }
    // The modules of our side that the loaded ones import come after
    // them, as Windows loads them for those (TOOLHELP after the program).
    for (unsigned i = 0; i < machine.module_count; ++i)
    {
        const auto &image = machine.modules[i].image;
        if (!machine.modules[i].handle) continue;
        for (unsigned k = 1; k <= image.Modules(); ++k)
        {
            char imported[16] = {};
            image.ModuleName(k, imported, sizeof imported);
            bool loaded = false;
            for (unsigned m = 0; m < machine.module_count; ++m)
                loaded = loaded || !strcmp(machine.modules[m].name, imported);
            if (imported[0] && !loaded) system(imported);
        }
    }
    for (unsigned i = 0; i < machine.system_module_count; ++i)
        if (!machine.system_paths[i][0]) system(machine.system_modules[i]);
    return count;
}
// The word a task of another process carries here (TaskFirst, GetWindowTask):
// its process number in a range no selector of the LDT reaches, below the
// words of the modules of our side.
unsigned Application::Win16ForeignTask(unsigned process)
{
    return 0x8006 + 8 * (process % 0xf00);
}
// The process of a task word: this one for its own task, another for the
// word of a foreign task.
Application *Application::Win16TaskProcess(unsigned task)
{
    if (!task)
        return this;
    if (win16.state && task == win16.state->task)
        return this;
    const unsigned processes = User::ProcessContextCount();
    for (unsigned i = 0; i < processes; ++i)
    {
        auto *app = static_cast<Application *>(User::ProcessContextAt(i));
        if (!app || app->state == Exited || app->state == Failed)
            continue;
        if (app != this && Win16ForeignTask(app->process_id) == task)
            return app;
    }
    return nullptr;
}
// TerminateApp of a task of another process: the process ends with FFh, as
// the task does in Windows when TOOLHELP switches to it to end it.
void Application::Win16TerminateTask(unsigned task)
{
    Application *app = Win16TaskProcess(task);
    if (!app || app == this)
        return;
    const unsigned open[] = {1, 0, app->process_id};
    const unsigned handle = Api("OpenProcess", open);
    if (!handle)
        return;
    const unsigned end[] = {handle, 0xff};
    Api("TerminateProcess", end);
    Api("CloseHandle", &handle);
}
bool Application::Win16VersionCall(unsigned ordinal, const Win16Frame &frame, unsigned &result, unsigned &words)
{
    // The retf of each routine in VER.DLL: 2 eight words, 3
    // twelve, 6 and 11 four and eight, 7 eight,
    // 8 and 9 fifteen, 10 four, 20
    // eight. Ordinals 1, 21 and 22 are the DLL entry and the two thunk
    // blocks, nothing a caller calls.
    switch (ordinal)
    {
    case 2: words = 8; break;
    case 3: words = 12; break;
    case 20: words = 8; break;
    case 6: words = 4; break;
    case 7: words = 8; break;
    case 8: words = 15; break;
    case 9: words = 15; break;
    case 10: words = 4; break;
    case 11: words = 8; break;
    default:
    {
        char text[160];
        snprintf(text, sizeof text, "Win16 VER ordinal %u is not ported yet", ordinal);
        Fail(text);
        return false;
    }
    }
    const unsigned block = frame.stack + 4;
    result = VersionInfo16(ordinal, block, true);
    return state != Failed;
}

namespace
{
// Two gates of this port under the module name TOOLHELP, outside the range of
// its ordinals: the end of a task after its NFY_EXITTASK callbacks, and the
// return of an interrupt callback that passes the interrupt on.
constexpr unsigned ExitGate = 0xf001, PassGate = 0xf002;
} // namespace

// The callbacks of NotifyRegister, in the order of TOOLHELP's list: TOOLHELP
// Windows 98 calls each one with (wID, dwData) and stops at the first that answers
// nonzero. A task switch (NFY_TASKIN, NFY_TASKOUT) goes only to a callback
// registered with NF_TASKSWITCH; this port has one task per
// process and raises neither. The callbacks run with the registers of the
// event, on the stack of the task, as TOOLHELP calls them from KERNEL's hook.
void Application::Win16ToolhelpNotify(unsigned id, unsigned data)
{
    if (!win16.state)
        return;
    auto &machine = *win16.state;
    Win16Machine::ToolhelpRecord order[Win16Machine::ToolhelpRecords];
    unsigned count = 0;
    for (const auto &record : machine.toolhelp_notify)
        if (record.task && record.procedure && ((id != 8 && id != 9) || (record.flags & 1)))
            order[count++] = record;
    for (unsigned i = 1; i < count; ++i)
        for (unsigned j = i; j > 0 && order[j - 1].order > order[j].order; --j)
        {
            const auto swap = order[j];
            order[j] = order[j - 1];
            order[j - 1] = swap;
        }
    for (unsigned i = 0; i < count; ++i)
    {
        const unsigned push[] = {id, data >> 16, data & 0xffff};
        bool returned = false;
        const unsigned answer = Win16HostedCall(order[i].procedure, push, 3, 0, nullptr, &returned) & 0xffff;
        if (!returned || state == Failed || state == Exited || answer)
            return;
    }
}

// NFY_LOADSEG: NFYLOADSEG is dwSize 10h, wSelector, wSegNum (counted from
// one), wType (0 code, 1 data), wcInstance and lpstrModuleName.
void Application::Win16ToolhelpLoadSegment(const Win16Module &module, unsigned number)
{
    if (!win16.state)
        return;
    auto &machine = *win16.state;
    bool any = false;
    for (const auto &record : machine.toolhelp_notify)
        any |= record.task != 0;
    if (!any)
        return;
    if (!machine.toolhelp_block)
        machine.toolhelp_block = Win16GlobalAlloc(0x40, 64); // GMEM_ZEROINIT, fixed
    auto *block = machine.toolhelp_block ? Win16GlobalBlock(machine.toolhelp_block) : nullptr;
    if (!block || !block->memory)
        return;
    Win98Ne::Segment segment;
    const bool data = module.image.SegmentAt(number, segment) && (segment.flags & 1);
    const unsigned at = block->memory;
    Write32(at, 0x10);
    Win16Word(at + 4, module.selector[number]);
    Win16Word(at + 6, number);
    Win16Word(at + 8, data ? 1 : 0);
    Win16Word(at + 10, data ? 1 : 0);
    Win16Word(at + 12, 0x20);
    Win16Word(at + 14, block->selector);
    char name[16] = {};
    memcpy(name, module.name, sizeof name - 1);
    Store(at + 0x20, name, sizeof name);
    Win16ToolhelpNotify(1, block->selector << 16);
}

// NFY_STARTDLL before the initialization entry of a library: NFYSTARTDLL is
// dwSize 0Ah, hModule, wCS and wIP.
void Application::Win16ToolhelpStartDll(const Win16Module &module, unsigned entry)
{
    if (!win16.state)
        return;
    auto &machine = *win16.state;
    bool any = false;
    for (const auto &record : machine.toolhelp_notify)
        any |= record.task != 0;
    if (!any)
        return;
    if (!machine.toolhelp_block)
        machine.toolhelp_block = Win16GlobalAlloc(0x40, 64);
    auto *block = machine.toolhelp_block ? Win16GlobalBlock(machine.toolhelp_block) : nullptr;
    if (!block || !block->memory)
        return;
    const unsigned at = block->memory + 0x30;
    Write32(at, 0x0a);
    Win16Word(at + 4, module.handle);
    Win16Word(at + 6, entry >> 16);
    Win16Word(at + 8, entry & 0xffff);
    Win16ToolhelpNotify(3, block->selector << 16 | 0x30);
}

// The end of a task with NotifyRegister callbacks: INT 21h function 4Ch runs
// inside the engine, where no 16-bit callback can run, so the task goes on
// at a gate that calls them and then ends (ExitGate above). The return
// address of the interrupt stays on the stack as the gate's caller.
bool Application::Win16ToolhelpExit(unsigned code)
{
    (void)code;
    if (!win16.state)
        return false;
    bool any = false;
    for (const auto &record : win16.state->toolhelp_notify)
        any |= record.task != 0;
    if (!any)
        return false;
    const unsigned gate = Win16GatePointer(Win16Gate("TOOLHELP", nullptr, ExitGate));
    if (!gate)
        return false;
    const unsigned ss = Register(Reg::Ss), sp = (Register(Reg::Esp) - 4) & 0xffff, base = Win16Linear(ss, 0);
    Win16Word(base + sp, Register(Reg::Eip) & 0xffff);
    Win16Word(base + ((sp + 2) & 0xffff), Register(Reg::Cs));
    Register(Reg::Esp, (Register(Reg::Esp) & 0xffff0000u) | sp);
    Register(Reg::Cs, gate >> 16);
    Register(Reg::Eip, gate & 0xffff);
    return true;
}

// A fault or trap of 16-bit code with InterruptRegister callbacks: the first
// one in TOOLHELP's list gets the frame of the SDK (return address, AX, the
// interrupt number, a handle, IP, CS and the flags of the interrupt). It
// either handles the interrupt (restores AX, drops the first five words and
// IRETs) or returns with RETF to PassGate, which hands it to the next one.
bool Application::Win16ToolhelpFault(unsigned number)
{
    if (!win16.state)
        return false;
    auto &machine = *win16.state;
    const Win16Machine::ToolhelpRecord *first = nullptr;
    for (const auto &record : machine.toolhelp_interrupt)
        if (record.task && (!first || record.order < first->order))
            first = &record;
    if (!first)
        return false;
    const unsigned pass = Win16GatePointer(Win16Gate("TOOLHELP", nullptr, PassGate));
    if (!pass)
        return false;
    const unsigned ss = Register(Reg::Ss), sp = (Register(Reg::Esp) - 16) & 0xffff, base = Win16Linear(ss, 0);
    const unsigned words[] = {pass & 0xffff,          pass >> 16,     Register(Reg::Eax) & 0xffff, number,
                              first->order,           Register(Reg::Eip) & 0xffff, Register(Reg::Cs),
                              Register(Reg::Eflags) & 0xffff};
    for (unsigned i = 0; i < 8; ++i)
        Win16Word(base + ((sp + 2 * i) & 0xffff), words[i]);
    Register(Reg::Esp, (Register(Reg::Esp) & 0xffff0000u) | sp);
    Register(Reg::Cs, first->procedure >> 16);
    Register(Reg::Eip, first->procedure & 0xffff);
    return true;
}

bool Application::Win16ToolhelpCall(unsigned ordinal, const Win16Frame &frame, unsigned &result, unsigned &words)
{
    auto &machine = *win16.state;
    auto current_task = [&] {
        unsigned task = machine.task;
        if (machine.hosted)
            for (const auto &record : machine.hosted_threads)
                if (record.thread == ThreadId() && record.task)
                    task = record.task;
        return task;
    };
    auto registered = [&](Win16Machine::ToolhelpRecord *list, unsigned task) -> Win16Machine::ToolhelpRecord * {
        for (unsigned i = 0; i < Win16Machine::ToolhelpRecords; ++i)
            if (list[i].task && list[i].task == task)
                return &list[i];
        return nullptr;
    };
    auto add = [&](Win16Machine::ToolhelpRecord *list, unsigned task, unsigned procedure, unsigned flags) {
        if (!task)
            task = current_task();
        if (registered(list, task))
            return 0u;
        for (unsigned i = 0; i < Win16Machine::ToolhelpRecords; ++i)
            if (!list[i].task)
            {
                list[i] = {task, procedure, flags, ++machine.toolhelp_order};
                return 1u;
            }
        return 0u; // TOOLHELP's LocalAlloc of the record failed
    };
    auto remove = [&](Win16Machine::ToolhelpRecord *list, unsigned task) {
        if (!task)
            task = current_task();
        auto *record = registered(list, task);
        if (!record)
            return 0u;
        *record = {};
        return 1u;
    };
    switch (ordinal)
    {
    case 73: // NotifyRegister(hTask, lpfnCallback, wFlags), retf 8
        words = 4;
        result = add(machine.toolhelp_notify, frame.Word(3), frame.Long(1), frame.Word(0));
        return true;
    case 74: // NotifyUnregister(hTask), retf 2
        words = 1;
        result = remove(machine.toolhelp_notify, frame.Word(0));
        return true;
    case 75: // InterruptRegister(hTask, lpfnIntCallback), retf 6
        words = 3;
        result = add(machine.toolhelp_interrupt, frame.Word(2), frame.Long(0), 0);
        return true;
    case 76: // InterruptUnregister(hTask), retf 2
        words = 1;
        result = remove(machine.toolhelp_interrupt, frame.Word(0));
        return true;
    // The walk of the task list. TOOLHELP walks KERNEL's chain of task
    // databases, which holds every task of the session: MSGSRV32, the shell,
    // every 16-bit program and every Win32 process, the latter under the
    // name of its file with the first letter a capital ("Explorer",
    // "Gaps32"), and KERNEL32 (measured in Windows 98 SE: "Systray Taskmon
    // Welcome Gaps32 Explorer Spool32 Mstask Mprexe MSGSRV32 KERNEL32
    // GAPS16"). Here every program is a process: the Win32 processes come
    // first, the newest first, then the 16-bit tasks. Only the task of this
    // process has a task database and a stack to show; the others carry a
    // word of their own as hTask, which TaskFindHandle and TaskNext know. A
    // TASKENTRY is 28h bytes; a dwSize of another value is refused.
    case 63: // TaskFirst(lpTask), retf 4
    case 64: // TaskNext(lpTask), retf 4
    case 65: // TaskFindHandle(lpTask, hTask), retf 6
    {
        words = ordinal == 65 ? 3 : 2;
        const unsigned entry = frame.Pointer(ordinal == 65 ? 1 : 0);
        result = 0;
        if (!entry || Read32(entry) != 0x28)
            return true;
        struct Task { unsigned task, instance, module, prefix; char name[10]; bool own; } tasks[64] = {};
        unsigned count = 0;
        const auto add_other = [&](Application *app, bool sixteen) {
            if (count == 64 || app == this || !app || app->state == Exited || app->state == Failed) return;
            const bool is16 = app->win16.state && app->win16.state->task && app->win16.state->module_count;
            if (is16 != sixteen) return;
            auto &t = tasks[count];
            t = {};
            // The word GetWindowTask answers for the process's windows; a
            // 32-bit program's task names the module its instance word
            // stands for (measured: TaskFindHandle of Notepad's task has the
            // module WinExec answered, and another instance).
            t.task = Win16ForeignTask(app->process_id);
            if (!is16)
                t.module = Win32InstanceStandIn(app->process_id);
            if (is16)
                snprintf(t.name, sizeof t.name, "%s", app->win16.state->modules[0].name);
            else
            {
                const char *base = app->program_name;
                for (const char *p = base; *p; ++p)
                    if (*p == '\\' || *p == '/' || *p == ':') base = p + 1;
                unsigned n = 0;
                for (; base[n] && base[n] != '.' && n < 8; ++n)
                    t.name[n] = n ? char(base[n] >= 'A' && base[n] <= 'Z' ? base[n] + 32 : base[n])
                                  : char(base[n] >= 'a' && base[n] <= 'z' ? base[n] - 32 : base[n]);
                if (!n) return;
            }
            ++count;
        };
        const unsigned processes = User::ProcessContextCount();
        for (unsigned i = processes; i-- > 0;)
            add_other(static_cast<Application *>(User::ProcessContextAt(i)), false);
        if (count < 64)
            snprintf(tasks[count++].name, sizeof tasks[0].name, "KERNEL32"), tasks[count - 1].task = 0x0e06;
        for (unsigned i = processes; i-- > 0;)
            add_other(static_cast<Application *>(User::ProcessContextAt(i)), true);
        if (machine.task && machine.module_count && count < 64)
        {
            auto &t = tasks[count++];
            t = {machine.task, machine.instance_handle, machine.modules[0].handle, machine.prefix, {}, true};
            snprintf(t.name, sizeof t.name, "%s", machine.modules[0].name);
        }
        unsigned wanted = ordinal == 63 ? (count ? tasks[0].task : 0)
                          : ordinal == 64 ? Win16Word(entry + 38) : frame.Word(0);
        unsigned at = count;
        for (unsigned i = 0; i < count && wanted; ++i)
            if (tasks[i].task == wanted)
                at = i;
        if (at == count)
            return true;
        const auto &task = tasks[at];
        const unsigned database = task.own ? Win16Linear(task.task, 0) : 0,
                       data = task.own ? Win16Linear(task.instance, 0) : 0;
        unsigned char bytes[0x28] = {};
        Read(entry, bytes, 4);
        auto word = [&](unsigned offset, unsigned value) {
            bytes[offset] = value & 0xff;
            bytes[offset + 1] = (value >> 8) & 0xff;
        };
        word(4, task.task);
        // The parent: the task of the process for a later task of it.
        word(6, task.own && task.task != machine.task ? machine.task : 0);
        word(8, task.instance);
        word(10, task.module);
        word(12, database ? Win16Word(database + Win98NeTask::TaskStackSegment) : 0);
        word(14, database ? Win16Word(database + Win98NeTask::TaskStackPointer) : 0);
        word(16, data ? Win16Word(data + Win98NeTask::InstanceStackTop) : 0);
        word(18, data ? Win16Word(data + Win98NeTask::InstanceStackMin) : 0);
        word(20, data ? Win16Word(data + Win98NeTask::InstanceStackBottom) : 0);
        word(22, database ? Win16Word(database + Win98NeTask::TaskEvents) : 0);
        word(24, database ? Win16Word(database + Win98NeTask::TaskQueue) : 0);
        for (unsigned k = 0; k < 9 && task.name[k]; ++k)
            bytes[26 + k] = task.name[k];
        // The prefix lies 100h into the task database under Windows.
        word(36, 0x100);
        word(38, at + 1 < count ? tasks[at + 1].task : 0);
        Store(entry, bytes, sizeof bytes);
        result = 1;
        return true;
    }
    // The module list, as MSISYS.OCX of MSINFO32 walks it for "16-bit Modules
    // Loaded": KERNEL's chain of module databases, the modules Windows
    // loaded when it started first (KERNEL, SYSTEM, KEYBOARD, MOUSE,
    // DISPLAY, SOUND, COMM, GDI, USER, ...), then those of the programs
    // (measured in Windows 98 SE: 35 modules, the program and TOOLHELP the
    // last). Here those of Windows are the modules of our side the port
    // stands in for, with the files of Windows they stand for, then the
    // modules this process loaded, then the other modules of our side it
    // uses. A MODULEENTRY is 114h bytes: the name at 4, hModule at 0Eh, the
    // use count at 10h, the file at 12h and the place of the next at 112h.
    // ModuleFindName and ModuleFindHandle walk the list in the entry, which
    // holds the last module when none is found.
    case 59: // ModuleFirst(lpModule), retf 4
    case 60: // ModuleNext(lpModule), retf 4
    case 61: // ModuleFindName(lpModule, lpstrName), retf 8
    case 62: // ModuleFindHandle(lpModule, hModule), retf 6
    {
        words = ordinal == 61 ? 4 : ordinal == 62 ? 3 : 2;
        const unsigned entry = frame.Pointer(ordinal == 61 ? 2 : ordinal == 62 ? 1 : 0);
        result = 0;
        if (!entry || Read32(entry) != 0x114)
            return true;
        ToolhelpModuleRow rows[96] = {};
        const unsigned count = ToolhelpModules(rows, 96);
        unsigned at = 0;
        if (ordinal == 60)
        {
            // wNext holds the place of the next module, from one.
            at = Win16Word(entry + 0x112);
            if (!at || at > count) return true;
            --at;
        }
        const auto fill = [&](unsigned index) {
            unsigned char bytes[0x114] = {};
            bytes[0] = 0x14;
            bytes[1] = 1;
            const auto &r = rows[index];
            memcpy(bytes + 4, r.name, 9);
            bytes[0x0e] = r.handle & 0xff;
            bytes[0x0f] = (r.handle >> 8) & 0xff;
            bytes[0x10] = r.usage & 0xff;
            bytes[0x11] = (r.usage >> 8) & 0xff;
            memcpy(bytes + 0x12, r.path, 255);
            const unsigned next = index + 1 < count ? index + 2 : 0;
            bytes[0x112] = next & 0xff;
            bytes[0x113] = (next >> 8) & 0xff;
            Store(entry, bytes, sizeof bytes);
        };
        if (ordinal == 59 || ordinal == 60)
        {
            if (at >= count) return true;
            fill(at);
            result = 1;
            return true;
        }
        char wanted[16] = {};
        if (ordinal == 61)
            if (const unsigned name = frame.Pointer(0))
                for (unsigned k = 0; k < 15; ++k)
                {
                    unsigned char c = 0;
                    Read(name + k, &c, 1);
                    if (!c) break;
                    wanted[k] = char(c >= 'a' && c <= 'z' ? c - 32 : c);
                }
        // The module of a 32-bit program, which the walk does not list
        // (measured: ModuleFindHandle of what WinExec answered for Notepad
        // is NOTEPAD with a use count of 1 and its file).
        if (ordinal == 62)
            if (const Application *other = Win32StandInProcess(frame.Word(0)))
            {
                auto &r = rows[count < 96 ? count : 95];
                r = {};
                r.handle = frame.Word(0);
                r.usage = 1;
                Win32ModulePath(*other, r.path, sizeof r.path);
                const char *leaf = r.path;
                for (const char *p = r.path; *p; ++p)
                    if (*p == '\\') leaf = p + 1;
                for (unsigned n = 0; n < 8 && leaf[n] && leaf[n] != '.'; ++n)
                    r.name[n] = leaf[n];
                const unsigned at = count < 96 ? count : 95;
                fill(at);
                Win16Word(entry + 0x112, 0);
                result = r.handle;
                return true;
            }
        for (unsigned i = 0; i < count; ++i)
        {
            fill(i);
            const bool found = ordinal == 61 ? !strcmp(rows[i].name, wanted) : rows[i].handle == frame.Word(0);
            if (found)
            {
                result = rows[i].handle;
                return true;
            }
        }
        return true;
    }
    // The global heap: KRNL386 walks its arenas, every block of the
    // session from the sentinel on (measured in Windows 98 SE: 573 blocks,
    // types 0 to 9). The heap of this process is the blocks of its task and
    // its modules: a GLOBALENTRY (24h bytes) per block, its flat address,
    // size, handle, lock counts, owner (the module, or the task's PDB) and
    // type: GT_DGROUP for a module's automatic data segment, GT_CODE or
    // GT_DATA for its other segments with the segment number, GT_UNKNOWN for
    // a block of GlobalAlloc. dwNext names the place of the next block.
    // GLOBAL_LRU asks for the discardable blocks, GLOBAL_FREE for the free
    // ones, of which this heap keeps none.
    case 51: // GlobalFirst(lpGlobal, wFlags), retf 6
    case 52: // GlobalNext(lpGlobal, wFlags), retf 6
    case 54: // GlobalEntryHandle(lpGlobal, hItem), retf 6
    case 55: // GlobalEntryModule(lpGlobal, hModule, wSeg), retf 8
    {
        words = ordinal == 55 ? 4 : 3;
        const unsigned entry = frame.Pointer(ordinal == 55 ? 2 : 1);
        result = 0;
        if (!entry || Read32(entry) != 0x24)
            return true;
        const unsigned flags = ordinal == 51 || ordinal == 52 ? frame.Word(0) : 0;
        const auto describe = [&](unsigned index, unsigned (&values)[13]) {
            const auto &b = machine.globals[index];
            unsigned type = 0, data = 0, owner = b.owner ? b.owner : machine.prefix;
            for (unsigned m = 0; m < machine.module_count; ++m)
            {
                const auto &module = machine.modules[m];
                if (!module.handle) continue;
                for (unsigned seg = 1; module.selector && seg <= module.segments; ++seg)
                    if (module.selector[seg] && Win98NeTask::NormalizeHandle(module.selector[seg]) == Win98NeTask::NormalizeHandle(b.handle))
                    {
                        Win98Ne::Segment segment;
                        owner = module.handle;
                        data = seg;
                        type = module.selector[seg] == module.instance ? 1
                               : module.image.SegmentAt(seg, segment) && !segment.Code() ? 2 : 3;
                    }
            }
            values[0] = 0x24;
            values[1] = b.memory;
            values[2] = b.size;
            values[3] = b.handle;
            values[4] = b.locks;
            values[5] = b.page_locks;
            values[6] = (b.flags & 0x100) ? 1 : 0;
            values[7] = type == 1;
            values[8] = owner;
            values[9] = type;
            values[10] = data;
            values[11] = index + 1;
            values[12] = 0;
        };
        const auto store = [&](const unsigned (&v)[13]) {
            unsigned char bytes[0x24] = {};
            const auto dword = [&](unsigned at, unsigned value) {
                for (unsigned k = 0; k < 4; ++k) bytes[at + k] = (value >> (8 * k)) & 0xff;
            };
            const auto word = [&](unsigned at, unsigned value) {
                bytes[at] = value & 0xff;
                bytes[at + 1] = (value >> 8) & 0xff;
            };
            dword(0, v[0]); dword(4, v[1]); dword(8, v[2]);
            word(12, v[3]); word(14, v[4]); word(16, v[5]); word(18, v[6]); word(20, v[7]);
            word(22, v[8]); word(24, v[9]); word(26, v[10]);
            dword(28, v[11]); dword(32, v[12]);
            Store(entry, bytes, sizeof bytes);
        };
        unsigned values[13] = {};
        if (ordinal == 54 || ordinal == 55)
        {
            unsigned handle = frame.Word(0);
            if (ordinal == 55)
            {
                handle = 0;
                for (unsigned m = 0; m < machine.module_count; ++m)
                {
                    const auto &module = machine.modules[m];
                    if (module.handle == frame.Word(1) && frame.Word(0) >= 1 && frame.Word(0) <= module.segments && module.selector)
                        handle = module.selector[frame.Word(0)];
                }
            }
            for (unsigned i = 0; handle && i < machine.global_capacity; ++i)
            {
                const auto &b = machine.globals[i];
                if (b.handle && Win98NeTask::NormalizeHandle(b.handle) == Win98NeTask::NormalizeHandle(handle))
                {
                    describe(i, values);
                    store(values);
                    result = 1;
                    return true;
                }
            }
            return true;
        }
        if (flags == 2)
            return true; // GLOBAL_FREE
        unsigned from = ordinal == 51 ? 0 : Read32(entry + 28);
        for (unsigned i = from; i < machine.global_capacity; ++i)
        {
            const auto &b = machine.globals[i];
            if (!b.handle || (flags == 1 && !(b.flags & 0x100)))
                continue;
            describe(i, values);
            store(values);
            result = 1;
            return true;
        }
        // Then the database of every module (GT_MODULE), its handle the
        // block and its owner: MSINFO32's "16-bit Modules Loaded" walks the
        // heap for them (MSISYS.OCX).
        if (flags)
            return true;
        ToolhelpModuleRow rows[96] = {};
        const unsigned count = ToolhelpModules(rows, 96);
        const unsigned at = from > machine.global_capacity ? from - machine.global_capacity : 0;
        if (at >= count)
            return true;
        const unsigned database = Win16SystemModuleName(rows[at].handle) ? 0 : Win16Linear(rows[at].handle, 0);
        const unsigned module[13] = {0x24, database, 0x100, rows[at].handle, 0, 0, 0, 0, rows[at].handle, 6, 0,
                                     machine.global_capacity + at + 1, 0};
        store(module);
        result = 1;
        return true;
    }
    // GlobalHandleToSel: the selector of a handle.
    case 50: // GlobalHandleToSel(hMem), retf 2
    {
        words = 1;
        auto *block = Win16GlobalBlock(frame.Word(0));
        result = block ? block->selector : 0;
        return true;
    }
    // GlobalInfo: the number of blocks the walk above gives, none free and
    // none in the LRU list. GLOBALINFO is 10 bytes.
    case 53: // GlobalInfo(lpGlobalInfo), retf 4
    {
        words = 2;
        const unsigned info = frame.Pointer(0);
        result = 0;
        if (!info || Read32(info) != 10)
            return true;
        unsigned items = 0, lru = 0;
        for (unsigned i = 0; i < machine.global_capacity; ++i)
            if (machine.globals[i].handle)
            {
                ++items;
                lru += (machine.globals[i].flags & 0x100) != 0;
            }
        Win16Word(info + 4, items);
        Win16Word(info + 6, 0);
        Win16Word(info + 8, lru);
        result = 1;
        return true;
    }
    // SystemHeapInfo: the free share of USER's and GDI's heaps, the
    // percentages GetFreeSystemResources answers, and their data segments,
    // which here are the modules of our side. SYSHEAPINFO is 12 bytes.
    case 71: // SystemHeapInfo(lpSysHeap), retf 4
    {
        words = 2;
        const unsigned info = frame.Pointer(0);
        result = 0;
        if (!info || Read32(info) != 12)
            return true;
        const unsigned gdi = Win98ShellAbout::Percent(Gdi::LiveObjects(), Gdi::ObjectCapacity());
        const unsigned windows = Win98ShellAbout::Percent(User::LiveWindows(), User::WindowCapacity);
        const unsigned menus = Win98ShellAbout::Percent(User::LiveMenus(), User::MenuCapacity());
        const unsigned user = windows <= menus ? windows : menus;
        Win16Word(info + 4, Win98ShellAbout::FreeSystemResources(2, gdi, user) & 0xffff);
        Win16Word(info + 6, Win98ShellAbout::FreeSystemResources(1, gdi, user) & 0xffff);
        Win16Word(info + 8, Win16SystemModule("USER"));
        Win16Word(info + 10, Win16SystemModule("GDI"));
        result = 1;
        return true;
    }
    // MemManInfo: the memory of the machine from GlobalMemoryStatus, in
    // pages of 4 KB. MEMMANINFO is 2Ah bytes.
    case 72: // MemManInfo(lpEnhMode), retf 4
    {
        words = 2;
        const unsigned info = frame.Pointer(0);
        result = 0;
        if (!info || Read32(info) != 0x2a)
            return true;
        const unsigned status = Allocate(32);
        if (!status)
            return true;
        Write32(status, 32);
        Api("GlobalMemoryStatus", &status);
        const unsigned physical = Read32(status + 8), free_physical = Read32(status + 12),
                       virtual_total = Read32(status + 24), free_virtual = Read32(status + 28),
                       page_file = Read32(status + 16);
        Free(status);
        const unsigned values[10] = {0x2a, free_virtual, free_physical / 4096, free_physical / 4096,
                                     virtual_total / 4096, (physical - free_physical) / 4096, free_physical / 4096,
                                     physical / 4096, free_virtual / 4096, page_file / 4096};
        Store(info, values, sizeof values);
        Win16Word(info + 40, 4096);
        result = 1;
        return true;
    }
    // The local heap of a data segment, as TOOLHELP walks KRNL386's: the
    // word at 6 places the heap's header (its 'LH' at 28h, the count of
    // arenas at 4, the first at 6); each arena is the word of the one before
    // with two flag bits (1 fixed, 2 moveable, neither free) and the place of
    // the next. LOCALINFO is 6 bytes, LOCALENTRY 16h: the handle, the
    // address and size of the bytes, LF_FIXED 1, LF_FREE 2 or LF_MOVEABLE 4,
    // the lock count of a moveable block (the byte at 3 of its handle), the
    // type (LT_FREE FFh), the heap, its kind (1 USER's, 2 GDI's, here none)
    // and the next arena. USER and GDI have no local heap here.
    case 56: // LocalInfo(lpLocalInfo, hHeap), retf 6
    case 57: // LocalFirst(lpLocal, hHeap), retf 6
    case 58: // LocalNext(lpLocal), retf 4
    {
        words = ordinal == 58 ? 2 : 3;
        const unsigned entry = frame.Pointer(ordinal == 58 ? 0 : 1);
        result = 0;
        if (!entry || Read32(entry) != (ordinal == 56 ? 6u : 0x16u))
            return true;
        const unsigned heap = ordinal == 58 ? Win16Word(entry + 0x10) : frame.Word(0);
        const unsigned base = Win16Linear(heap, 0), limit = Win16Limit(heap);
        const unsigned header = base && limit >= 8 ? Win16Word(base + 6) : 0;
        if (!header || header + 0x2a > limit || Win16Word(base + header + 0x28) != 0x484c)
            return true;
        if (ordinal == 56)
        {
            Win16Word(entry + 4, Win16Word(base + header + 4));
            result = 1;
            return true;
        }
        const unsigned arena = ordinal == 57 ? Win16Word(base + header + 6) : Win16Word(entry + 0x14);
        if (!arena || arena + 4 > limit)
            return true;
        const unsigned kind = Win16Word(base + arena) & 3, next = Win16Word(base + arena + 2);
        unsigned handle = arena + 4, address = arena + 4, size = (next - arena - 4) & 0xffff, locks = 0;
        if (kind & 2)
        {
            handle = Win16Word(base + arena + 4);
            address += 2;
            size -= 2;
            unsigned char count = 0;
            Read(base + ((handle + 3) & 0xffff), &count, 1);
            locks = count;
        }
        Win16Word(entry + 4, kind ? handle : 0);
        Win16Word(entry + 6, address);
        Win16Word(entry + 8, size);
        Win16Word(entry + 0x0a, kind & 2 ? 4 : kind & 1 ? 1 : 2);
        Win16Word(entry + 0x0c, locks);
        Win16Word(entry + 0x0e, kind ? 0 : 0xff);
        Win16Word(entry + 0x10, heap);
        Win16Word(entry + 0x12, 0);
        Win16Word(entry + 0x14, next == arena ? 0 : next);
        // LocalNext fills the last arena, whose next is itself, and answers
        // FALSE for it; LocalInfo counts it.
        result = ordinal == 58 && next == arena ? 0 : 1;
        return true;
    }
    // Stack traces: a STACKTRACEENTRY (14h bytes) is the task, SS, BP, CS
    // and IP of a frame, the module and segment number of CS, and
    // FRAME_FAR 0 or FRAME_NEAR 1. StackTraceFirst starts at the frame the
    // task database keeps at SS:SP (the task's last switch: BP at 10h, IP
    // at 12h, CS at 14h of it); StackTraceCSIPFirst at the frame given.
    // StackTraceNext goes to the BP the frame saved: an odd one is a far
    // frame, and a frame is far as well when its third word is a code
    // selector the IP fits in; the walk stops at a BP not above the last one
    // or outside the stack of the segment's instance data (0Ah to 0Eh).
    case 66: // StackTraceFirst(lpStackTrace, hTask), retf 6
    case 67: // StackTraceCSIPFirst(lpStackTrace, wSS, wCS, wIP, wBP), retf 0Ch
    case 68: // StackTraceNext(lpStackTrace), retf 4
    {
        words = ordinal == 66 ? 3 : ordinal == 67 ? 6 : 2;
        const unsigned entry = frame.Pointer(ordinal == 66 ? 1 : ordinal == 67 ? 4 : 0);
        result = 0;
        if (!entry || Read32(entry) != 0x14)
            return true;
        const auto place_code = [&] {
            const unsigned cs = Win16Word(entry + 0x0a);
            Win16Word(entry + 0x0e, 0);
            Win16Word(entry + 0x10, 0);
            for (unsigned i = 0; cs && i < machine.module_count; ++i)
            {
                const auto &m = machine.modules[i];
                for (unsigned k = 1; m.handle && m.selector && k <= m.segments; ++k)
                    if (m.selector[k] && (m.selector[k] | 3) == (cs | 3))
                    {
                        Win16Word(entry + 0x0e, m.handle);
                        Win16Word(entry + 0x10, k);
                        return;
                    }
            }
        };
        const auto in_stack = [&](unsigned ss, unsigned bp) {
            const unsigned base = Win16Linear(ss, 0);
            return base && bp >= Win16Word(base + 0x0a) && bp < Win16Word(base + 0x0e);
        };
        if (ordinal == 67)
        {
            Win16Word(entry + 6, frame.Word(3));
            Win16Word(entry + 0x0a, frame.Word(2));
            Win16Word(entry + 0x0c, frame.Word(1));
            Win16Word(entry + 8, frame.Word(0));
            place_code();
            Win16Word(entry + 4, current_task());
            result = 1;
            return true;
        }
        if (ordinal == 66)
        {
            const unsigned task = frame.Word(0);
            const unsigned database = task && task == machine.task ? Win16Linear(task, 0) : 0;
            if (!database || Win16Word(database + Win98NeTask::TaskSignature) != Win98NeTask::TaskSignatureValue)
                return true;
            const unsigned ss = Win16Word(database + Win98NeTask::TaskStackSegment),
                           sp = Win16Word(database + Win98NeTask::TaskStackPointer);
            const unsigned base = Win16Linear(ss, 0);
            if (!base || sp + 0x16 > Win16Limit(ss))
                return true;
            const unsigned bp = Win16Word(base + sp + 0x10) & ~1u;
            Win16Word(entry + 4, task);
            Win16Word(entry + 6, ss);
            Win16Word(entry + 8, bp);
            Win16Word(entry + 0x0c, Win16Word(base + sp + 0x12));
            Win16Word(entry + 0x0a, Win16Word(base + sp + 0x14));
            Win16Word(entry + 0x12, 0);
            if (!bp || !in_stack(ss, bp))
                return true;
            place_code();
            result = 1;
            return true;
        }
        const unsigned ss = Win16Word(entry + 6), bp = Win16Word(entry + 8), base = Win16Linear(ss, 0);
        if (!base || bp + 6 < bp || bp + 6 > Win16Limit(ss) + 1)
            return true;
        const unsigned saved = Win16Word(base + bp), ip = Win16Word(base + bp + 2), cs = Win16Word(base + bp + 4);
        if (!saved || saved <= bp || !in_stack(ss, saved))
            return true;
        bool far = (saved & 1) != 0;
        if (!far)
        {
            const auto *code = selectors.At(cs);
            far = code && code->code && (cs & 3) == (Win16Word(entry + 0x0a) & 3) && code->limit > ip;
        }
        if (far)
            Win16Word(entry + 0x0a, cs);
        Win16Word(entry + 0x0c, ip);
        Win16Word(entry + 0x12, far ? 0 : 1);
        Win16Word(entry + 8, saved & ~1u);
        place_code();
        result = 1;
        return true;
    }
    // MemoryRead and MemoryWrite copy between a segment and a buffer as
    // TOOLHELP does, with 32-bit offsets from the base of the selector, so
    // past its limit as far as there is memory (measured: 16 bytes from
    // three below the limit of the data segment), stopping at the first
    // byte that faults; the answer is the count copied. A selector that is
    // none answers zero; a code segment is written through an alias.
    case 78: // MemoryRead(wSel, dwOffset, lpBuffer, dwcb), retf 0Eh
    case 79: // MemoryWrite(wSel, dwOffset, lpBuffer, dwcb), retf 0Eh
    {
        words = 7;
        const unsigned selector = frame.Word(6), offset = frame.Long(4), buffer = frame.Pointer(2),
                       count = frame.Long(0);
        result = 0;
        const auto *segment = selector ? selectors.At(selector) : nullptr;
        if (!segment || !buffer)
            return true;
        const unsigned at = segment->base + offset;
        unsigned copied = 0;
        for (; copied < count; ++copied)
        {
            unsigned char c = 0;
            const bool moved = ordinal == 78 ? Read(at + copied, &c, 1) && Store(buffer + copied, &c, 1)
                                             : Read(buffer + copied, &c, 1) && Store(at + copied, &c, 1);
            if (!moved)
                break;
        }
        // A fault inside the moves of four bytes leaves the last dword out.
        if (copied < count && copied < (count & ~3u))
            copied &= ~3u;
        if (ordinal == 79 && copied && segment->code)
            cpu->InvalidateCode(at, copied);
        result = copied;
        return true;
    }
    // TimerCount: the milliseconds since Windows started and those the
    // system virtual machine ran, from the timer device; TIMERINFO is 12
    // bytes (dwSize with a high word of zero).
    case 80: // TimerCount(lpTimer), retf 4
    {
        words = 2;
        const unsigned info = frame.Pointer(0);
        result = 0;
        if (!info || Read32(info) != 12)
            return true;
        const unsigned now = Api("GetTickCount", nullptr);
        Write32(info + 4, now);
        Write32(info + 8, now);
        result = 1;
        return true;
    }
    // The saved CS:IP of a task, from the frame its database keeps at SS:SP
    // (12h and 14h of it). The current task and a task without a database
    // (every task of another process here) answer zero; TaskSetCSIP
    // answers the one before and TaskSwitch refuses them.
    case 81: // TaskSetCSIP(hTask, wCS, wIP), retf 6
    case 82: // TaskGetCSIP(hTask), retf 2
    case 83: // TaskSwitch(hTask, dwNewCSIP), retf 6
    {
        words = ordinal == 82 ? 1 : 3;
        const unsigned task = frame.Word(ordinal == 82 ? 0 : 2);
        result = 0;
        (void)task;
        return true;
    }
    // The 32-bit local heaps of KERNEL (Local32Init): USER and GDI keep
    // theirs on the 32-bit side here, and no other module makes one, so a
    // heap is never found.
    case 84: // Local32Info(lpLocal32Info, hHeap), retf 6
    case 85: // Local32First(lpLocal32Entry, hHeap), retf 6
    case 86: // Local32Next(lpLocal32Entry), retf 4
        words = ordinal == 86 ? 2 : 3;
        result = 0;
        return true;
    // ClassFirst and ClassNext walk USER's list of the classes of the system,
    // the newest first (measured in Windows 98 SE: ToolTips, #32771, Message,
    // #32769, MDIClient, ComboBox, ComboLBox, ScrollBar, ListBox, Edit,
    // #32770, Static, Button, #32768); a program's own classes are in lists of
    // their own and are not walked. CLASSENTRY is 108h bytes: hInst at 4, the
    // name at 6, the place of the next at 106h.
    case 69: // ClassFirst(lpClass), retf 4
    case 70: // ClassNext(lpClass), retf 4
    {
        words = 2;
        const unsigned entry = frame.Pointer(0);
        result = 0;
        if (!entry || Read32(entry) != 0x108)
            return true;
        const unsigned after = ordinal == 70 ? Win16Word(entry + 0x106) : 0;
        if (ordinal == 70 && !after)
            return true;
        unsigned instance = 0;
        char name[256] = {};
        const unsigned record = User::SystemClassNext(after, instance, name, sizeof name);
        if (!record)
            return true;
        Win16Word(entry + 4, instance == 0xffffffffu || instance > 0xffff ? Win16SystemModule("USER") : instance);
        Store(entry + 6, name, (unsigned)strlen(name) + 1);
        Win16Word(entry + 0x106, record);
        result = 1;
        return true;
    }
    // TerminateApp(hTask, wFlags): ends a task as a fault of its own would,
    // with no box for NO_UAE_BOX (1). Another task ends in its process.
    case 77: // TerminateApp(hTask, wFlags), retf 4
    {
        words = 2;
        const unsigned task = frame.Word(1);
        result = 0;
        if (!task || task == current_task())
        {
            Win16ToolhelpNotify(5, 0xff);
            exit_code = 0xff;
            state = Exited;
            if (user_initialized)
                User::DestroyProcessWindows(process_id);
            return true;
        }
        Win16TerminateTask(task);
        return true;
    }
    case ExitGate:
    {
        // The end of a task that INT 21h function 4Ch asked for, moved here
        // so the NFY_EXITTASK callbacks can run (Win16ToolhelpExit).
        const unsigned code = Register(Reg::Eax) & 255;
        Win16ToolhelpNotify(5, code);
        if (state == Failed)
            return false;
        result = Register(Reg::Eax) & 0xffff;
        exit_code = code;
        state = Exited;
        if (user_initialized)
            User::DropPointerLevel(process_id, 0); // USER,
        if (user_initialized)
            User::DestroyProcessWindows(process_id); // USER
        return true;
    }
    case PassGate:
    {
        // An interrupt callback that passed the interrupt on returned with
        // `retf` to here: SS:SP holds AX, the interrupt number, the handle
        // (the place of the callback in the list), IP, CS and the flags. The
        // next callback gets the same frame; after the last one the fault
        // stands where it was, and the port stops with its diagnosis.
        const unsigned ss = Register(Reg::Ss), sp = Register(Reg::Esp) & 0xffff;
        const unsigned base = Win16Linear(ss, 0);
        const unsigned ax = Win16Word(base + sp), number = Win16Word(base + ((sp + 2) & 0xffff)),
                       handle = Win16Word(base + ((sp + 4) & 0xffff));
        const unsigned ip = Win16Word(base + ((sp + 6) & 0xffff)), cs = Win16Word(base + ((sp + 8) & 0xffff)),
                       flags = Win16Word(base + ((sp + 10) & 0xffff));
        const Win16Machine::ToolhelpRecord *next = nullptr;
        for (const auto &record : machine.toolhelp_interrupt)
            if (record.task && record.order > handle && (!next || record.order < next->order))
                next = &record;
        result = ax | (Register(Reg::Edx) & 0xffff) << 16;
        if (next)
        {
            const unsigned pass = Win16GatePointer(Win16Gate("TOOLHELP", nullptr, PassGate));
            const unsigned top = (sp - 4) & 0xffff;
            Win16Word(base + ((sp + 4) & 0xffff), next->order);
            Win16Word(base + top, pass & 0xffff);
            Win16Word(base + ((top + 2) & 0xffff), pass >> 16);
            machine.throw_pending = 1;
            machine.throw_ss = ss;
            machine.throw_sp = top;
            machine.throw_cs = next->procedure >> 16;
            machine.throw_ip = next->procedure & 0xffff;
            return true;
        }
        Register(Reg::Eax, (Register(Reg::Eax) & 0xffff0000u) | ax);
        Register(Reg::Esp, (Register(Reg::Esp) & 0xffff0000u) | ((sp + 12) & 0xffff));
        Register(Reg::Cs, cs);
        Register(Reg::Eip, ip);
        Register(Reg::Eflags, (Register(Reg::Eflags) & 0xffff0000u) | flags);
        return Win16FaultStop(number);
    }
    default:
    {
        char text[160];
        snprintf(text, sizeof text, "Win16 TOOLHELP ordinal %u is not ported yet", ordinal);
        Fail(text);
        return false;
    }
    }
}
} // namespace X86
