// SPDX-License-Identifier: GPL-2.0-or-later
// The table of window owners beside the window records (src/user.cpp): the
// walks for the bound task read it first. It has to say exactly what the
// records say, through creations and destructions in any order, and the
// walks over it have to answer what the walks over all slots answered.
#ifdef NEO98_RUNTIME_CONTENT
#include "runner_windows_fonts.h"
#endif
#include "../src/user.cpp"
#include "../src/gdi_truetype.h"
#include <cstdio>
#include <cstdlib>

#ifndef NEO98_RUNTIME_CONTENT
namespace GdiTrueType {
bool AbcWidths(const Font &, unsigned, unsigned, int *) { std::abort(); }
}
#endif

static unsigned checks, failures;
static void check(bool okay, const char *name)
{
    ++checks;
    failures += !okay;
    if (!okay || checks % 50 == 0) std::printf("%s %s\n", okay ? "PASS" : "FAIL", name);
}
static void required(bool okay, int line)
{
    if (okay) return;
    std::printf("FAIL a requirement at line %d\n", line);
    std::fflush(stdout);
    std::abort();
}
#define require(okay) required(okay, __LINE__)

namespace User {
// What the owners table must say: the records themselves.
static bool OwnersMatchRecords()
{
    unsigned top = 0;
    for (unsigned i = 0; i < MaxWindows; ++i) {
        const auto &w = windows[i];
        const auto &o = window_owners[i];
        if (o.used != w.used) return false;
        if (w.used && (o.thread != w.thread || o.process != w.process)) return false;
        if (w.used) top = i + 1;
    }
    return top == window_top;
}
// The walks as they were, over every slot.
static bool ReferenceOwnerBars()
{
    for (unsigned i = 0; i < MaxWindows; ++i) if (OwnerBarDue(i)) return true;
    return false;
}
static bool ReferenceControlPaint()
{
    SettleGeometry();
    if (PendingPopupInput() || PendingPopupPaint() || ReferenceOwnerBars()) return true;
    for (unsigned i = 0; i < MaxWindows; ++i) {
        const auto &w = windows[i];
        if (!w.used || !ControlContent(w) || !w.redraw) continue;
        if (active_thread && w.thread != active_thread) continue;
        if (active_process && w.process != active_process) continue;
        if (!w.needs_paint && !w.update.count) continue;
        if (w.painted_generation == dirty.generation) continue;
        if (!IsVisible(Handle(i)) || AncestorPaintPending(Handle(i)) || Locked(Handle(i)) || !RedrawChain(Handle(i))) continue;
        return true;
    }
    return false;
}
static unsigned ReferencePaintBits()
{
    unsigned current = 0;
    for (unsigned i = 0; i < MaxWindows; ++i) {
        const auto &w = windows[i];
        if (w.used && (!active_thread || w.thread == active_thread) && (!active_process || w.process == active_process) &&
            w.redraw && (Custom(w) || w.label) && (w.update.count || w.frame_update_pending || w.internal_paint) &&
            IsVisible(Handle(i)) && RedrawChain(Handle(i)))
            current |= 0x20;
    }
    return current;
}
// The task slots against the records, for the bound task.
static bool TaskSlotsMatch()
{
    for (unsigned i = 0; i < MaxWindows; ++i) {
        const auto &w = windows[i];
        const bool mine = w.used && (!active_thread || w.thread == active_thread) &&
                          (!active_process || w.process == active_process);
        if (mine != (i < window_top && TaskSlot(i))) return false;
    }
    return true;
}
} // namespace User

struct Task { unsigned process, thread; };
// How often the walks answered yes, so that the run shows it compared both
// answers; the highest top seen.
static unsigned paints_seen[2], bits_seen[2], highest_top;
static const Task tasks[] = {{1, 11}, {1, 12}, {2, 21}, {0, 0}};

static void compare_walks(const char *when)
{
    char name[160];
    for (const auto &t : tasks) {
        User::BindTask(t.process, t.thread);
        std::snprintf(name, sizeof name, "%s: task slots of process %u thread %u", when, t.process, t.thread);
        check(User::TaskSlotsMatch(), name);
        std::snprintf(name, sizeof name, "%s: pending control paint of process %u thread %u", when, t.process, t.thread);
        const bool paint = User::PendingControlPaint();
        ++paints_seen[paint];
        check(paint == User::ReferenceControlPaint(), name);
        std::snprintf(name, sizeof name, "%s: owner bars of process %u thread %u", when, t.process, t.thread);
        check(User::PendingOwnerBars() == User::ReferenceOwnerBars(), name);
        std::snprintf(name, sizeof name, "%s: paint bit of the queue of process %u thread %u", when, t.process, t.thread);
        const unsigned bits = (User::WaitQueueStatus(false, 0) >> 16) & 0x20;
        ++bits_seen[bits != 0];
        check(bits == User::ReferencePaintBits(), name);
    }
    if (User::window_top > highest_top) highest_top = User::window_top;
    User::BindTask(0, 0);
}

