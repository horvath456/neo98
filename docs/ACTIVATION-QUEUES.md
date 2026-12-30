# Activation between queues

Each thread of a program has an input queue with its active window and its
focus; one of the queues is the foreground. `SetForegroundWindow`,
`SetActiveWindow`, a click and the hiding or end of the active window move
the activation between windows and queues (`src/x86_activation.cpp`, the
decisions of USER in `src/win98_activation.h`).

## An activation another queue asks for

When a thread asks for the activation of a window of another thread or
process (`SetForegroundWindow` of a shell on the window of a program it
started, the foreground handed on when a program ends), USER of Windows 95
and 98 does not carry it out from the caller. It posts an event into the
queue of the window and answers `TRUE`; the thread of that queue carries the
activation out when it next reads its messages, in `GetMessage` or
`PeekMessage`, where USER scans the events with the input. The wait of a
`SendMessage` receives sent messages only, never these events.

Neo98 keeps such a request among the sent messages of the receiving thread
(`QueueForegroundActivation`, `src/x86_send_message.inc`). A thread that
waits for the answer of a `SendMessage` passes it over and leaves it for its
next message read, and the caller does not wait for a thread that waits
this way (it would wait for the caller itself in the case below).

Neo98 used to carry the request out wherever the thread received sent
messages, also inside its own activation of the same window. A program that
calls `SetForegroundWindow` on its new window deactivates the window in
front first and waits for that window's answer to `WM_NCACTIVATE`; when the
process of that window (the shell) asked for the program's window just then,
the request ran inside that wait and activated the window completely, and
the program's own activation went on with the active window it read again,
its own window: it sent it `WM_ACTIVATE(WA_INACTIVE)` while the window was in
front and nothing after. The program saw `WM_ACTIVATEAPP(TRUE)`,
`WM_NCACTIVATE(TRUE)`, `WM_ACTIVATE(WA_ACTIVE)` and then that lone
deactivation, and showed an inactive caption.

Measured in Windows 95 OSR2 and Windows 98 SE with the same program
(`tools/foreground_event_fixture.c`): process A has its window in front and
starts B; B shows a pop-up and calls `SetForegroundWindow` on it; A, in its
`WM_NCACTIVATE(FALSE)`, brings B's window to the front.

| | Windows 95 and 98, Neo98 now | Neo98 before |
| --- | --- | --- |
| B's window hears | `WM_ACTIVATEAPP(TRUE)`, `WM_NCACTIVATE(TRUE)`, `WM_ACTIVATE(WA_ACTIVE)`, `WM_SETFOCUS` | the same, then `WM_ACTIVATE(WA_INACTIVE)` |
| A's window hears | `WM_NCACTIVATE(FALSE)`, (A's request, `TRUE`), `WM_ACTIVATE(WA_INACTIVE)`, `WM_ACTIVATEAPP(FALSE)`, `WM_KILLFOCUS` | `WM_NCACTIVATE(FALSE)` twice |
| B's `SetForegroundWindow` on its window in front | `FALSE` | `TRUE` |

The last row is the answer of USER's activation for the window that is the
active one of its queue already; `SetForegroundWindow` from the queue in
front hands it on.

Test: `tools/test_foreground_event_host.py`.

The queue the request is for is the foreground from the request on, before
its thread carried the activation out: `GetForegroundWindow` answers that
queue's active window, none for a window it never activated, and a later
request overtakes the event, which the thread drops when it reads it then.
Measured in both Windows with `tools/foreground_send_fixture.c`: B shows its
window without the activation and sends A's window a message; A answers
with `SetForegroundWindow` on B's window, gets `TRUE` and reads
`GetForegroundWindow` as neither window; B's window hears `WM_ACTIVATE`
after B's `SendMessage` returned and is in front half a second later.
Neo98 answered A's window until B had carried the activation out, and an
older request still waiting in another queue won when that queue read it: a
program that gave Home the front while the shell brought the program back
stayed behind Home. It keeps the queue of the latest request
(`User::BeginForegroundRequest`) and drops a request a later one
overtook. Test: `tools/test_foreground_send_host.py`.

## Threads of the system, dialogs that ask for the foreground, new threads

