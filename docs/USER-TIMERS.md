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
answers of Windows 98 SE.

## The caret's timer

The caret blinks by a system timer of USER: the thread that has the caret
reads `WM_SYSTIMER` (118h) with wParam FFFFh, the caret's window and a
procedure of USER in lParam, every blink time rounded up to the ticks of
55 ms (550 ms for 500), also while the caret is hidden; `DispatchMessage`
calls that procedure, which inverts the caret, and not the window's.
`PeekMessage` with the range of `WM_TIMER` alone does not read it, with 118h
alone it does. A loop that reads its messages without dispatching them has
a caret that stands still. Measured in Windows 98 SE under QEMU with
`tools/frame_region_fixture.c` (the lines `idle.*` and `blink.*`): a window
with the focus in an edit field read 4 such messages in 2 s, and nothing
without a caret. Neo98 blinked every caret from the host's pulse
(`CaretPulse`) and the thread read nothing; a hook of `WH_GETMESSAGE` heard
nothing either. Now the caret's timer is in the timer table as before and
comes out of the queue as `WM_SYSTIMER` (`TimerMessage`,
`src/x86_timers.cpp`), wakes a `GetMessage` and `MsgWaitForMultipleObjects`
as a timer does, and `DispatchMessage` and USER's own loops (dialog boxes,
menus, moving and sizing) blink it (`CaretTimerTick`, `src/x86_caret.cpp`).
With the range of 118h alone Windows 98 read 7 in 2 s after a loop that left
them in the queue; Neo98 reads the ticks. Test:
`tools/test_frame_region_host.py`.

## How many

Measured in Windows 98 SE with `tools/timer_count_fixture.c`: a program gets
2509 timers on one window, and 2509 without a window after it killed those;
the next `SetTimer` answers 0 and sets no error of its own (`GetLastError`
stays 0). Whether the 2509 belong to the process or are shared with the other
programs of the machine was not measured; Neo98 gives each process 2509.
Neo98's table had 64 places a process and set error 8 for the 65th timer
(`Application::TimerTable`, `TakeTimerSlot`); its loops walk only the places
taken so far. Test: `tools/test_timer_count_host.py`.

## The tray clock

The clock of Explorer's taskbar (`TrayClockWClass`, a child of the tray
without a frame) draws itself at each minute from a timer: it reads the
time, sets it as its window text with `SetWindowTextA`, draws through
`GetDC` and sets the timer for the next minute. On `WM_PAINT` it asks
`GetClipBox` of `BeginPaint`'s DC; when that is `NULLREGION` it takes itself
for hidden and kills the timer, to be started again by the next paint that
shows something.

In Neo98 the clock stood still after its first minute. The composition
noticed that the text had changed (the text was part of `FrameSignature`)
and owed the window a `WM_NCPAINT` for the whole frame
(`src/user.cpp`); the clock has no frame, the `WM_PAINT` that carried it
had nothing in its update region, `BeginPaint` clipped everything, and the
clock killed its timer. Windows 98 sends no `WM_PAINT` for `SetWindowText`
of a window without a caption: `DefWindowProc` of `WM_SETTEXT` redraws the
caption of a window with `WS_CAPTION` and nothing of another one
([FRAME-PAINT.md](FRAME-PAINT.md)). The text now counts in the frame's
signature only for a window with a caption, and a window whose client area
is the whole window is owed no frame at all.

`tools/test_settext_paint_host.py` (`tools/settext_paint_fixture.c`) sets
the text of a child without a frame, of one with `WS_BORDER` and of their
captioned parent ten times and counts the `WM_PAINT`s: none for the
children, as on Windows 98 SE; Neo98 had sent each child ten, all of them
clipped to nothing.
