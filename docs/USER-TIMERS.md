# USER timers

`SetTimer` and `KillTimer` (`src/x86_timers.cpp`) keep the timers of a
process in a table of the process; `WM_TIMER` comes out of the message queue
of the thread that owns the window, or of the thread that set a timer
without a window, when the timer is due (55 ms at least, the rate of
Windows 98's system timer).

## When a timer goes

Windows 98 frees the timers of a window when the window is destroyed, and
the timers of a thread when the thread ends. Measured on Windows 98 SE with
`tools/timer_slots_fixture.c`: a program gets 1000 timers on one window,
as many as the fixture asks for; after sixty threads that each made a
window, set four timers on it and one without a window, destroyed the
window (or left it to the end of the thread) and ended, it still gets as
many, and a new thread receives no `WM_TIMER` of an earlier one.

Neo98 freed a timer of a destroyed window only when the owning thread read
its messages again, and never the timers of a thread that had ended: after
the sixty threads 4 of the 64 places of the table were left, and a new
thread that took the place of an ended one received its timers (1582
`WM_TIMER`s in 400 ms). Explorer runs each folder window in a thread of its
own. `SetTimer` now takes the place of a timer whose window no longer exists
or whose thread has ended, and the place of a thread passes to the next
thread without its timers (`Application::TimerSlotFree`, `ReleaseThread` in
`src/x86_threads.cpp`).

`tools/test_timer_slots_host.py` runs the fixture in Neo98 and expects the
answers of Windows 98 SE, but for the number: Neo98's table has 64 places
for a process, Windows 98 gives a thousand and more. That is left.