Three more ways into the foreground, read in USER.EXE of Windows 98 SE and
measured with `tools/foreground_system_fixture.c`: process A has its window
in front and takes a key (`keybd_event`) before each case, so that the last
input is A's and no process holds its start permission; then a thread of B,
a copy of A, shows a window.

- `RegisterSystemThread` marks the calling thread's queue. Every call (the
  reserved argument zero) makes it a system queue, which
  `SetForegroundWindow` lets past the lock; flag 4 also lets the queue's own
  activations (`ShowWindow`, `SetActiveWindow`) take the foreground, as the
  queue's pass does, but without using it up. MPREXE registers its main
  thread with flags 6 and the thread that serves a client with flags 2.
- The dialog manager calls `SetForegroundWindow` on a dialog of a 32-bit
  thread whose template has `DS_SETFOREGROUND` (and on a message box with
  `MB_SETFOREGROUND`), after `WM_INITDIALOG` and the focus, before the dialog
  shows.
- USER sets up the input of a thread when the thread first needs its queue
  (a window, a message read or a wait for messages), and gives its process
  the one-time start permission again then, also when the process has other
  threads. A thread that never uses USER gives nothing. The first thread of
  a process has its queue from the start: its first message read renews
  nothing. Measured with `tools/queue_start_fixture.c`
  (`tools/test_queue_start_host.py`): after a second thread's window took
  the foreground, a window of the first thread is active in its thread but
  not in front; a third thread's window comes to the front. Neo98 set up the
  first thread's queue at its first read too, and its window came to the
  front; in `tools/frame_direct_fixture.c` a popup of the first thread so
  took the foreground, and the pass its queue kept from handing it back
  brought the next window to the front at its creation, which then got no
  `WM_NCACTIVATE` from `SetForegroundWindow` (`test_frame_direct_host`'s
  three caption checks).
- A `SetForegroundWindow` the lock refuses activates the window in the
  caller's own queue and answers `FALSE` all the same.

| Case | Windows 98 SE, Neo98 now | Neo98 before |
| --- | --- | --- |
| B's main thread: `SetForegroundWindow` on its window | A in front, `FALSE` | A in front, `TRUE` |
| B's main thread: a dialog with `DS_SETFOREGROUND`; `ShowWindow` | A in front | A in front |
| A thread after `RegisterSystemThread(2, 0)`: a dialog with `DS_SETFOREGROUND` | the dialog in front | A in front |
| the same thread: `ShowWindow`; `SetForegroundWindow` on a window | A in front; the window in front, `TRUE` | A in front; A in front, `TRUE` |
| A thread after `RegisterSystemThread(4, 0)`: `ShowWindow`, twice | the window in front, both times | A in front |
| A thread B starts after the key: `ShowWindow` | the window in front | A in front |
| A thread B starts after the key ends without USER; then `ShowWindow` on B's main thread | A in front | A in front |

Neo98 remembered the flags of `RegisterSystemThread` and nothing else, and
had no `DS_SETFOREGROUND`: Change Windows Password of Passwords, a dialog of
MPREXE with `DS_SETFOREGROUND` on the thread that serves RUNDLL32, owned by
the Passwords sheet, opened behind the sheet and took no keys
(`User::RegisterSystemQueue`, `User::InitThreadInput`,
`Application::FinishDialogInit`). Test:
`tools/test_foreground_system_host.py`, the fixture and Passwords under
Explorer.

## The lock's time-out and the flash

The lock holds for `SPI_GETFOREGROUNDLOCKTIMEOUT` milliseconds after the last
key or button press (15000 in Windows 98 SE unless the registry value
`ForegroundLockTimeout` says otherwise; `User::ForegroundUnlocked`): with
the time-out at 3000, a `SetForegroundWindow` of a process behind the one
that took a key is refused 2.5 seconds after the key and let through 3.5
seconds after it; with 0 it is let through at once.

