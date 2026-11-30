# The order of windows

Top-level windows stand in one list, front to back. The topmost windows
(`WS_EX_TOPMOST`) come first, as a band of their own, then the others. An
owned window stands above its owner: USER's owner pass
(`src/win98_owner_zorder.h`) moves the windows a window owns along with it
whenever it changes its place.

## Owners and the topmost band

`SetWindowPos` with `HWND_TOPMOST` or `HWND_NOTOPMOST` changes the band of
more than the one window, as Windows documents it: "When a non-topmost
window is made topmost, its owned windows are also made topmost. Its owners,
however, are not changed. ... When a topmost window is made non-topmost, its
owners and its owned windows are also made non-topmost windows."

| Request | The window | Its owned windows | Its owners |
| --- | --- | --- | --- |
| `HWND_TOPMOST` | topmost, at the top of the band | topmost, above it | as they were |
| `HWND_NOTOPMOST` | ordinary, at the top of the others | ordinary, above it | ordinary, below it |

Neo98 moved only the window: an owner made topmost went to the top of the
band and its owned window stayed outside it, below the owner, where an
`HWND_TOP` of any other window could even come between them. The owned
windows change band before the owner pass orders them (`OwnedBand` in
`src/user.cpp`), and a window that changes band has its owned windows put
above it again; the owners of a window leaving the band stand right below
it. An owned window made topmost after its owner leaves the owner in the
band.

`tools/test_owned_topmost_host.py` (`tools/owned_topmost_fixture.c`) follows
a plain window, an owner and its owned popup through three cases: the owner
made topmost and then the owned window, the owned window alone, and the
owner made topmost and the owned window made non-topmost.

## The owner pass and an order that does not change

USER checks a request of `SetWindowPos` (or of a `DeferWindowPos` batch)
before its owner pass: a window that stands where the request puts it
already gets `SWP_NOZORDER`. The owner pass then moves the window's group in
the loop that applies the batch, each window behind the one before it.
Neo98 makes the group's entries before that check
(`User::PrepareOwnedPositions`) and checked every one of them against the
order before anything moved. When the hidden pop-ups a window owns stood
right above it (an Explorer window and its tooltips), they and the window
followed each other already: only the first pop-up came to the front, and
the window stayed behind the one that covered it. An entry behind the
window of an earlier entry that moves now goes with that window
(`Application::PositionWindows`, `src/x86_position.cpp`).

Measured in Windows 98 SE and 95 OSR2 with `tools/explorer_raise_fixture.c`:
window A, two hidden pop-ups A owns made after it (right above A), and
window B made last; `SetWindowPos(A, HWND_TOP)` brings A in front of B, with
its pop-ups above it. Test: `tools/test_explorer_raise_host.py`.

A window of the top level whose place in the order changes makes the window
under the pointer take a move ([MOUSE-MESSAGES.md](MOUSE-MESSAGES.md)).

The tooltip of the Start button shows the same: Explorer brings the
taskbar to the front when the Start menu opens, and in Windows 98 the
taskbar then covers the tip that was showing (its window stays visible); the
tip is not on the screen over the open menu. Neo98 lost that raise in the
owner pass and left the tip over the menu. A press at once, before the tip
has shown, opens the menu with the tip over it in Windows 98 as now in
Neo98; Windows 95 hides the tip while its menu is open. Measured with
`tools/start_tip_fixture.c` (screenshots under QEMU); test:
`tools/test_start_tip_host.py`.

## The paint order of siblings that overlap

A child window created later goes below the children there already
(`GW_CHILD` names the first one created). USER hands `WM_PAINT` to the parent
before its children and to the children of one parent front to back, so
where siblings overlap without `WS_CLIPSIBLINGS` the one lower in the order
paints last and ends on top; a sibling invalidated alone paints over the
others. Neo98 does the same for windows whose procedure paints
(`NextPaintWindow`). The content of its own controls (an EDIT, a scroll bar)
the composition draws after the programs have painted, so an EDIT above a
window of the program ended on top of it where Windows paints that window
last: the up-down of COMCTL32 aligned with its edit, which Windows draws
over the edit's border, was covered by the edit. Each window now carries
when it became invalid, when its procedure last painted and when the
composition last drew it (`invalid_mark`, `paint_mark`, `drawn_mark`); when
the composition draws an EDIT for an invalidation and a sibling below it
that overlaps has painted since, that sibling owes the overlapping part
again and paints it over the EDIT. A redraw of the EDIT for a change of its
own (its text, the caret) leaves it on top, as Windows' EDIT draws its text
at once.

Measured in Windows 98 SE with `tools/sibling_paint_fixture.c`: three
children of a class of the program and an EDIT with such a child in both
orders, after showing, invalidating the parent or a single child, moving one
to the top or the bottom, `RedrawWindow` with `RDW_ALLCHILDREN`; test:
`tools/test_sibling_paint_host.py` (the order of the children and the
colours where they overlap). Two things differ in the messages, not in the
pixels: the window under the EDIT gets the extra `WM_PAINT`, and a sibling
that moves or is shown again does not make the siblings it uncovers paint
(Windows sends them `WM_PAINT` for the uncovered part).

A sibling without `WS_CLIPSIBLINGS` that is hidden gives the area it
covered to its parent with `RDW_ALLCHILDREN` (`SettleGeometry`), so the
siblings it painted over repaint it: their visible regions did not change, and
Neo98 invalidated nothing there. And when a window of the program ends a paint
(`EndPaint`), a button, static or EDIT below it that overlaps it without
`WS_CLIPSIBLINGS` and became invalid since the window's paint before (in the
round this paint serves) draws again, as it paints after that window in
Windows; Neo98 had drawn it at once, before (`previous_paint_mark`). One
invalid from before stays under the window's paint, as the window invalidated
alone paints over the others (`s3.invd` of `tools/sibling_paint_fixture.c`). Windows Help's Search page shows both: the
Index list lies over the tab control (which is above it) and is hidden, the
tab control repaints its body, and the page's edit and button below the tab
control stay over it; Neo98 left two rows of the list there
(`tools/test_help_search_page_host.py`, WINDOWS-HELP.md).

