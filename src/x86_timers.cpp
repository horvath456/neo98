// SPDX-License-Identifier: GPL-2.0-or-later
// New native USER timers, delivered through the owning thread's message loop.
#include "x86_app.h"
#include <string.h>
namespace X86
{
unsigned Application::TimerApi(ApiName name, const unsigned *a)
{
    const bool set = API_IS(name,"SetTimer");
    const bool exact = exact_timer_request;
    exact_timer_request = false;
    if (a[0] && !User::IsWindow(a[0]))
    {
        last_error = 1400;
        return 0;
    }
    // A window timer belongs to the thread that owns the window, whoever
    // sets or kills it: Win98 USER keeps it in the window's queue. Mozilla's
    // event queue sets one from its socket threads on the main thread's
    // event window (plevent.c, when input is pending) and relies on the main
    // thread's WM_TIMER.
    unsigned owner = current_thread;
    if (a[0])
    {
        const unsigned id = User::WindowThread(a[0]);
        for (unsigned i = 0; i < sizeof threads / sizeof *threads; ++i)
            if (threads[i].fiber && !threads[i].done && threads[i].id == id) { owner = i; break; }
    }
    Timer *timer = nullptr;
    for (auto &t : timers)
        if (!t.caret && t.used && t.thread == owner && t.hwnd == a[0] && t.id == a[1])
        {
            timer = &t;
            break;
        }
    if (!set)
    {
        if (!timer)
            return 0;
        timer->used = false;
        return 1;
    }
    if (!timer)
    {
        // Win98's USER frees the timers of a window when it is destroyed and
        // those of a thread when its queue goes. Here they stay in the table
        // until a slot is wanted: a window that no longer exists or a thread
        // that ended leaves its slots free. The table kept them until the
        // owning thread read its messages again, which a finished thread
        // never does: every closed folder window of Explorer took its timers
        // with it out of the 64, until the tray clock's SetTimer failed and
        // the clock stopped.
        timer = TakeTimerSlot();
        // Windows 98 answers 0 without an error of its own when all its
        // timers are taken.
        if (!timer)
            return 0;
        timer->hwnd = a[0];
        timer->id = a[0] ? a[1] : next_timer++;
        timer->thread = owner;
    }
    timer->used = true;
    if(!timer->pending)timer->wait_observed=false;
    timer->procedure = a[3];
    // USER.EXE counts its timers down from the callback of one system timer,
    // which it re-arms for the earliest due timer with
    // CreateSystemTimer. SYSTEM.DRV's CreateSystemTimer
    // raises every rate below 37h to 37h, so no USER timer of Win98
    // comes faster than every 55 ms; a longer one keeps its period on
    // average, because SYSTEM.DRV adds the rate back to the countdown.
    // A game that animates with a 25 ms WM_TIMER moved twice as
    // fast here as under Win98 (Bow and Arrow).
    constexpr unsigned SystemTimerFloor = 0x37;
    const unsigned floor = exact ? 10u : SystemTimerFloor;
    timer->interval = a[2] < floor ? floor : a[2] > 0x7fffffff ? 0x7fffffff : a[2];
    timer->deadline = Now() + (unsigned long long)timer->interval * 1000;
    return timer->id ? timer->id : 1;
}
Application::Timer *Application::TakeTimerSlot()
{
    for (auto &t : timers)
        if (TimerSlotFree(t))
        {
            t = Timer{};
            return &t;
        }
    if (timers.top == TimerTable::Capacity)
        return nullptr;
    Timer *t = &timers.slots[timers.top++];
    *t = Timer{};
    return t;
}
bool Application::TimerSlotFree(const Timer &t) const
{
    if (!t.used && !t.pending)
        return true;
    // The caret's timer goes with the caret (src/x86_caret.cpp).
    if (t.caret)
        return false;
    return (t.hwnd && !User::IsWindow(t.hwnd)) || !threads[t.thread].fiber || threads[t.thread].done;
}
// A filter of GetMessage and PeekMessage lets the timer's message through:
// WM_TIMER (113h), or WM_SYSTIMER (118h) for the caret's.
static bool TimerPasses(bool caret, unsigned minimum, unsigned maximum)
{
    const unsigned message = caret ? 0x118u : 0x113u;
    return (!minimum && !maximum) || (minimum <= message && maximum >= message);
}
bool Application::TimerReady(unsigned thread) const
{
    const auto &wait=threads[thread];
    auto now = Now();
    for (const auto &timer : timers)
        if (timer.thread == thread && TimerPasses(timer.caret, wait.message_minimum, wait.message_maximum) &&
            (!wait.message_window || timer.hwnd==wait.message_window) &&
            (!timer.hwnd || User::IsWindow(timer.hwnd)) &&
            (timer.pending || (timer.used && now >= timer.deadline)))
            return true;
    return false;
}
bool Application::TimerMessage(User::Message &message, unsigned hwnd, unsigned minimum, unsigned maximum,
                               bool remove)
{
    auto now = Now();
    for (auto &timer : timers)
    {
        if (timer.thread != current_thread || (hwnd && timer.hwnd != hwnd) ||
            !TimerPasses(timer.caret, minimum, maximum))
            continue;
        if (timer.hwnd && !User::IsWindow(timer.hwnd))
        {
            // The caret's timer goes with the caret (src/x86_caret.cpp).
            if (!timer.caret) timer = Timer{};
            continue;
        }
        if (!timer.pending && timer.used && now >= timer.deadline)
        {
            // The caret's timer is one of USER: WM_SYSTIMER with wParam
            // FFFFh and USER's procedure, every blink time (550 ms in
            // Windows 98 SE under QEMU for 500, its ticks of 55 ms;
            // tools/frame_region_fixture.c, idle.*).
            timer.pending = true;
            if (timer.caret)
                timer.message = {timer.hwnd, 0x118, CaretTimerId, CaretTimerProcedure, (unsigned)(now / 1000),
                                 (short)mouse_x, (short)mouse_y};
            else
                timer.message = {timer.hwnd, 0x113,  timer.id, timer.procedure, (unsigned)(now / 1000),
                                 (short)mouse_x,    (short)mouse_y};
            timer.deadline = now + (unsigned long long)timer.interval * 1000;
        }
        if (timer.pending)
        {
            message = timer.message;
            if (remove){
                timer.pending = false;timer.wait_observed=false;
            }
            return true;
        }
    }
    return false;
}
// The original DialogBox and menu loops call GetMessage, which reads the queue
// and the timer list. The native modal loops own their own wait, so they must
// read both sources too; otherwise a due WM_TIMER keeps the thread runnable
// while the loop finds nothing and never leaves its wait.
bool Application::ModalMessage(User::Message &message, bool remove)
{
    // A modal loop of USER (message box, dialog box, menu, move and size)
    // runs inside USER without an API call of the program. Each turn of it is
    // progress the host's hang observation counts (Progress); before, an
    // open message box read as a hang after three seconds. Without remove
    // the loop looks at the next message and leaves it in the queue, after
    // the input packets have been dispatched.
    ++native_turns;
    ProcessSentMessages();
    // The foreground left the guest (LeaveForeground): an open menu ends here.
    if (User::TakeQueueLeave(ThreadId())) LeaveForeground();
    {
        unsigned by = 0, window = 0;
        if (User::TakeQueueDeactivation(ThreadId(), by, window)) DeactivateQueue(by, window);
        if (state == Failed || state == Exited) return false;
    }
    if (User::PeekMessage(&message, 0, 0, 0, remove, current_thread != InputThread() || !InputPending()))
        return true;
    // Packets held back behind an unread press of another thread of this
    // process are not pending; the loop must not spin on them.
    while (current_thread == InputThread() && InputPending() && state != Failed && state != Exited)
    {
        DrainInput();
        if (User::PeekMessage(&message, 0, 0, 0, remove, !InputPending())) return true;
    }
    if (!TimerMessage(message, 0, 0, 0, remove))
        return false;
    if (remove) Win98MessageMetadata::Posted(threads[current_thread].message_metadata,
                                 {message.time, Win98MessageMetadata::Pack(message.x, message.y), 0}, 1);
    return true;
}
} // namespace X86