A refused call activates the window in the caller's own queue
(`WM_NCACTIVATE(FALSE)`, `WM_ACTIVATE`), answers `FALSE` and lights the
taskbar button of the window's top owner: USER tells the shell
`HSHELL_REDRAW` with the high bit (8006h) at once, then on each tick of the
caret blink time 6 (the plain button) and 8006h by turns,
`SPI_GETFOREGROUNDFLASHCOUNT` times (3 unless set, so seven messages), and
the button stays lit. The caption does not flash. Another refusal while the
button flashes or stays lit starts nothing new, also for another window of
the same top owner. When the window's program has the foreground, the next
tick puts the button back (6) and sends the window `WM_NCACTIVATE` with the
state it has. Measured in Windows 98 SE with
`tools/foreground_flash_fixture.c` through `RegisterShellHook`: the ticks
come every 550 ms there (the blink time of 500 ms in the 55 ms ticks of its
timer), every 500 ms in Neo98, whose timer rests while the button waits lit
and runs again when the program reads its messages with the foreground, so
that a waiting button keeps no machine from going idle. Neo98 built no flash
(`Application::FlashRefusedForeground`, `User::NotifyTaskbarFlash`); test:
`tools/test_foreground_flash_host.py`.

## SetFocus and the order of the windows

A window of a queue that is not the foreground takes the foreground through
`SetFocus` when its queue may (a press routed to it gives it that), and
USER's foreground switch activates the top-level window of the new focus.
`SetFocus` hands the switch flag 8: the window activated in the caller's
own queue gets no focus of its own, since `SetFocus` gives it to the window
it names. For a window of the caller's queue the switch hands the activation
0 for flag 8 and 2 without it, never the 8 with which the activation leaves
the window in its place in the order. Neo98 handed the 8 on
(`Application::SwitchForeground`). A click on the file list of an Explorer
window behind another one, where DefView answers `WM_MOUSEACTIVATE` with
`MA_NOACTIVATE` and the list view takes the focus in its `WM_LBUTTONDOWN`,
made the window active, with its caption and its taskbar button, but left
it behind the other one.

Measured in Windows 98 SE and 95 OSR2 with `tools/explorer_raise_fixture.c`:
an Exploring window and a folder window, each on its own thread of
Explorer, the folder window in front. A click on the Exploring window's
caption, on the empty part of its file list, on an item and on its folder
tree each brings it to the front; DefView answers `MA_NOACTIVATE` for the
list. Neo98 does the same now. A caption click also stayed behind, because
of the owner pass of the order ([WINDOW-ORDER.md](WINDOW-ORDER.md)). Test:
`tools/test_explorer_raise_host.py`.

## The capture of the queue that loses the foreground

USER begins the deactivation of a queue with `WM_CANCELMODE` for the window
that holds the queue's mouse capture, before `WM_NCACTIVATE` and the rest
(USER.EXE of Windows 98 SE; an activation inside the queue sends
none). `DefWindowProc` gives the capture back and ends a menu or a scroll of
that window. Neo98 left the capture with the queue. Explorer's Start menu
holds the capture while it is open, and all Explorer threads share one
message filter for their menus: a folder window that finished loading over
the open Start menu took the menu out of that filter from its own thread,
where the menu's capture cannot be released, and then came to the front.
From then on every click on the taskbar went to the closed menu.
`Application::CancelQueueCapture` sends the message wherever a queue loses
the foreground. Test: `tools/test_foreground_capture_host.py`
(`tools/foreground_capture_fixture.c`).

One case stays as Explorer makes it: a folder window that loads behind the
open Start menu, without coming to the front, still takes the menu out of the
filter. The menu stays open and deaf until a click on the desktop or on
another window's caption takes the foreground.

## A click on a disabled window

A window that its modal box disabled answers the window search of a press
with `HTERROR`, without being asked `WM_NCHITTEST`: its queue takes the
press, the window gets `WM_SETCURSOR` with `HTERROR` (for the move, the
press and the release) and nothing else, neither `WM_MOUSEACTIVATE` nor the
press, on its client area, its caption and its menu bar alike. Its
`DefWindowProc` looks for a visible, enabled window of the same queue that
the window owns, from the window after it in the order round to it again (a
window of the queue that is visible and enabled, neither owned by it nor
topmost, ends the search); unless that pop-up is the first window of the
screen already, it brings the disabled window to the front without the
activation (`SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE`) and activates the
pop-up (`SetActiveWindow`), which takes the foreground with the queue's
press. Then every left, right or middle press beeps (`MessageBeep(0)`); the
box does not flash.

