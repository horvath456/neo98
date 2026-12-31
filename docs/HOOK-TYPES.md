# Hook types

`SetWindowsHookEx` of Windows 98 SE takes thirteen types. Neo98 calls the
hooks of each type where USER calls them (`src/x86_hooks.cpp`,
`src/win98_hooks.h`); what that is was measured in Windows 98 SE under QEMU
with `tools/hook_types_fixture.c` (`tools/test_hook_types_host.py`).

## What SetWindowsHookEx answers

| Type | For a thread | For all threads (a DLL, or the program's own module) |
| --- | --- | --- |
| -1 `WH_MSGFILTER`, 2 `WH_KEYBOARD`, 3 `WH_GETMESSAGE`, 4 `WH_CALLWNDPROC`, 5 `WH_CBT`, 7 `WH_MOUSE`, 8 `WH_HARDWARE`, 9 `WH_DEBUG`, 10 `WH_SHELL`, 11 `WH_FOREGROUNDIDLE`, 12 `WH_CALLWNDPROCRET` | set | set (measured for 10 and 12) |
| 0 `WH_JOURNALRECORD`, 1 `WH_JOURNALPLAYBACK` | 0 | set |
| 6 `WH_SYSMSGFILTER` | 0 | set (not measured) |
| -2, 13 to 15, 100 | 0 | 0 |

A refusal leaves the last error as it was: Windows 98 sets none, also for a
type it does not know. Neo98 set error 120 for the types it had no
producer for and 1426 for an unknown type, and refused `WH_SYSMSGFILTER`,
`WH_HARDWARE`, `WH_DEBUG`, `WH_SHELL`, `WH_FOREGROUNDIDLE` and
`WH_CALLWNDPROCRET`.

## A hook for a thread of another process

`SetWindowsHookEx` takes the thread of any process (measured in Windows 98 SE
under QEMU with `tools/thread_hook_fixture.c`):

- The module is the hook's DLL, none, or the program itself. Without a module
  Windows calls the bare address in the other process, which holds the same
  code there only when it runs the same program. Neo98 calls a procedure of a
  program only in a process of that program, and takes a procedure in a DLL as
  if the DLL was named.
- The DLL comes into the other process with the first event of the thread.
  Only that thread hears the hook: its own hooks before those of the session,
  the latest first. The next one runs when the procedure calls
  `CallNextHookEx` with the handle; with 0 for the handle it does not.
- A handle is the same in every process. Whichever process gives it to
  `UnhookWindowsHookEx` takes the hook away, the one it is called in too; that
  holds for a hook of the session as well. The second call answers 0 and
  leaves the last error.
- The hook stays when the program that set it ends, and ends with the thread.
  A hook of the session ends with its program.
- For a thread that does not exist the answer is 0, and the last error stays.

Neo98 answered 0 with error 87 for every thread of another process, and each
process counted its own handles, so that the procedure of a session hook
could not call the next one with the handle its DLL keeps in a shared section.
The hooks are in `session_hooks` (`src/x86_hooks.cpp`); the process of the
thread takes its entry when that thread uses the chains.

## Before and after the window procedure

`WH_CALLWNDPROC` runs before the procedure of a sent message with a
`CWPSTRUCT` (lParam, wParam, message, hwnd), `WH_CALLWNDPROCRET` after it
with a `CWPRETSTRUCT` (lResult, lParam, wParam, message, hwnd). Both are
the hooks of the **sending** thread, as in the 16-bit USER underneath:

- a message to a window of the thread: wParam 0, the order hook, procedure,
  return hook;
- a message to a window of another thread or process: the sender's hooks
  with wParam 1 around the wait; the receiving thread's own hooks are not
  called;
- the return hook sees what the procedure answered; an lResult it writes
  into the structure does not reach the sender;
- a message dispatched from the queue and one called with `CallWindowProc`
  pass neither hook; the messages `CreateWindowEx` sends (`WM_NCCREATE`,
  `WM_NCCALCSIZE`, `WM_CREATE`, `WM_SIZE`, `WM_MOVE`, `WM_PARENTNOTIFY`)
  and a dialog's `WM_INITDIALOG` pass both.

The control of Windows Media Player (MSDXM.OCX) sets a return hook for its
thread before it opens a property frame and gives the frame its caption at
`WM_INITDIALOG`.

Neo98 called the receiving thread's `WH_CALLWNDPROC` with wParam 1 for
every sent message and had no return hook. A window procedure with a return
hook waiting is no tail of its gate, so a saved state waits until it has
returned (`CallWindowProcedure`, `SendDispatch` in the state frame lists).

A 16-bit hook gets its record in the 16-bit form on the stack of its task.
When it passes it on with `CallNextHookEx`, the next 16-bit hook gets the same
far pointer and the next 32-bit one the record the first was made from
(`Win16NextHook`, `src/win16_user.cpp`). Neo98 took the far pointer for a flat
address of a 32-bit record: the setup of QuickTime 2.1 sets such a hook while
QTNOTIFY.EXE has one, and ended with a page fault. A 16-bit hook for all tasks
stays in the process that sets it.

## WH_SHELL

The shell hook hears what SHELL's own hook hears (`User::NotifyShell`), in
the thread that causes it, the thread's chain before the one for all
threads:

| Event | Code | wParam |
| --- | --- | --- |
| a window of the taskbar's kind shows (also one made visible) | 1 `HSHELL_WINDOWCREATED`, then 4 `HSHELL_WINDOWACTIVATED` | the window |
| its caption changes | 6 `HSHELL_REDRAW` | the window |
| it is hidden (destroying it later says nothing more) | 2 `HSHELL_WINDOWDESTROYED` | the window |
| a tool window shows | 4 only | 0 |
| an owned window | nothing | |

lParam of `HSHELL_WINDOWACTIVATED` is 0, nonzero for a window that covers
the screen. Which windows count is the taskbar's rule (`ShellVisibility`).
Before, Neo98 refused the hook. `HSHELL_LANGUAGE` (8) comes when the layout
of the program with the focus changes, on a Windows with more than one
([KEYBOARD-MAP.md](KEYBOARD-MAP.md)); INTERNAT.EXE shows its indicator by it.

## Journal hooks

`WH_JOURNALRECORD` and `WH_JOURNALPLAYBACK` are hooks of the session, set
for all threads with the procedure in the program or in a DLL. Windows 98
calls a journal hook in the thread that set it, and only when that thread
reads its messages (`GetMessage`, `PeekMessage`; a `MsgWaitForMultipleObjects`
or `WaitMessage` returns as for input): measured with a second thread that
reads the input while the first waits for an event, the record hook heard
nothing until the first thread pumped, then everything, and the playback
hook played nothing until then (`record.thread`, `playback.thread`). Neo98
does the same (`src/x86_hooks.cpp`): the hooks are kept for the session with
the thread that set them, and each thread serves its own at the start of
every reading of its messages (`ServeJournal`).

- **Record.** For each event taken from the input queue the hook gets
  `HC_ACTION` and an `EVENTMSG`: a key as its message (100h, 101h), paramL
  the virtual key in the low byte and the scan code in the high byte, paramH
  the repeat count with 8000h for an extended key (Right: 4D27h, 8001h), a
  time and no window; a mouse move as 200h with the point on the screen and
  no window; a button as its message with the point and the window under it
  (201h, 202h of a button control), and a move after a button went up. The
  first event is a move to where the pointer stands, heard right after the
  hook was set. A message posted to a window is no event.
- **Playback.** The real devices are off while the hook is set. The system
  asks for an event with `HC_GETNEXT` (twice for the first event, then once
  each, and once more before a mouse move) and takes it with `HC_SKIP`; the
  answer of `HC_GETNEXT` is the time to wait, 0 at once. A key of the hook
  becomes `WM_KEYDOWN` or `WM_KEYUP` of the focus window with lParam repeat
  count 1 and paramH in the high word (C000h added for a release), and
  `TranslateMessage` makes the characters: "A" (41h) and "B" (42h) typed
  "ab". A mouse event moves the pointer to paramL, paramH and presses or
  releases its button: a move and a click played on a button click it.
- Ctrl+Esc and Ctrl+Alt+Del of the devices end every journal hook and post
  `WM_CANCELJOURNAL` to the thread of each (not measured).
- While a playback hook is set and for 2048 ms after the last one went, USER
  makes no animations and draws captions without their gradient
  ([CONTROL-PANEL.md](CONTROL-PANEL.md)).

The record hook of NetMeeting's whiteboard and the playback of `SendKeys`
in the run-times of Visual Basic 4 and 5 use them.

Not the same in Neo98: Neo98 also records the move USER makes at the pointer
when a window of the top level appears elsewhere on the screen; Windows 98
records the move after a window goes, not this one.

## The keyboard and mouse hooks

`WH_KEYBOARD` and `WH_MOUSE` run while `GetMessage` or `PeekMessage` hands
the thread a message of the input of the devices: `HC_ACTION` when the
message is removed, `HC_NOREMOVE` when it stays; an answer other than 0
discards it. Measured in Windows 98 SE under QEMU with the thread's hooks
(`input` lines of the fixture):

| The message | `WH_KEYBOARD` / `WH_MOUSE` |
| --- | --- |
| a key of `keybd_event` or `SendInput` | called |
| a move or a button of `mouse_event` or `SendInput` | called |
| `WM_KEYDOWN`, `WM_KEYUP`, `WM_LBUTTONDOWN`, `WM_LBUTTONUP`, `WM_NCMOUSEMOVE` posted by the thread to its window | not called |
| the same posted by a second thread, or by another process to a window of its own | not called |
| a posted one looked at with `PM_NOREMOVE` | not called |

Neo98 called both hooks for every key and mouse message it handed out,
posted or not (`Application::InputHook`); it now asks USER whether the
message came from the input queue (`User::LastMessageHardware`).

## The other types

`WH_SYSMSGFILTER` runs with `WH_MSGFILTER` (`CallMsgFilter`, the modal
loops of menus and dialogs). `WH_DEBUG`, `WH_FOREGROUNDIDLE` and
`WH_HARDWARE` are set as in Windows and not called (`WH_HARDWARE` is not
called by Windows 98 for a 32-bit program either).

## The WinEvents USER raises

`SetWinEventHook` hooks hear what programs raise with `NotifyWinEvent` and
what USER raises itself (`src/x86_win_event.cpp`). Magnifier follows the
pointer, the focus and the caret by them (its MAG_HOOK.DLL sets an
in-context hook for all events). Measured in Windows 98 SE with an
out-of-context hook (`tools/shell_walk_fixture.c`):

| What happens | Events (object, child) |
| --- | --- |
| the mouse moves the pointer, also through `mouse_event` | `EVENT_OBJECT_LOCATIONCHANGE` of no window, `OBJID_CURSOR`; none for `SetCursorPos` |
| a caret is created, shown, moved, hidden, destroyed | `EVENT_OBJECT_CREATE`, `SHOW`, `LOCATIONCHANGE`, `HIDE`, `DESTROY` of its window, `OBJID_CARET` |
| an edit gets the focus | `EVENT_OBJECT_FOCUS`, then its caret's `CREATE`, `LOCATIONCHANGE`, `SHOW` |
| a character typed into an edit | the caret's `HIDE`, `LOCATIONCHANGE`, `SHOW`, then `EVENT_OBJECT_VALUECHANGE` of `OBJID_CLIENT` |
| the focus leaves an edit | the caret's `HIDE` and `DESTROY`, then the `FOCUS` of the next window |
| a window is created, shown, moved, renamed, hidden, destroyed | `CREATE`, `SHOW` with `EVENT_SYSTEM_FOREGROUND` and the focus, `LOCATIONCHANGE`, `NAMECHANGE`, `HIDE`, `DESTROY` |

The pointer's event is raised in the thread that takes the move from its
queue (a mouse of the host is no thread of a program), the one of
`mouse_event` in its caller; the hiding of the caret around a paint raises
none. Not raised yet: the `CREATE` of a child window, the
`VALUECHANGE` of an edit created with text, and the caret's `HIDE` and
`SHOW` around `EM_SETSEL` (`docs/KNOWN-GAPS.md`).

## Tests

`tools/test_hook_types_host.py` runs `tools/hook_types_fixture.c` and
compares each line with Windows 98 SE: the answers of every type, the
order and the structures of both window procedure hooks for a message of
the thread, of another thread, a dispatched one, `CallWindowProc`,
`CreateWindowEx` and a dialog, the shell events of five kinds of windows,
and the journal lines as Neo98 answers them today.

`tools/test_thread_hooks_host.py` runs `tools/thread_hook_fixture.c` with its
hook DLL and compares each line with Windows 98 SE.

`tools/test_shell_walk_host.py` compares the WinEvents above with Windows 98 SE.
