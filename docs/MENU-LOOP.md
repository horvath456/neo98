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

## Where a submenu opens

When an item with a submenu is chosen, USER opens the submenu with its
client area against the parent's client area and its first item level with
the item: left = parent right - 2 frames, top = item top - frame (the frame
of a popup is the offset of its client). Without room on the right it opens
to the left of the parent, its right edge one frame inside the parent's
left edge; without room below it ends level with the bottom of the item
(bottom = item bottom + frame). Measured in Windows 98 SE at 640x480 with
`tools/menu_place_fixture.c` (frame 3): a parent at 213,160-308,217 gets its
submenu at 302,177; at 520,60-615,117 the submenu goes to 402,77-523,151;
at 520,400-615,457 to 402,366-523,440.

Neo98 had placed the submenu with the placement of `TrackPopupMenuEx` and
`TPM_VERTICAL`, the item's row as the rectangle to avoid: one that did not
fit on the right opened below the item, over its parent (Explorer's New in
a context menu near the right edge of the screen). `OpenPopupChild`
(`src/user_menu_tracking.inc`) now places it as above.

## The text after a tab

An item's text after a tab (`Find &Next\tF3`) starts in a column common to
the popup. Windows 98 leaves 9 empty pixels between the widest text before
a tab and that column, in Notepad's Search menu ("Find Next", F3) and in
its Edit menu ("Word Wrap", Ctrl+X and F5) alike, and 21 after F3 to the
border. Neo98 drew the column 5 pixels further left with the same width of
the popup; it now draws it one pixel less than the average width of the
menu font right of the column's origin (`ServePopupPaints`).

`tools/test_menu_place_host.py` checks the three placements by these rules
and, in a picture of the Search menu held open, the 9 empty columns.