Neo98 passed over a disabled window of the top level in its search for the
queue of a press: the press went to the window below, the box's queue got
no right to the foreground, and `WM_SETCURSOR` came with the hit code of a
`WM_NCHITTEST` the window answered itself. A press on the menu bar of the
disabled window even reached it: the window became active over its box and
opened its menu. Now the search finds the disabled window
(`User::HitWindow`), the router delivers no press to it, and
`Application::DefaultSetCursor` does what `DefWindowProc` does.

Measured in Windows 98 SE and 95 OSR2 with
`tools/disabled_click_fixture.c`: a window with a menu bar, its modal box,
and the window of another process in front; a click on the window's client
area, caption and menu bar. Test: `tools/test_disabled_click_host.py`.

## The taskbar's pressed button

USER tells the shell hook of an activation (`HSHELL_WINDOWACTIVATED`), and
the taskbar presses the button of the window it names. For a window of the
top level without an owner that is the window, or none for a tool window,
which lifts the pressed button. For an owned window USER goes
to the window's top owner: unless that is a visible window of the top level
the shell hears nothing; a top owner without a button tells nothing either,
or none as a tool window; otherwise USER names the window that has the
button, the activated one itself (`WS_EX_APPWINDOW`) or else the top owner.
So a box of a program presses the program's button, whichever button was
pressed before.

Phone Dialer at its first start shows its window, owned by a hidden window
of its own and with `WS_EX_APPWINDOW`, and its Location Information box
over it. Its button is pressed after the box closes because the window was
in front when the taskbar added the button; its activation, whose top
owner is hidden, is told nothing. A window of that kind shown without the
activation and activated later leaves the button that was pressed as it is,
in Windows 98 as in Neo98.

Neo98 told the shell nothing for an owned window, or lifted the button for
an owned tool window: a box activated while another window of its program
was in front left that window's button pressed (`User::NotifyActivation`).
Measured in Windows 98 SE and 95 OSR2 with `tools/taskbar_button_fixture.c`
(Phone Dialer's box closed with the mouse; a pop-up of a visible window
shown without the activation while another window is in front, then
activated). Test: `tools/test_taskbar_button_host.py`.

The buttons themselves are COMCTL32's tab control, drawn by Explorer on
`WM_DRAWITEM` with `DrawCaptionTempA` and `DC_INBUTTON`: USER fills the whole
button with its dither when it is pressed (`DC_ACTIVE`) and with the brush
of `COLOR_BTNFACE` when it is not. After Phone Dialer had run, a raised
button kept the checkered face and the bold label of its pressed state, the
new label drawn over it one pixel off ("Firstt"): a 16-bit part of TAPI asks
`GetSysColorBrush(COLOR_BTNFACE)` of USER.EXE, draws with it and deletes it,
and the 16-bit handle is the low word of the 32-bit one. GDI names the same
object by that word, but `DeleteObject` protected the system brushes by
comparing whole handles, so the brush died and every later fill with it
filled nothing. It compares the objects now (`Gdi::SameObject`); the test
checks the checkered button on the screen at each step.

Which window has a button is USER's decision too, made when the window
shows (`TaskbarButton`): `WS_EX_APPWINDOW` has one, `WS_EX_TOOLWINDOW` none,
a window of a module for 4.0 one when it has no owner and none under an
owner for 4.0. Every other window is judged as a window of a program for
3.x: it needs a system menu or a minimize box and a caption (or to be
minimized, or to cover the monitor), and its owner must leave it the button:
an owner that is a tool window does not, and an owner that itself looks like
a window with a button leaves it one only while that owner is parked 100
pixels right of and below the monitor, where programs for 3.x hid their
main windows; a window without an owner has none while it is parked.

For the activation USER goes to the top owner. A top owner for 4.0: the
activated window when it is one for 4.0 with a button, else the top owner
when it has one, else none. A top owner for 3.x is judged by its look: a
tool window tells none, a window that looks like one with a button tells
itself when its owner leaves it the button and none otherwise, and any
other goes on to its last active pop-up, judged the same way once (by the
rule of 4.0 if that is a window for 4.0). USER also asks that the top owner
belongs to the queue in front; a top owner in another thread or another
process, or one given with `SetWindowLong(GWL_HWNDPARENT)`, passes that test
in Windows 95 and 98 alike, so the port leaves it out.