int main()
{
#ifdef NEO98_RUNTIME_CONTENT
    if (!RunnerWindowsData::LoadWithFonts()) return 1;
#endif
    require(User::Initialize());
    require(User::SetScreenMode(800, 600, 32));
    require(User::AttachProcess(1, nullptr));
    require(User::AttachProcess(2, nullptr));
    // A class of each process, which its windows find.
    for (unsigned process = 1; process <= 2; ++process) {
        unsigned plain[12] = {48, 0, 1, 0, 0, 1};
        User::BindTask(process, 0);
        require(User::RegisterNativeClass(plain, "Owners"));
    }
    User::BindTask(0, 0);
    check(User::window_top == 0 && User::OwnersMatchRecords(), "no window: no slot in use");

    // Top-level windows of three threads in two processes, each with a
    // button and a static, so that controls owe paints in many slots.
    unsigned live[600] = {};
    unsigned count = 0;
    auto create = [&](const Task &t, unsigned parent, const char *cls, unsigned style) {
        User::BindTask(t.process, t.thread);
        const unsigned h = User::CreateWindow(cls, "x", style, 10 + count % 300, 10 + count % 200, 120, 60,
                                              parent, 0, 0, t.thread, 0);
        User::BindTask(0, 0);
        if (h) { User::CompleteCreation(h); live[count++] = h; }
        return h;
    };
    unsigned seed = 12345;
    auto next = [&] { seed = seed * 1103515245u + 12345u; return (seed >> 16) & 0x7fff; };
    char when[64];
    for (unsigned round = 0; round < 12; ++round) {
        // Some new windows: the lowest free slots, also above the top.
        for (unsigned n = 0; n < 30 && count + 3 < 600; ++n) {
            const Task &t = tasks[next() % 3];
            const unsigned top = create(t, 0, "Owners", 0x90000000u);
            require(top != 0);
            create(t, top, "BUTTON", 0x50000000u);
            create(t, top, "STATIC", 0x50000000u);
        }
        // A frame, and some controls owing a paint, as a change of their
        // state leaves them: a few of each task, in slots low and high.
        User::Render();
        // Most parents have painted; a control waits for a parent that
        // still owes its paint (AncestorPaintPending).
        for (unsigned i = 0; i < count; ++i)
            if (auto *w = User::Find(live[i]); w && !User::ControlContent(*w) && i % 4) User::ValidateRect(live[i], nullptr);
        for (unsigned n = 0; n < 6; ++n) {
            const unsigned h = live[next() % count];
            if (auto *w = User::Find(h); w && User::ControlContent(*w)) {
                w->needs_paint = true;
                w->painted_generation = User::dirty.generation + 1;
            }
        }
        std::snprintf(when, sizeof when, "round %u created", round);
        check(User::OwnersMatchRecords(), when);
        compare_walks(when);
        // Destroy some, the highest slot among them in every other round.
        if (round & 1) {
            unsigned highest = 0, at = 0;
            for (unsigned i = 0; i < count; ++i)
                if (User::IsWindow(live[i]) && (live[i] & 1023) > highest) { highest = live[i] & 1023; at = i; }
            if (highest) User::DestroyWindow(live[at]);
        }
        for (unsigned n = 0; n < 25; ++n) {
            const unsigned i = next() % count;
            if (User::IsWindow(live[i])) User::DestroyWindow(live[i]);
        }
        std::snprintf(when, sizeof when, "round %u destroyed", round);
        check(User::OwnersMatchRecords(), when);
        compare_walks(when);
        // Paints served for one task, the others still owing theirs.
        User::BindTask(tasks[round % 3].process, tasks[round % 3].thread);
        User::ServeControlPaints();
        User::BindTask(0, 0);
        std::snprintf(when, sizeof when, "round %u served", round);
        compare_walks(when);
        // Every window painted.
        for (unsigned i = 0; i < count; ++i)
            if (User::IsWindow(live[i])) User::ValidateRect(live[i], nullptr);
        for (const auto &t : tasks) {
            User::BindTask(t.process, t.thread);
            User::ServeControlPaints();
        }
        User::BindTask(0, 0);
        std::snprintf(when, sizeof when, "round %u all served", round);
        compare_walks(when);
    }
    // All gone: the top comes down to zero.
    for (unsigned i = 0; i < count; ++i) if (User::IsWindow(live[i])) User::DestroyWindow(live[i]);
    check(User::window_top == 0 && User::OwnersMatchRecords(), "all destroyed: no slot in use");
    User::Shutdown();
    Gdi::ShutdownBitmaps();
    std::printf("pending control paints: %u yes, %u no; paint bits: %u yes, %u no; highest top %u\n", paints_seen[1],
                paints_seen[0], bits_seen[1], bits_seen[0], highest_top);
    check(paints_seen[0] && paints_seen[1] && bits_seen[0] && bits_seen[1], "both answers compared");
    std::printf("WINDOW OWNERS: %u/%u checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
