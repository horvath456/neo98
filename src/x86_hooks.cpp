// SPDX-License-Identifier: GPL-2.0-or-later
// Native in-process providers for implemented USER hook chains.
#include "x86_app.h"
#include "arm64_cpu.h"
#include "win98_cbt_hooks.h"
#include "win16_machine.h"
#include "user.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
namespace X86
{
namespace
{
// A hook for all threads of the session. Windows keeps the DLL and the
// procedure and loads the DLL into every process an event of the hook's type
// happens in. A DLL is code for one kind of processor: a process of the other
// kind (ARM64 beside x86) cannot load it, and the hook is not called there.
//
// A hook for one thread of another process is kept here as well. Measured in
// Windows 98 SE (tools/thread_hook_fixture.c): its module comes into that
// process with the first event of the thread, it stands before the hooks of
// the session, the latest first, it stays when the program that set it ends
// and goes with the thread.
struct SessionHook
{
    unsigned id = 0;
    unsigned handle = 0; // the same in every process
    unsigned thread = 0; // the thread of another process it is for, or 0
    int type = 0;
    Application *owner = nullptr; // of a hook for the session: it ends with this process
    bool arm64 = false;
    bool program = false; // the procedure lies in the program `module`, no DLL
    unsigned offset = 0; // of the procedure in its module
    int kind = -1;       // of the procedure, for an ARM64 module (Arm64::CallbackTarget)
    char module[260] = {};
};
constexpr unsigned Missing = Application::ModuleCapacity;
SessionHook session_hooks[Application::SessionHookCapacity];
unsigned session_hook_serial = 0, session_hook_generation = 0;
// The journal hooks of the session. Windows 98 calls a journal hook in the
// thread that set it, when that thread reads its messages, whichever thread
// takes the input: a record hook gets the events another thread read once
// the thread that set it calls GetMessage or PeekMessage, and a playback
// hook plays nothing while that thread waits outside a message wait
// (measured, tools/hook_types_fixture.c, record.thread and
// playback.thread). The procedure lies in the program or a DLL; the entry
// of the hook is in the global chain of its own process.
struct JournalHook
{
    unsigned handle = 0; // of the entry in the owner's global chain
    int type = 0;        // 0 record, 1 playback
    Application *owner = nullptr;
    unsigned thread = 0; // the thread that set it, which calls it
    bool primed = false, waiting = false;
    unsigned long long due = 0; // playback: when the hook said to wait until
};
JournalHook journal_hooks[8];
// The events a record hook has yet to hear, for the thread that set it.
struct JournalEvent
{
    Application *owner = nullptr;
    unsigned thread = 0, data[5] = {};
};
JournalEvent journal_events[128];
unsigned journal_event_count = 0;
Application *journal_serving = nullptr;
unsigned journal_serving_thread = 0;
bool journal_host_control = false, journal_host_alt = false;
void JournalQueue(Application *owner, unsigned thread, const unsigned (&data)[5])
{
    if (journal_event_count == sizeof journal_events / sizeof journal_events[0])
    {
        // A thread that never reads its messages: the oldest event goes.
        for (unsigned i = 1; i < journal_event_count; ++i) journal_events[i - 1] = journal_events[i];
        --journal_event_count;
    }
    auto &e = journal_events[journal_event_count++];
    e.owner = owner;
    e.thread = thread;
    for (unsigned i = 0; i < 5; ++i) e.data[i] = data[i];
}
void JournalPlaybackChanged()
{
    bool on = false;
    for (const auto &j : journal_hooks) on = on || (j.handle && j.type == 1);
    User::SetJournalPlayback(on);
}
} // namespace
struct Application::HookEnvironment final : Win98Hooks::Environment
{
    Application &app;
    // Every use of the chains begins here, so this is where a process catches
    // up with the hooks of the session.
    explicit HookEnvironment(Application &a) : app(a)
    {
        if (app.session_hooks_seen != session_hook_generation) app.SyncSessionHooks();
    }
    HookSlot *Slot(unsigned h) const
    {
        if (!h)
            return nullptr;
        for (auto &slot : app.hooks)
            if (slot.handle == h)
                return &slot;
        return nullptr;
    }
    unsigned TaskIndex(unsigned task) const
    {
        for (unsigned i = 0; task && i < Application::ThreadCapacity; ++i)
            if (app.threads[i].id == task)
                return i + 1;
        return 0;
    }
    unsigned OwnerIndex(unsigned task) const
    {
        for (unsigned i = 1; task && i < 129; ++i)
            if (app.hook_owners[i] == task)
                return i;
        return 0;
    }
    bool AddOwner(unsigned task)
    {
        if (OwnerIndex(task))
            return true;
        for (unsigned i = 1; i < 129; ++i)
            if (!app.hook_owners[i])
            {
                app.hook_owners[i] = task;
                return true;
            }
        return false;
    }
    bool Valid(unsigned h) const override { return Slot(h) != nullptr; }
    Win98Hooks::Record Read(unsigned h) const override
    {
        auto *slot = Slot(h);
        return slot ? slot->record : Win98Hooks::Record{};
    }
    void Write(unsigned h, const Win98Hooks::Record &r) override
    {
        if (auto *slot = Slot(h))
            slot->record = r;
    }
    unsigned Head(int type, unsigned task) const override
    {
        const auto owner = OwnerIndex(task);
        return type >= -1 && type <= 12 && (!task || owner) ? app.hook_heads[owner][type + 1] : 0;
    }
    void SetHead(int type, unsigned task, unsigned h) override
    {
        app.hook_heads[OwnerIndex(task)][type + 1] = h;
    }
    unsigned CurrentTask() const override { return app.ThreadId(); }
    unsigned TaskFlags(unsigned) const override { return 0; }
    unsigned CurrentHook(unsigned task) const override { return app.current_hooks[TaskIndex(task)]; }
    void SetCurrentHook(unsigned task, unsigned h) override { app.current_hooks[TaskIndex(task)] = h; }
    bool DebugPresent(unsigned) const override { return false; } // WH_DEBUG registration is unavailable.
    unsigned DebugHook(unsigned, int, unsigned, unsigned) override { return 0; }
    unsigned Callback(unsigned, unsigned procedure, int code, unsigned wp, unsigned lp) override
    {
        const unsigned args[] = {static_cast<unsigned>(code), wp, lp};
        return app.Call(procedure, args, 3);
    }
    void Dispose(unsigned h) override
    {
        if (auto *slot = Slot(h))
        {
            const auto owner = OwnerIndex(slot->record.task);
            *slot = {};
            if (owner)
            {
                for (auto head : app.hook_heads[owner])
                    if (head)
                        return;
                app.hook_owners[owner] = 0;
            }
        }
    }
    bool HooksDisabled() const override { return false; }
};
#include "x86_cbt_hooks.inc"
// The type of the hook this thread is dispatching. The 16-bit callback needs it
// to know whether lParam points to a structure it has to narrow.
int Application::CurrentHookType() const
{
    const unsigned handle = current_hooks[current_thread + 1];
    if (!handle)
        return -2;
    for (const auto &slot : hooks)
        if (slot.handle == handle)
            return slot.record.type;
    return -2;
}
unsigned Application::MessageHook(int type, int code, unsigned wp, unsigned message)
{
    HookEnvironment e(*this);
    return Win98Hooks::Dispatch(e, Win98Hooks::First(e, type), code, wp, message);
}
bool Application::FilterMessage(User::Message &message, int code)
{
    return (MessageHook(-1, code, 0, message) & 0xffff) != 0;
}
unsigned Application::MessageHook(int type, int code, unsigned wp, User::Message &message)
{
    HookEnvironment e(*this);
    if (!Win98Hooks::First(e, type) && (type != -1 || !Win98Hooks::First(e, 6)))
        return 0;
    const unsigned scratch = Allocate(sizeof message);
    if (!scratch)
    {
        Fail("Hook message buffer allocation failed");
        return 0;
    }
    Store(scratch, &message, sizeof message);
    const unsigned result =
        type == -1 ? Win98Hooks::Filter(e, scratch, code) : MessageHook(type, code, wp, scratch);
    if (state != Failed)
        Read(scratch, &message, sizeof message);
    Free(scratch);
    return result;
}
// An entry in the chain of `thread`, or in the global chain of this process.
unsigned Application::LinkHook(HookEnvironment &e, unsigned handle, int type, unsigned thread, unsigned procedure)
{
    for (auto &slot : hooks)
        if (!slot.handle)
        {
            slot.handle = handle;
            slot.record = {};
            slot.record.type = type;
            slot.record.task = thread;
            slot.record.procedure = procedure;
            Win98Hooks::Link(e, handle);
            return handle;
        }
    return 0;
}
// Brings the global chain of this process in step with the hooks of the
// session: a mirror entry for each hook whose module this process can run,
// with the module loaded here and the procedure at its place in it; gone
// hooks lose their entry.
void Application::SyncSessionHooks()
{
    // A thread that has ended runs no more guest code. Its cleanup still
    // walks the chains (RemoveThreadHooks), but a hook DLL loaded there could
    // not run its DLL_PROCESS_ATTACH (Call returns 0 on a finished thread),
    // and the hook would stay refused for the whole process: MSIDLE.DLL of
    // IE 5.01 in Explorer. The next live thread that uses a chain
    // catches up.
    if (session_hooks_busy || threads[current_thread].done) return;
    session_hooks_busy = true;
    session_hooks_seen = session_hook_generation;
    HookEnvironment e(*this);
    for (auto &mirror : session_hook_mirrors)
    {
        if (!mirror.session) continue;
        bool alive = false;
        for (const auto &hook : session_hooks) alive = alive || hook.id == mirror.session;
        if (alive) continue;
        Win98Hooks::Remove(e, mirror.local);
        mirror = {};
    }
    // USER looks for the hook's module in the current process whatever its
    // kind and, when it is not there, loads it by name with KERNEL.452 and
    // calls the procedure at its place in the new image. That holds for the
    // process of a 16-bit program, where the module is loaded on the flat
    // stack of the thread, as LoadLibraryEx32W does it, and for the MS-DOS
    // window: in Windows 95 and 98 the hooks of the session are called for it
    // and for its property sheet in the process of its WINOLDAP task. Here the
    // DOS process has run native code only; the first x86 module it loads,
    // the hook's, brings its processor (Application::AttachProcessor).
    const bool able = (HasProcessor() || dos_vm) && state != Failed && state != Exited;
    bool waiting = false; // a hook for another thread of this process is not in its chain yet
    for (unsigned last = 0; able;)
    {
        // In the order they were set. By value: loading a module runs guest
        // code, and the table may change.
        SessionHook hook;
        for (const auto &candidate : session_hooks)
            if (candidate.id > last && (!hook.id || candidate.id < hook.id)) hook = candidate;
        if (!hook.id) break;
        last = hook.id;
        if (hook.arm64 != Arm64Process()) continue;
        bool mirrored = false;
        for (const auto &mirror : session_hook_mirrors) mirrored = mirrored || mirror.session == hook.id;
        if (mirrored) continue;
        if (hook.thread)
        {
            const unsigned task = e.TaskIndex(hook.thread);
            if (!task || threads[task - 1].done) continue;
            // The module comes in with the first event of the thread itself.
            if (ThreadId() != hook.thread) { waiting = true; continue; }
            if (hook.program)
            {
                // The procedure of a program: at its place in this process
                // when that runs the same program, else nowhere.
                unsigned local = 0;
                if (!strcasecmp(hook.module, modules[0].path) && e.AddOwner(hook.thread))
                    local = LinkHook(e, hook.handle, hook.type, hook.thread,
                                     Arm64::CallbackEntry(*cpu, image.Base() + hook.offset, hook.kind));
                for (auto &mirror : session_hook_mirrors)
                    if (!mirror.session) { mirror = {hook.id, local}; break; }
                continue;
            }
        }
        const unsigned saved_error = last_error;
        CpuContext *flat = nullptr;
        unsigned flat_top = 0;
        if (!Win16FlatEnter(flat, flat_top)) break;
        const unsigned index = LoadModule(hook.module, Missing);
        const bool loaded = index != Missing && InitializeModule(index);
        Win16FlatLeave(flat, flat_top);
        if (state == Failed || state == Exited) break;
        if (!loaded)
        {
            // Windows goes on without the hook in a process the DLL does not load into.
            if (log)
            {
                char text[400];
                snprintf(text, sizeof text, "Session hook: %s does not load into this process (error %u)", hook.module, last_error);
                log(text);
            }
            last_error = saved_error;
            // Remembered as tried: an entry without a local hook.
            for (auto &mirror : session_hook_mirrors)
                if (!mirror.session) { mirror = {hook.id, 0}; break; }
            continue;
        }
        last_error = saved_error;
        // The hook holds the module for as long as the process lives.
        ++modules[index].references;
        if (hook.thread && !e.AddOwner(hook.thread)) continue;
        const unsigned local = LinkHook(e, hook.handle, hook.type, hook.thread,
                                        Arm64::CallbackEntry(*cpu, modules[index].handle + hook.offset, hook.kind));
        if (!local) continue;
        for (auto &mirror : session_hook_mirrors)
            if (!mirror.session) { mirror = {hook.id, local}; break; }
    }
    // The other thread brings its hook in when it uses the chains.
    if (waiting) session_hooks_seen = ~session_hook_generation;
    session_hooks_busy = false;
}
// The hooks of the whole session for System Information's "System Hooks"
// (UserSeeUserDo 16 and 14), each with its process and its module. USER's
// table of chains holds only the hooks of the whole system; a hook of a task
// or a thread is in its queue's own table and not listed (measured: two
// hooks of a 16-bit task and one of a 32-bit thread, and the page lists
// none). MSISYS itself leaves out the shell hook of Explorer.
unsigned Application::HookCensus(HookCensusRow *rows, unsigned capacity)
{
    unsigned count = 0;
    const auto module_of = [](Application *app, unsigned procedure, char *path, unsigned size) {
        path[0] = 0;
        if (app->win16.state && !app->win16.state->hosted && app->win16.state->module_count)
        {
            snprintf(path, size, "%s", app->win16.state->modules[0].path);
            return;
        }
        for (const auto &m : app->modules)
            if (m.handle && m.pe && procedure >= m.handle && procedure - m.handle < m.pe->SizeOfImage())
            {
                snprintf(path, size, "%s", m.path);
                return;
            }
        snprintf(path, size, "%s", app->program_name);
    };
    // A hook of the global chain of a process that no hook of the session
    // stands behind (the session's are listed once, below).
    const unsigned processes = User::ProcessContextCount();
    for (unsigned p = 0; p < processes && count < capacity; ++p)
    {
        auto *app = static_cast<Application *>(User::ProcessContextAt(p));
        if (!app || app->state == Exited || app->state == Failed)
            continue;
        for (const auto &slot : app->hooks)
        {
            if (!slot.handle || count == capacity || slot.record.task || slot.record.type < -1 || slot.record.type > 12)
                continue;
            bool mirror = false;
            for (const auto &m : app->session_hook_mirrors)
                mirror = mirror || (m.session && m.local == slot.handle);
            if (mirror)
                continue;
            auto &row = rows[count++];
            row.type = slot.record.type;
            row.owner = app;
            module_of(app, slot.record.procedure, row.module, sizeof row.module);
        }
    }
    for (const auto &hook : session_hooks)
        if (hook.id && !hook.thread && hook.owner && count < capacity && hook.type >= -1 && hook.type <= 12)
        {
            auto &row = rows[count++];
            row.type = hook.type;
            row.owner = hook.owner;
            snprintf(row.module, sizeof row.module, "%s", hook.module);
        }
    return count;
}
// The process ends: the hooks it set for the session end with it. A hook it
// set for a thread of another process stays until that thread ends; one for a
// thread of this process ends with the thread (RemoveThreadHooks), at the
// latest when the process is gone.
void Application::RemoveSessionHooks(bool process_gone)
{
    ForgetJournal(0, 0);
    for (auto &hook : session_hooks)
    {
        if (!hook.id) continue;
        bool ends = !hook.thread && hook.owner == this;
        if (hook.thread && process_gone)
            for (const auto &thread : threads) ends = ends || thread.id == hook.thread;
        if (hook.thread && hook.owner == this) hook.owner = nullptr;
        if (ends)
        {
            hook = {};
            ++session_hook_generation;
        }
    }
}
// The process of a live thread, of the whole session.
Application *Application::HookThreadOwner(unsigned thread)
{
    if (!thread) return nullptr;
    for (Application *process : session_processes)
    {
        if (!process || process->state == Exited || process->state == Failed) continue;
        for (const auto &t : process->threads)
            if (t.id == thread && !t.done) return process;
    }
    return nullptr;
}
// A hook handle is a handle of the session: the DLL of a hook keeps it in a
// shared section and calls the next hook with it in whichever process it
// runs. The low word counts round and passes over the handles in use.
unsigned Application::NewHookHandle()
{
    static unsigned serial = 0;
    for (unsigned tried = 0; tried < 65535; ++tried)
    {
        serial = serial >= 65535 ? 1 : serial + 1;
        const unsigned handle = 0x4b480000 | serial;
        bool taken = false;
        for (const auto &hook : session_hooks) taken = taken || (hook.id && hook.handle == handle);
        for (const Application *process : session_processes)
            if (process)
                for (const auto &slot : process->hooks) taken = taken || slot.handle == handle;
        if (!taken) return handle;
    }
    return 0;
}
// SetWindowsHookEx for a thread of another process.
unsigned Application::SetForeignThreadHook(int type, unsigned address, unsigned module, unsigned thread)
{
    // A 16-bit procedure belongs to the task of its program.
    if (Win16IsMark(address)) return 0;
    if (!virtual_memory.Executable(address))
    {
        last_error = 87;
        return 0;
    }
    int kind = -1;
    const unsigned procedure = Arm64::CallbackTarget(*cpu, address, kind);
    // Windows takes a hook without a module and calls the bare address in the
    // other process, which holds the same code there only when it runs the
    // same program. A procedure in a DLL is taken as if the DLL was named.
    // modules[0] is the program.
    unsigned index = Missing;
    for (unsigned i = 0; i < module_watermark; ++i)
        if ((!i || modules[i].kind == 3) && modules[i].pe && procedure >= modules[i].handle &&
            procedure - modules[i].handle < modules[i].pe->SizeOfImage())
            index = i;
    if (index == Missing || (module && module != modules[index].handle))
    {
        last_error = 1428;
        return 0;
    }
    for (auto &hook : session_hooks)
    {
        if (hook.id) continue;
        const unsigned handle = NewHookHandle();
        if (!handle) break;
        hook = {};
        hook.id = ++session_hook_serial;
        hook.handle = handle;
        hook.thread = thread;
        hook.type = type;
        hook.owner = this;
        hook.arm64 = Arm64Process();
        hook.program = !index;
        hook.offset = procedure - modules[index].handle;
        hook.kind = kind;
        snprintf(hook.module, sizeof hook.module, "%s", modules[index].path);
        ++session_hook_generation;
        return handle;
    }
    last_error = 8;
    return 0;
}
void Application::RemoveThreadHooks(unsigned thread)
{
    // The journal hooks the thread set go with it.
    for (const auto &j : journal_hooks)
        if (j.handle && j.owner == this && j.thread == thread)
        {
            const unsigned handle = j.handle;
            ForgetJournal(handle, 0);
            HookEnvironment e(*this);
            Win98Hooks::Remove(e, handle);
        }
    HookEnvironment e(*this);
    for (auto &slot : hooks)
        if (slot.handle && slot.record.task == thread)
            Win98Hooks::Remove(e, slot.handle);
    // Those another process set for this thread go with it as well.
    for (auto &hook : session_hooks)
        if (hook.id && hook.thread == thread)
        {
            for (auto &mirror : session_hook_mirrors)
                if (mirror.session == hook.id) mirror = {};
            hook = {};
            ++session_hook_generation;
        }
}
// The journal entry of a hook that goes: `handle` of this process, or every
// hook of this process when it is 0 and `thread` is 0. A playback hook that
// goes starts USER's quiet time (User::SetJournalPlayback).
void Application::ForgetJournal(unsigned handle, unsigned thread)
{
    bool playback = false;
    for (auto &j : journal_hooks)
        if (j.handle && j.owner == this && (!handle || j.handle == handle) && (!thread || j.thread == thread))
        {
            playback = playback || j.type == 1;
            j = {};
        }
    bool left = false;
    for (const auto &j : journal_hooks) left = left || (j.handle && j.owner == this && j.type == 0);
    if (!left)
    {
        unsigned kept = 0;
        for (unsigned i = 0; i < journal_event_count; ++i)
            if (journal_events[i].owner != this) journal_events[kept++] = journal_events[i];
        journal_event_count = kept;
    }
    if (playback) JournalPlaybackChanged();
}
bool Application::JournalPlaybackOn()
{
    for (const auto &j : journal_hooks)
        if (j.handle && j.type == 1) return true;
    return false;
}
bool Application::JournalAny()
{
    for (const auto &j : journal_hooks)
        if (j.handle) return true;
    return false;
}
// An event taken from the input queue, for the record hooks of the session
// (WH_JOURNALRECORD): an EVENTMSG (message, paramL, paramH, time, hwnd) as
// Windows 98 SE records it (tools/hook_types_fixture.c): a key with the
// virtual key in the low byte of paramL and the scan code in the high one,
// paramH the repeat count with 8000h for an extended key, no window; a move
// with the point on the screen and no window; a button with the point and
// the window under it, and a move after a button went up. Each record hook
// hears it in the thread that set it (ServeJournal).
void Application::JournalRecord(const User::InputPacket &packet)
{
    bool any = false;
    for (const auto &j : journal_hooks) any = any || (j.handle && j.type == 0);
    if (!any) return;
    unsigned events[8][5] = {};
    unsigned count = 0;
    const unsigned time = packet.milliseconds ? packet.milliseconds : TickCount();
    if (packet.kind == 1)
    {
        const unsigned vk = packet.key & 0xff, scan = (packet.parameter >> 16) & 0xff;
        const unsigned extended = (packet.parameter >> 24) & 1;
        const unsigned repeat = packet.parameter & 0x7fff ? packet.parameter & 0x7fff : 1;
        const unsigned message = packet.message ? packet.message : 0x100;
        events[count][0] = message;
        events[count][1] = vk | scan << 8;
        events[count][2] = repeat | (extended ? 0x8000u : 0u);
        events[count][3] = time;
        events[count++][4] = 0;
    }
    else if (packet.kind == 2)
    {
        if (packet.moved && !packet.changed)
        {
            const unsigned move[5] = {0x200, unsigned(packet.x), unsigned(packet.y), time, 0};
            for (unsigned i = 0; i < 5; ++i) events[count][i] = move[i];
            ++count;
        }
        static const struct { unsigned bit, down, up; } buttons[] = {{1, 0x201, 0x202}, {2, 0x204, 0x205}, {4, 0x207, 0x208}};
        bool released = false;
        for (const auto &b : buttons)
        {
            if (!(packet.changed & b.bit)) continue;
            const bool down = (packet.buttons & b.bit) != 0;
            released = released || !down;
            events[count][0] = down ? b.down : b.up;
            events[count][1] = unsigned(packet.x);
            events[count][2] = unsigned(packet.y);
            events[count][3] = time;
            events[count++][4] = User::PacketWindow(packet);
        }
        if (released)
        {
            const unsigned move[5] = {0x200, unsigned(packet.x), unsigned(packet.y), time, 0};
            for (unsigned i = 0; i < 5; ++i) events[count][i] = move[i];
            ++count;
        }
    }
    // One event per process with a record hook, for the thread of the hook
    // at the head of its chain, which hands it on with CallNextHookEx.
    for (unsigned k = 0; k < sizeof journal_hooks / sizeof journal_hooks[0]; ++k)
    {
        const auto &j = journal_hooks[k];
        if (!j.handle || j.type) continue;
        bool later = false;
        for (unsigned m = k + 1; m < sizeof journal_hooks / sizeof journal_hooks[0]; ++m)
            later = later || (journal_hooks[m].handle && !journal_hooks[m].type && journal_hooks[m].owner == j.owner);
        if (later) continue;
        for (unsigned i = 0; i < count; ++i) JournalQueue(j.owner, j.thread, events[i]);
    }
}
// Whether the thread has journal work: events for its record hook, or a
// playback hook of its that may be asked for the next event.
bool Application::JournalReady(unsigned index)
{
    if (index >= ThreadCapacity) return false;
    const unsigned id = threads[index].id;
    for (unsigned i = 0; i < journal_event_count; ++i)
        if (journal_events[i].owner == this && journal_events[i].thread == id) return true;
    for (const auto &j : journal_hooks)
        if (j.handle && j.type == 1 && j.owner == this && j.thread == id && (!j.waiting || Now() >= j.due))
            return true;
    return false;
}
// The journal work of this thread, at the start of each reading of its
// messages (PeekMessage, GetMessage): the record events it has to hear and
// one event of its playback hook. Windows 98 asks a playback hook for the
// event with HC_GETNEXT, once more for the first event after the hook was
// set, plays it when the answer is 0 or the time it named has passed, and
// then tells the hook with HC_SKIP (measured: g0 g0 s0 g1 s1 ... for keys,
// one HC_GETNEXT more before a mouse move). The
// event goes into the input of the session as the devices' would, which are
// off meanwhile.
void Application::ServeJournal()
{
    if (!journal_event_count && !JournalPlaybackOn()) return;
    const unsigned me = ThreadId();
    if (journal_serving == this && journal_serving_thread == me) return; // the hook reads its messages
    if (state == Failed || state == Exited || threads[current_thread].done) return;
    struct Serving
    {
        Application *app;
        unsigned thread;
        Serving(Application *a, unsigned t) : app(journal_serving), thread(journal_serving_thread)
        {
            journal_serving = a;
            journal_serving_thread = t;
        }
        ~Serving()
        {
            journal_serving = app;
            journal_serving_thread = thread;
        }
    } serving(this, me);
    const unsigned scratch = Allocate(20);
    if (!scratch)
        return;
    for (unsigned i = 0; i < journal_event_count && state != Failed && state != Exited;)
    {
        if (journal_events[i].owner != this || journal_events[i].thread != me)
        {
            ++i;
            continue;
        }
        unsigned data[5];
        for (unsigned k = 0; k < 5; ++k) data[k] = journal_events[i].data[k];
        for (unsigned k = i + 1; k < journal_event_count; ++k) journal_events[k - 1] = journal_events[k];
        --journal_event_count;
        Store(scratch, data, sizeof data);
        MessageHook(0, 0, 0, scratch); // HC_ACTION
    }
    const auto find = [&](unsigned handle) -> JournalHook * {
        for (auto &j : journal_hooks)
            if (j.handle && j.type == 1 && j.owner == this && j.thread == me && (!handle || j.handle == handle))
                return &j;
        return nullptr;
    };
    JournalHook *playback = find(0);
    if (playback && (!playback->waiting || Now() >= playback->due) && state != Failed && state != Exited)
    {
        const unsigned handle = playback->handle;
        const unsigned zero[5] = {};
        Store(scratch, zero, sizeof zero);
        if (!playback->primed)
        {
            playback->primed = true;
            MessageHook(1, 1, 0, scratch); // HC_GETNEXT
        }
        const unsigned wait = (playback = find(handle)) && state != Failed ? MessageHook(1, 1, 0, scratch) : 0;
        if ((playback = find(handle)) && state != Failed && state != Exited)
        {
            if (wait && wait < 0x80000000u)
            {
                playback->waiting = true;
                playback->due = Now() + (unsigned long long)wait * 1000;
            }
            else
            {
                playback->waiting = false;
                unsigned event[5] = {};
                Read(scratch, event, sizeof event);
                // A mouse move is asked for once more before it is played
                // (measured: g0 g0 g0 s0 for a move first, g0 g0 s0 for a
                // key).
                if (event[0] == 0x200)
                {
                    MessageHook(1, 1, 0, scratch); // HC_GETNEXT
                    if (!(playback = find(handle)) || state == Failed || state == Exited)
                    {
                        if (state != Failed) Free(scratch);
                        return;
                    }
                    Read(scratch, event, sizeof event);
                }
                JournalPlay(event);
                if (find(handle) && state != Failed && state != Exited)
                    MessageHook(1, 2, 0, 0); // HC_SKIP
            }
        }
    }
    if (state != Failed) Free(scratch);
}
// An event of a playback hook, put into the input of the session: a key
// becomes WM_KEYDOWN or WM_KEYUP of the focus with lParam's high word paramH
// (scan code, extended bit), a mouse event moves the pointer to paramL,
// paramH on the screen and presses or releases its button (measured:
// playback.keys, playback.mouse).
void Application::JournalPlay(const unsigned (&event)[5])
{
    struct Injected { unsigned &depth; Injected(unsigned &d) : depth(d) { ++depth; } ~Injected() { --depth; } } injected(injected_input);
    const unsigned message = event[0];
    if (message >= 0x100 && message <= 0x108)
    {
        const unsigned vk = event[1] & 0xff, high = event[2];
        const bool up = message == 0x101 || message == 0x105;
        unsigned character = 0;
        if (!up)
        {
            const unsigned arguments[] = {vk, 2};
            character = KeyboardGameApi("MapVirtualKeyA", arguments) & 255;
        }
        RawKey(vk, character, !up, high & 0xff, (high >> 8) & 1);
        return;
    }
    if (message < 0x200 || message > 0x209) return;
    unsigned buttons = User::PhysicalMouseButtons();
    switch (message)
    {
    case 0x201: case 0x203: buttons |= 1; break;
    case 0x202: buttons &= ~1u; break;
    case 0x204: case 0x206: buttons |= 2; break;
    case 0x205: buttons &= ~2u; break;
    case 0x207: case 0x209: buttons |= 4; break;
    case 0x208: buttons &= ~4u; break;
    default: break;
    }
    injected_move = true;
    MouseButtons(int(event[1]), int(event[2]), buttons);
    injected_move = false;
}
// A key of the devices while journal hooks are set. Ctrl+Esc and
// Ctrl+Alt+Del end every journal hook of the session and post
// WM_CANCELJOURNAL to the thread of each; while a playback hook is set the
// devices are off otherwise: true drops the key.
bool Application::JournalHostKey(unsigned key, bool down)
{
    if (key == 0x11 || key == 0xa2 || key == 0xa3) journal_host_control = down;
    if (key == 0x12 || key == 0xa4 || key == 0xa5) journal_host_alt = down;
    if (down && journal_host_control && (key == 0x1b || (key == 0x2e && journal_host_alt)))
    {
        for (auto &j : journal_hooks)
        {
            if (!j.handle) continue;
            Application *owner = j.owner;
            const unsigned handle = j.handle, thread = j.thread;
            owner->ForgetJournal(handle, 0);
            // The entry stays in the owner's chain without its procedure;
            // only ServeJournal calls the journal chains.
            for (auto &slot : owner->hooks)
                if (slot.handle == handle) slot.record.procedure = 0;
            User::PostThreadMessage(thread, 0x4b, 0, 0); // WM_CANCELJOURNAL
        }
        return false;
    }
    return JournalPlaybackOn();
}
// WH_KEYBOARD and WH_MOUSE run while GetMessage or PeekMessage hands an
// input message of the devices to the thread: HC_ACTION for a removed
// message, HC_NOREMOVE otherwise. A non-zero answer discards the message.
// WH_KEYBOARD carries the virtual key and the key data, WH_MOUSE the message
// number and a MOUSEHOOKSTRUCT (point, window, hit-test code, extra
// information). The emulation layer of the original DINPUT reads the
// keyboard this way when DINPUT.VXD is absent. A key or mouse message posted
// to a window, by its own thread, another thread or another process, passes
// neither hook; keybd_event, mouse_event and SendInput are input of the
// devices (measured in Windows 98 SE under QEMU, tools/hook_types_fixture.c,
// docs/HOOK-TYPES.md).
bool Application::cursor_event_pending = false;
bool Application::InputHook(const User::Message &message, bool removed, bool hardware)
{
    const bool key = message.message >= 0x100 && message.message <= 0x108;
    const bool mouse = (message.message >= 0x200 && message.message <= 0x209) ||
                       (message.message >= 0xa0 && message.message <= 0xa9);
    if ((message.message == 0x200 || message.message == 0xa0) && cursor_event_pending)
    {
        cursor_event_pending = false;
        WinEventNotify(0x800b, 0, 0xfffffff7u, 0, false);
        if (state == Failed || state == Exited) return false;
    }
    if (!hardware) return false;
    HookEnvironment e(*this);
    if (key && Win98Hooks::First(e, 2))
        return MessageHook(2, removed ? 0 : 3, message.wparam, message.lparam) != 0;
    if (!mouse || !Win98Hooks::First(e, 7)) return false;
    const unsigned scratch = Allocate(20);
    if (!scratch) { Fail("Mouse hook buffer allocation failed"); return false; }
    const unsigned hit = mouse && message.message < 0x200 ? message.wparam : 1; // HTCLIENT
    const unsigned record[5] = {(unsigned)message.x, (unsigned)message.y, message.hwnd, hit, 0};
    Store(scratch, record, sizeof record);
    const unsigned result = MessageHook(7, removed ? 0 : 3, message.message, scratch);
    Free(scratch);
    return result != 0;
}
// WH_CALLWNDPROC runs before a sent message reaches its window procedure,
// lParam points to a CWPSTRUCT (lParam, wParam, message, hwnd). The answer
// is ignored. Measured in Windows 98 SE (tools/hook_types_fixture.c): the
// hooks are those of the sending thread, wParam is 0 for a window of that
// thread and 1 for a window of another thread, whose own hooks are not
// called.
void Application::CallWndProcHook(unsigned hwnd, unsigned message, unsigned wp, unsigned lp, unsigned other_thread)
{
    HookEnvironment e(*this);
    if (!Win98Hooks::First(e, 4)) return;
    const unsigned scratch = Allocate(16);
    if (!scratch) { Fail("Window procedure hook buffer allocation failed"); return; }
    const unsigned record[4] = {lp, wp, message, hwnd};
    Store(scratch, record, sizeof record);
    MessageHook(4, 0, other_thread, scratch);
    Free(scratch);
}
// Whether a WH_CALLWNDPROC or WH_CALLWNDPROCRET hook is set in this process
// or for the session (without bringing the session's hooks in).
bool Application::CallWndHookPresent() const
{
    for (const auto &slot : hooks)
        if (slot.handle && (slot.record.type == 4 || slot.record.type == 12)) return true;
    for (const auto &hook : session_hooks)
        if (hook.id && (hook.type == 4 || hook.type == 12) && (!hook.thread || HookThreadOwner(hook.thread) == this)) return true;
    return false;
}
// WH_CALLWNDPROCRET runs after the window procedure of a sent message has
// returned, with wParam as for WH_CALLWNDPROC; lParam points to a
// CWPRETSTRUCT (lResult, lParam, wParam, message, hwnd). The answer of the
// hook is ignored, and so is an lResult it writes: the sender gets what the
// procedure answered.
bool Application::CallWndProcReturnHooked()
{
    HookEnvironment e(*this);
    return Win98Hooks::First(e, 12) != 0;
}
// The sending thread's WH_CALLWNDPROC for a message to a window of another
// thread; true when a WH_CALLWNDPROCRET waits for the answer as well.
bool Application::SendHooks(unsigned hwnd, unsigned message, unsigned wp, unsigned lp)
{
    {
        HookEnvironment e(*this);
        if (!Win98Hooks::First(e, 4) && !Win98Hooks::First(e, 12)) return false;
    }
    CallWndProcHook(hwnd, message, wp, lp, 1);
    return CallWndProcReturnHooked();
}
void Application::CallWndProcReturnHook(unsigned hwnd, unsigned message, unsigned wp, unsigned lp, unsigned result,
                                        unsigned other_thread)
{
    HookEnvironment e(*this);
    if (!Win98Hooks::First(e, 12)) return;
    const unsigned scratch = Allocate(20);
    if (!scratch) { Fail("Window procedure return hook buffer allocation failed"); return; }
    const unsigned record[5] = {result, lp, wp, message, hwnd};
    Store(scratch, record, sizeof record);
    MessageHook(12, 0, other_thread, scratch);
    Free(scratch);
}
// WH_SHELL: the codes SHELL's own hook hears (User::NotifyShell), in the
// thread that causes them: HSHELL_WINDOWCREATED (1) when a window of the
// taskbar's kind shows, HSHELL_WINDOWDESTROYED (2) when it hides or goes,
// HSHELL_WINDOWACTIVATED (4, lParam the full-screen flag, no window for a
// tool window), HSHELL_REDRAW (6) for its new caption, HSHELL_TASKMAN (7).
// Only a live thread of the process that runs runs a hook; a change the
// host makes on its own, or one at the end of a process, calls none.
void Application::ShellHook(unsigned code, unsigned hwnd, unsigned parameter)
{
    if (state == Failed || state == Exited || threads[current_thread].done || !HasProcessor()) return;
    if (User::CurrentProcess() && User::CurrentProcess() != process_id) return;
    // USER calls this deep inside its own work: without a shell hook in
    // this process or the session, nothing else happens here (the
    // environment would bring the session's hooks in first).
    bool any = false;
    for (const auto &slot : hooks)
        any = any || (slot.handle && slot.record.type == 10);
    for (const auto &hook : session_hooks)
        any = any || (hook.id && hook.type == 10 && (!hook.thread || HookThreadOwner(hook.thread) == this));
    if (!any) return;
    HookEnvironment e(*this);
    if (const unsigned first = Win98Hooks::First(e, 10))
        Win98Hooks::Dispatch(e, first, int(code), hwnd, parameter);
}
unsigned Application::HookApi(ApiName name, const unsigned *a)
{
    HookEnvironment e(*this);
    auto signed_word = [](unsigned value) { return int(value & 0x7fff) - int(value & 0x8000); };
    switch (name.id)
    {
    API_CASE("CallMsgFilterA") API_CASE("CallMsgFilter")
    {
        User::Message message = {};
        if (!Read(a[0], &message, sizeof message))
            return 0;
        // USER narrows nCode; 2EC9 sign-extends the returned AX.
        return signed_word(Win98Hooks::Filter(e, a[0], signed_word(a[1])));
    }
    API_CASE("CallNextHookEx")
        // USER and USER32: carry signed code/unsigned wp
        // through WORDs. This API restores a full 32-bit LRESULT afterward.
        return Win98Hooks::CallNext(e, a[0], signed_word(a[1]), e.Valid(a[0]) && e.Read(a[0]).type==5 ? a[2] : a[2] & 0xffff, a[3]);
    API_CASE("UnhookWindowsHookEx")
    {
        ForgetJournal(a[0], 0);
        // A hook for the session, or for a thread of another process, has one
        // handle everywhere, and whichever process gives it takes the hook out
        // of all of them (measured: the process the hook was called in).
        for (auto &hook : session_hooks)
            if (hook.id && hook.handle == a[0])
            {
                const unsigned id = hook.id;
                hook = {};
                ++session_hook_generation;
                for (auto &mirror : session_hook_mirrors)
                    if (mirror.session == id)
                    {
                        Win98Hooks::Remove(e, mirror.local);
                        mirror = {};
                    }
                return 1;
            }
        return Win98Hooks::Remove(e, a[0]);
    }
    API_CASE("SetWindowsHookExA")
    {
        const int type = static_cast<int>(a[0]);
        // Measured in Windows 98 SE (tools/hook_types_fixture.c): a type
        // outside -1 to 12 (-2, 13, 14, 15, 100), a null procedure, and a
        // journal hook or WH_SYSMSGFILTER for one thread answer 0 and leave
        // the last error alone; every other type is set for a thread and for
        // all threads.
        if (type < -1 || type > 12 || !a[1] || ((type == 0 || type == 1 || type == 6) && a[3]))
            return 0;
        if (type == 0 || type == 1)
        {
            // A journal hook: for all threads, with the procedure in the
            // program or in a DLL, called in this thread (JournalHook).
            if (!virtual_memory.Executable(a[1]) && !Win16IsMark(a[1]))
            {
                last_error = 87;
                return 0;
            }
            JournalHook *journal = nullptr;
            for (auto &j : journal_hooks)
                if (!j.handle && !journal) journal = &j;
            const unsigned handle = journal ? NewHookHandle() : 0;
            if (!handle)
            {
                last_error = 8;
                return 0;
            }
            for (auto &slot : hooks)
                if (!slot.handle)
                {
                    slot.handle = handle;
                    slot.record = {};
                    slot.record.type = type;
                    slot.record.task = 0;
                    slot.record.procedure = a[1];
                    Win98Hooks::Link(e, slot.handle);
                    *journal = {};
                    journal->handle = slot.handle;
                    journal->type = type;
                    journal->owner = this;
                    journal->thread = ThreadId();
                    if (type == 1)
                        JournalPlaybackChanged();
                    else
                    {
                        // The first event a record hook hears is a move to
                        // where the pointer is, with no window (measured:
                        // record2, before any input).
                        Gdi::POINT at{};
                        User::CursorPosition(&at);
                        const unsigned move[5] = {0x200, unsigned(at.x), unsigned(at.y), TickCount(), 0};
                        JournalQueue(this, ThreadId(), move);
                    }
                    return slot.handle;
                }
            last_error = 8;
            return 0;
        }
        // Win9x also accepts the executable's procedure for a global hook.
        // Its global chain is local to this loaded image; DLL hooks below
        // retain the session-wide module-loading route.
        // So does a 16-bit library's hook for all tasks: the library and its
        // data are those of this process. QTIM.DLL of QuickTime for Windows
        // 2.x sets a WH_CALLWNDPROC for all tasks to follow the windows its
        // movies play in, and refuses its start without it.
        const bool process_global=!a[3]&&(a[2]==image.Base()||Win16IsMark(a[1]));
        if (!a[3]&&!process_global)
        {
            // A hook for all threads of the session. Its procedure lives in
            // a DLL (ERROR_HOOK_NEEDS_HMOD), which every process of the
            // module's kind loads when an event of the type happens there.
            unsigned index = Missing;
            for (unsigned i = 1; i < module_watermark; ++i)
                if (modules[i].kind == 3 && modules[i].handle == a[2] && a[2]) index = i;
            int kind = -1;
            const unsigned procedure = Arm64::CallbackTarget(*cpu, a[1], kind);
            if (index == Missing || !modules[index].pe || procedure < a[2] ||
                procedure - a[2] >= modules[index].pe->SizeOfImage())
            {
                last_error = 1428;
                return 0;
            }
            SessionHook *free_hook = nullptr;
            for (auto &hook : session_hooks)
                if (!hook.id && !free_hook) free_hook = &hook;
            const unsigned handle = free_hook ? NewHookHandle() : 0;
            if (!handle)
            {
                last_error = 8;
                return 0;
            }
            *free_hook = {};
            free_hook->id = ++session_hook_serial;
            free_hook->handle = handle;
            free_hook->type = type;
            free_hook->owner = this;
            free_hook->arm64 = Arm64Process();
            free_hook->offset = procedure - a[2];
            free_hook->kind = kind;
            snprintf(free_hook->module, sizeof free_hook->module, "%s", modules[index].path);
            const unsigned id = free_hook->id;
            ++session_hook_generation;
            SyncSessionHooks();
            for (const auto &mirror : session_hook_mirrors)
                if (mirror.session == id && mirror.local) return mirror.local;
            // No room for the entry in this process: the hook is not set.
            for (auto &hook : session_hooks)
                if (hook.id == id) { hook = {}; ++session_hook_generation; }
            last_error = 8;
            return 0;
        }
        const unsigned task = e.TaskIndex(a[3]);
        // A 16-bit hook procedure arrives as the mark of its far pointer
        // (Win16Procedure, src/win16_user.cpp), not as an executable flat
        // address; Application::Call enters it through Win16HookCallback.
        if (!process_global && (!task || threads[task - 1].done))
        {
            // A thread of another process, or none at all: Windows 98 answers
            // 0 for that and leaves the last error alone (measured).
            return HookThreadOwner(a[3]) ? SetForeignThreadHook(type, a[1], a[2], a[3]) : 0;
        }
        if (!virtual_memory.Executable(a[1]) && !Win16IsMark(a[1]))
        {
            last_error = 87;
            return 0;
        }
        if (!a[3] || e.AddOwner(a[3]))
            if (const unsigned handle = NewHookHandle())
                if (LinkHook(e, handle, type, a[3], a[1])) return handle;
        last_error = 8;
        return 0;
    }
    default:
        break;
    }
    Fail(name);
    return 0;
}
} // namespace X86