Two dialogs of Windows' own programs have a button of their own for this
rule: Calculator's Statistics Box and Disk Defragmenter's Scheduled Settings
(`DEFRAG.EXE /SAGESET:1`, which the Maintenance Wizard opens) are dialogs of
programs for 4.0 without an owner. Measured in Windows 98 SE with
`tools/taskbar_dialog_fixture.c`, which counts the items of the taskbar's tab
control before and after each: one more each, as in Neo98. Test:
`tools/test_taskbar_dialog_host.py`.

Measured in Windows 98 SE and 95 OSR2 with `tools/top_owner_fixture.c`
under Explorer, with the windows of a library for 3.10
(`tools/dialog_edge_old_dll.c`): a captioned window of the program under a
bare pop-up of the library has a button of its own and presses it, so does
a captioned pop-up of the library under such a pop-up; a pop-up under an
overlapped window of the library presses the owner's; one under a parked
window of the library presses none, and the parked window has no button.
Neo98 gave only a window without an owner or with `WS_EX_APPWINDOW` a
button and named the top owner when it had one. Test:
`tools/test_top_owner_host.py`.

The full-screen state travels with the same message: USER tells the shell
again (`lParam` 1, which SHELL turns into `HSHELL_RUDEAPPACTIVATED`) when
the active window comes to cover the screen or stops covering it, and names
the window by the same rule. DxDiag's DirectDraw and Direct3D tests in
full-screen mode draw into a window without a style and without a size,
owned by DxDiag's dialog; DirectDraw shows it and makes it cover the
screen. Neo98 named that window itself (`User::RefreshShellActivation`, and
the activation through `SetFocus`), Explorer's taskbar added a button for
it, and the button stayed, empty or with the caption of the Direct3D 8 and
9 device windows, after the window was gone. USER names the owner now; where the
rule names nothing, the active window itself if it is visible, and none
when it is hidden. DxDiag's window hides while it still covers the screen,
so the change that ends the full screen comes with the window hidden, and
naming it then left the same button. Measured in Windows 98 SE under QEMU
with the same fixture: the taskbar has as many buttons at every step as
before the test window was made. Test:
`tools/test_ddraw_taskbar_host.py` with `tools/ddraw_taskbar_fixture.c`,
which counts the items of the taskbar's tab control around an owned window
taken for the exclusive full-screen level.

## A program started from the Run box

A program that Explorer starts from Start > Run comes to the front, whether
it shows its window at once or seconds later (measured in Windows 95 OSR2
and Windows 98 SE with `tools/run_foreground_fixture.c`: the fixture opens
the box with the taskbar's command, fills its field and presses Enter with
`keybd_event`; `tools/test_run_foreground_host.py`). Neo98 does the same.
A report of Notepad opening inactive from the Run box, on a busy machine
with real keys, is not reproduced this way: in its log Notepad showed its
window before Explorer had ended the Run box, which these runs do not reach.
`NEO98_TEST_HOLD_STARTER=1`, a hook for tests, brings that order about: the
thread that started a program is not resumed from a wait until a window of
the new process shows, or ten seconds have passed (`CreateProcessA`,
`Application::Runnable`). Explorer's Run thread waits once between
`CreateProcess` and the end of its box, for the taskbar's answer to a
`WM_NOTIFY`, and Neo98's threads take turns only at waits, so the new
program can run its start up to its first `ShowWindow` there. Then the
program takes the foreground with its start permission; the Run thread sets
the focus in its box again, which activates the box in Explorer's queue
without the foreground; Explorer's window hears `WM_ACTIVATEAPP(TRUE)` and
calls `SetForegroundWindow` for the desktop, which succeeds because
Explorer's queue took the last input (Enter): the program ends behind the
desktop, as `tools/test_run_foreground_host.py` shows under the hook.
Windows 95 and 98 take each of these steps the same way (measured with
`tools/foreground_return_fixture.c`, test
`tools/test_foreground_return_host.py`).

