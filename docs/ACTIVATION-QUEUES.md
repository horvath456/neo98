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

## A program started from the Run box

A program that Explorer starts from Start > Run comes to the front, whether
it shows its window at once or seconds later (measured in Windows 95 OSR2
and Windows 98 SE with `tools/run_foreground_fixture.c`: the fixture opens
the box with the taskbar's command, fills its field and presses Enter with
`keybd_event`; `tools/test_run_foreground_host.py`). Neo98 does the same.
A report of Notepad opening inactive from the Run box, on a busy machine
with real keys, is not reproduced this way: in its log Notepad showed its
window before Explorer had ended the Run box, which these runs do not reach.
