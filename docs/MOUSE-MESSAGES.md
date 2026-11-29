# The messages of the mouse

USER turns every event of the mouse into messages for one queue: the queue
of the window under the pointer, or of the window that holds the mouse
(the capture), or, while a button is down, of the window the first press
went to (`RouteMouse`, `src/user.cpp`).

## WM_SETCURSOR

For every mouse message its queue takes, USER asks the window under the
pointer which cursor to show: `WM_SETCURSOR` with the window in `wParam`,
the hit code in the low half of `lParam` and the mouse message in the high
half. That is one for each move, also for a move to the point where the
pointer is already (`mouse_event` with `MOUSEEVENTF_MOVE` makes one), one
for each press and one for each release, after the one `WM_NCHITTEST` of the
window search. While a window of the queue holds the mouse, USER sends none.
A disabled window of the top level answers the search with `HTERROR`
without being asked `WM_NCHITTEST`; its `DefWindowProc` activates the box
that disabled it ([ACTIVATION-QUEUES.md](ACTIVATION-QUEUES.md)).
`DefWindowProc` gives the parent first refusal and then picks the sizing
arrows on a frame and the class cursor in the client area
(`Application::DefaultSetCursor`, `src/x86_cursor.cpp`).

Neo98 sent `WM_SETCURSOR` only when the hit code or the window under the
pointer changed, asked the window with `WM_NCHITTEST` a second time for it,
and sent none for presses and releases (`User::PointerOver`,
`src/user_cursor.inc`). A packet of the host that neither moves nor changes
a button (its own echo of `SetCursorPos`) is no mouse message and asks no
window anything.

## Windows that change under a still pointer

A window of the top level that appears, goes, moves, changes its size or
its place in the order, anywhere on the screen, makes the window under the
pointer take a move at the point where the pointer stands: `WM_MOUSEMOVE`,
`WM_NCHITTEST` and `WM_SETCURSOR`. So the cursor of the window that comes
under a still pointer shows (the arrow of a program that has finished
loading, the I-beam of a field a box uncovers). Neo98 did not move: the
pointer kept the shape of the window that had been there. The geometry pass
asks for the move (`User::TakePointerMoveRequest`, `src/user_visible.inc`,
and the order in `Application::PositionWindows`), and the next thread that
routes input makes it (`Application::PointerMoveInPlace`): no input of the
hand, so neither DirectInput nor the screen saver's time sees it.

## Measured

In Windows 98 SE and 95 OSR2 with `tools/set_cursor_fixture.c`, which counts
what a window W (I-beam) and a window V (cross) over it hear:

| Step | W: `WM_SETCURSOR`, `WM_MOUSEMOVE`, `WM_NCHITTEST` | V | Cursor |
| --- | --- | --- | --- |
| five moves of a pixel | 5, 5, 5 | | |
| three moves to the same point | 3, 3, 3 | | |
| `SetCursorPos` a pixel further | 1, 1, 1 | | |
| V shown under the still pointer | 0, 0, 0 | 1, 1 | cross |
| V hidden again | 1, 1, 1 | | I-beam |
| a window shown elsewhere | 1, 1, 1 | | |
| that window hidden | 1, 1, 1 | | |
| a press and a release | 2: `WM_LBUTTONDOWN`, `WM_LBUTTONUP` | | |
| half a second without input | 0, 0, 0 | | |

Test: `tools/test_set_cursor_host.py`.