What keeps Windows' order is mostly how long the new program takes. The
same fixture starts a program that shows its window at its very start,
sends a message to a second thread right after `CreateProcess` and sets the
focus again, as the Run thread does. Windows runs the new process at once
(in Windows 98 its window existed while the second thread answered, in
Windows 95 even before `CreateProcess` returned), but it shows it and takes
the foreground only after those steps: it comes in front, and the starter
hears no `WM_ACTIVATEAPP`. Neo98 runs a child in its parent's place whenever
the parent's round ends, which a busy machine brings about at any point;
`NEO98_TEST_SEND_YIELDS=1`, a hook for tests, ends the round of a process
where one of its threads starts to wait for another thread of its own, and
showed the race without the other hook: the new program came in front while
the starter waited for its second thread, and lost the foreground to the
starter's window. A process another one has just started waits while the
thread that started it goes on, until that thread waits for something other
than the answer or the end of a thread of its own process
(`Application::HeldByStarter`);
the program then comes in front under the hook too. `NEO98_TEST_HOLD_STARTER`
holds the starter instead and still brings the old order about, as it is
meant to.

The hold ends by what the starter does, not by the clock: after 50000 calls
of the starter's process (the Run thread makes some 200 between
`CreateProcess` and its wait, the jobs of the first logon up to 40000), and
after ten seconds only for a starter that computes without calling anything.
It used to end after half a second of the clock, and a busy machine used
that up before the Run thread had ended its box: the program came up behind
the desktop without an active window in its thread (`GetActiveWindow` 0),
and its Print To File dialog had no owner. `NEO98_TEST_TURN_PAUSE`, a hook
for tests, brings that about without loading the machine: the host sleeps
after every turn of a thread, of every process or of the one named
(`150000:EXPLORER.EXE` pauses Explorer's threads 150 ms a turn, and the Run
thread then needs over a second); `tools/test_run_foreground_host.py` runs a
second session so, where the program that shows its window at once ended
behind the desktop (`0,0,Progman`) before and comes in front now.

That the time is what decides, and no rule of the foreground, was measured
in Windows 98 SE with `tools/foreground_handoff_fixture.c`: a window in front
that hands the foreground to a window of another thread itself, as the Run
box hands it to the desktop before it starts the program, is deactivated
during its `SetForegroundWindow` (its thread's `GetActiveWindow` is 0
afterwards), and its `SetFocus` activates it again with
`WM_ACTIVATEAPP(TRUE)`. Only a queue that another thread takes the
foreground from keeps its window until it reads its messages (below). So in
Windows too a program that showed its window before the Run thread's
`SetFocus` would lose the foreground to the desktop; the wait of the new
process stands for the time its start takes there. Test:
`tools/test_foreground_handoff_host.py`.

## A queue that loses the foreground to another thread

When a thread takes the foreground from another queue, USER's switch makes
its own queue the foreground at once and posts the old foreground queue an
event; the old queue's own thread deactivates its active window when it
next reads its messages in `GetMessage` or `PeekMessage`
(`WM_NCACTIVATE(FALSE)`, `WM_ACTIVATE(WA_INACTIVE)`, `WM_ACTIVATEAPP(FALSE)`
to the windows of its task, `WM_KILLFOCUS` with wParam 0 to its focus
window). Until then that queue keeps its active window and its focus, and
the wait for the answer of a `SendMessage` does not read the event. A
`SetFocus` of that thread on a window under its active window activates
nothing, so its window hears no `WM_ACTIVATEAPP(TRUE)` and asks for nothing.
A window that its queue had activated already without the foreground (the
activation in the caller's own queue) gets `WM_NCACTIVATE(TRUE)` and comes
to the top when its queue takes the foreground, and its task hears
`WM_ACTIVATEAPP`.

A thread that waits for messages in `WaitMessage` or
`MsgWaitForMultipleObjects` when the event comes ends its wait as for input,
and the read that follows carries the event out (not measured; the read is).
Neo98 counted such a thread runnable for the event but went on waiting, so
the thread ran in its wait without end and the session was never idle:
Explorer's main thread waits so after Start > Run starts a program, and when
RUNDLL32 took the foreground for Passwords at that moment, a test that waits
for an idle session waited in vain (`test_foreground_system_host`, 15 of 17
on some runs; `src/x86_multiwait.cpp`).

Measured in Windows 98 SE with `tools/foreground_deferred_fixture.c`: A in
front, with the last input, sends a message to its second thread, which
lets B (started by A) show its window and answers only after B's
`ShowWindow` returned. B is in front; after the send A's `GetActiveWindow`
is still A's window, which heard nothing during the send; A's `SetFocus`
brings no `WM_ACTIVATEAPP`; A's next message read deactivates its window,
and B stays in front.

Neo98 deactivated the old foreground's window from the thread that took the
foreground, with messages its thread received also while it waited for the
answer of a `SendMessage`, and left that queue without an active window at
once: A's `SetFocus` activated its window again in its own queue, A heard
`WM_ACTIVATEAPP(TRUE)`, and a window like Explorer's that asks for the
foreground then took it back. Now the switch posts the event
(`User::PostQueueDeactivation`, `Application::DeactivateQueue`). A switch
that runs for the old foreground's own request (`SetForegroundWindow` on a
window of another thread) deactivates that queue's window from the switch,
as before. Test: `tools/test_foreground_deferred_host.py`.

