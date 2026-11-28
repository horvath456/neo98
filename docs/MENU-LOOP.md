# The loop of a tracked menu

While a popup menu or the menu bar is tracked, USER runs a modal loop of its
own (`TrackPopupMenu`, the menu bar after a click or F10). Neo98's loop is in
`Application::RunMenuLoop` (`src/x86_menu_tracking.cpp`): it takes the
input of the menu itself (`User::DispatchPopupInput`), sends `WM_ENTERIDLE`
to the owner when the queue is empty, and hands every other message of the
thread on.

## Timers

Handing a message on means dispatching it, as `DispatchMessage` does and as
the modal dialog loop does (`src/x86_dialog.cpp`): a `WM_TIMER` whose
`lParam` is a timer procedure (a `TIMERPROC` given to `SetTimer`, USER's own
for a flashing caption) calls that procedure, and `WM_SYSTIMER` of the mouse
hover goes to USER's hover timer. The loop used to send every message to the
window procedure; the window procedure ignores a `WM_TIMER` it did not ask
for, so a program's timer callbacks stopped for as long as a menu was open:
an animation stood still, a clock did not move, and a program that ends its
own menu from a timer (`EndMenu`) never got out of `TrackPopupMenu`.

`tools/test_menu_place_host.py` runs `tools/menu_place_fixture.c`, which
opens a submenu and ends the menu from a timer procedure.