A message posted to the old foreground's window comes before the
deactivation, whether it was posted before or after the switch. Measured in
Windows 98 SE and 95 OSR2, which answer alike:

- `tools/paint_deactivation_fixture.c`: A in front, with the focus in an
  edit field and an owner-drawn menu bar, invalidates the field and reads
  its messages; while the field paints (its `WM_CTLCOLOREDIT` to A's window)
  B posts `WM_APP` to A's window and shows its own window, which takes the
  foreground. A's next read hands out `WM_APP`, and only after it A's
  window hears `WM_NCACTIVATE(FALSE)` and `WM_ACTIVATE(WA_INACTIVE)`.
- `tools/post_deactivation_fixture.c`: A in front stops reading its
  messages; B posts `WM_APP` to A's window and calls `SetForegroundWindow`
  on its own window, in this order or the other, and A reads again, with
  `GetMessage` or with `PeekMessage(PM_REMOVE)`, with and without a paint
  pending. In all eight cases A's window hears `WM_APP` first, then the
  deactivation, then `WM_PAINT` (orders PNA and PNAW).

Neo98 took the deactivation at the start of every read, before it looked at
the posted messages (order NAP), unless the read had painted controls in
between (`ServeControlPaints`), which gave Windows' order in the first case
only. Now a read that finds a posted message it takes, of the right window
and range, leaves the deactivation for a later read
(`User::PostedBeforeDeactivation`, `GetMessage` and `PeekMessage` in
`src/x86_app.cpp`); a read without one deactivates first, before input and
paint, as before. A program closed with a posted `WM_CLOSE` just before or
after another takes the foreground therefore destroys a window that is
still the active one of its queue: `DestroyWindow` hands the activation on
and sets the queue's focus to NULL, with `HCBT_SETFOCUS` for no window, in
the program's thread although another thread is in front. Tests:
`tools/test_paint_deactivation_host.py`, `tools/test_post_deactivation_host.py`
(12 checks).

## Hot keys and a program that does not read its messages

USER hands its list of hot keys to the keyboard's VxD, which looks at every
key as it happens, before a queue takes it: the hot keys of `RegisterHotKey`
(Explorer's Windows key + R, + E, + F and the others) and the Windows key
alone (the Start menu) work whatever the program in front does, also for
keys of `keybd_event`. Neo98 looked only when the queue that had the focus
read the key, so a program that pressed Windows key + R and then waited
without reading its messages never had its Run box
(`User::KeyEventHotKeys`, called from `Application::RawKey`). Explorer then
activates the Run box, which deactivates the program's window: the
activation sends that window `WM_NCACTIVATE` and `WM_ACTIVATE` only while its
thread reads sent messages, and a thread in `Sleep` reads none, as one in
`WaitForSingleObject` (`Application::SendActivation`).

Measured in Windows 98 SE and 95 OSR2 with `tools/windows_key_fixture.c`:
Windows key + R with `keybd_event` opens the Run box with no window of the
program there, and with the program's window in front while its thread
sleeps. Test: `tools/test_windows_key_host.py`.
