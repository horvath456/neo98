# Who paints a window's frame

On Windows a frame is painted through the window: when its frame has to be
painted (it is shown, a part of it comes into view, it is invalidated with
`RDW_FRAME`, `SWP_FRAMECHANGED` changes it), the window gets `WM_NCPAINT`
in its own thread, with its update region in screen coordinates as `wParam`
(1 when the whole window is to be painted), and `DefWindowProc` paints the
frame within that region. `WM_NCACTIVATE` paints the caption the same way,
and so do `WM_SETTEXT` and `WM_SETICON` in `DefWindowProc`. A window that
paints over its frame after `DefWindowProc` (through `GetWindowDC`, or
`GetDCEx` with `DCX_WINDOW` and the region) keeps what it painted until the
frame has to be painted again, and then draws it again on the next
`WM_NCPAINT`. A window that answers `WM_NCPAINT` and `WM_NCACTIVATE` without
`DefWindowProc` has no frame at all: what was on the screen stays there.

Neo98 composes the screen itself (`Render`, `PaintWindow` in `src/user.cpp`).
Every composition painted every frame (`PaintFrame`) outside any message, and
`WM_NCPAINT` came only from `BeginPaint` for a frame that was owed, always
with 1. A program's own caption was gone with the next composition, and a
window without `DefWindowProc` for its frame had one anyway.

## What Neo98 does

The frame of a window of a program's class (one that gets `WM_PAINT` from its
queue, `Custom` in `src/user.cpp`) is painted by the window's thread, as on
Windows (`ThreadFrame`):

- The composition never paints such a frame; it keeps the pixels that are
  there. A window that moves takes its pixels along (the copy of the
  geometry reconciliation, `SettleGeometry`).
- What comes into view of a window and was not carried along goes into its
  update region: the client part as before, the frame part now as well
  (`ExposeFrame`), and the window is owed `WM_NCPAINT`.
- A change of what the frame shows that `DefWindowProc` did not paint
  itself (its size, style and parts, the menu bar, the scroll bars, the
  caption buttons pressed, the system colours and fonts, the text of a
  caption: `FrameSignature`) owes `WM_NCPAINT` for the whole frame, as
  `SWP_FRAMECHANGED` and `DrawMenuBar` do on Windows. `RDW_FRAME` and
  `RedrawWindow` owe it for the region they name. The text of a window
  without a caption is not part of its frame, and a window without a frame
  is owed none: a `WM_PAINT` that carried only such a frame clipped
  everything, and Explorer's tray clock stopped on it
  ([USER-TIMERS.md](USER-TIMERS.md)).
- `WM_NCPAINT` comes from `BeginPaint`, `UpdateWindow`, `RedrawWindow` with
  `RDW_UPDATENOW`, `GetUpdateRect` and `GetUpdateRgn` with erasing, and
  `SetWindowPos`, as before. Its `wParam` is the window's update region,
  frame and client, in screen coordinates (`TakeFramePaint`), or 1 when that
  region is the whole window; the region is deleted after the message
  (`DropFramePaint`) unless the window gave it to `GetDCEx`, which deletes it
  with its DC.
- `ValidateRect` without a rectangle (and `RedrawWindow` with `RDW_VALIDATE`
  and neither rectangle nor region) takes the client area out of the update
  region while the window is owed a `WM_NCPAINT`, and drops the whole region
  afterwards, also what of it lies beyond a client area that became smaller
  (`tools/test_validate_whole_host.py`). A game that answers `WM_PAINT` with
  that call alone would get the message without end otherwise.
- `DefWindowProc` of `WM_NCPAINT` paints the frame clipped to that region and
  to the visible region (`DefaultFramePaint`); of `WM_NCACTIVATE`, `WM_SETTEXT`
  and `WM_SETICON` the whole frame. The caption of such a window shows active
  by the frame-on bit, which `WM_NCACTIVATE` sets, as on Windows
  (`CaptionActive`); a top-level window that the composition paints shows it
  by being the foreground window, as before.

The port's own controls (edit, list box, combo box, scroll bar, buttons,
labels, the common controls) keep their frames from the composition or from
the port on their thread, and so does a minimized window, which the
composition draws as its caption bar. An edit control without scroll bars
whose window procedure a program put in front of the port's (a subclass, or
a class of the program's own on the EDIT) is the exception: its thread
paints its frame as a program's window does (`SubclassedEdit`,
`ThreadFrame`). Such an edit gets
no `WM_PAINT` from the queue here, so the `WM_NCPAINT` it is owed comes when
its thread looks for messages and finds none, or only paint, in the same
service that runs the colour and owner-draw callbacks of the port's
controls (`ServeControlPaints`), with the region as `wParam` or 1. The
program's procedure hands it on, `DefWindowProc` paints the border, and what
the program draws over it through `GetWindowDC` stays until the frame has to
be painted again, as on Windows: measured in Windows 95 OSR2 and Windows 98
SE with `tools/edit_frame_fixture.c` (an edit framed in red by its subclass
after `WM_NCPAINT`: red after its first paint, after a popup over it went
away and after `RDW_FRAME`; a `WM_NCPAINT` for each of these and none for
new text or the focus), `tools/test_edit_frame_host.py`, 16 checks. Before,
the composition painted that frame over the red one, and the subclass got
one `WM_NCPAINT` only, for `RDW_FRAME`.

`tools/test_own_caption_host.py` (`tools/own_caption_fixture.c`): a window
that fills its caption after `DefWindowProc` keeps it when its client area is
painted again, when a popup covers part of it with and without the
activation, and when the popup goes; its first `WM_NCPAINT` carries 1, the one
after the popup the region the popup uncovered in screen coordinates; before
`DefWindowProc` the uncovered part of the caption still shows the popup; a
window that answers `WM_NCPAINT` and `WM_NCACTIVATE` itself has no frame.
2 of 9 checks with the composition painting every frame, 9 of 9 now.

## The colour of a thin border

`WS_BORDER` is one pixel of `COLOR_WINDOWFRAME`, of a child as of a popup.
When the window has `WS_EX_CLIENTEDGE` as well, that pixel is
`COLOR_3DFACE`, outside the sunken client edge; the preview of the
Appearance page sets both styles in its `WM_NCCREATE` and shows that ring.
With `WS_EX_STATICEDGE` the static edge lies outside the border. Measured in
Windows 98 SE and 95 OSR2 under QEMU, both the same, with a colour of its own
for each system colour a frame could take (`tools/border_colour_fixture.c`,
`tools/test_border_colour_host.py`). Neo98 drew all of them in a fixed grey
and the static edge not at all.

The controls of USER with `WS_BORDER` and `WS_EX_CLIENTEDGE` (an edit, a
list box, a static, a button, a scroll bar) frame themselves the same way,
and a static with `WS_BORDER`, `WS_EX_CLIENTEDGE` or `SS_SUNKEN` as well.
Neo98 drew no frame at all for a static that paints itself from its
`WM_PAINT`: the composition leaves the frame of a control to the control's
own paint, and that paint, through `BeginPaint`, never drew it; it does now,
the first time and whenever the frame is owed, as `BeginPaint`'s
`WM_NCPAINT` would. The edit's outer pixel was already `COLOR_3DFACE`.

The body of a frame is the scheme's: a sizing frame (`WS_THICKFRAME`) is
the window edge, then a ring of `COLOR_ACTIVEBORDER` (`COLOR_INACTIVEBORDER`
while the frame is not active) as wide as the border width of Display
Properties times `SM_CXBORDER`, then, with a caption or a dialog frame, one
pixel of `COLOR_3DFACE`; a dialog frame is the edge and `COLOR_3DFACE`; so
is the square between two scroll bars. `PaintFrame` filled the body with a
fixed c0c0c0 whatever the scheme, without the border colours. All 28 lines
of the fixture as Windows 98 gave them (the scroll bar control's, below
under Scroll bars).

## What it costs

Measured with `NEO98_RENDER_PROFILE=1` over four seconds of a window of 300
by 200 pixels that moves by a pixel every 10 ms across the caption of a
larger window behind it (72 or 73 steps), with and without a caption of
its own, three runs each:

| | frame paints | USER's render time | `WM_NCPAINT` to the window behind |
| --- | --- | --- | --- |
| the composition paints every frame | 144 to 147 | 30 to 55 ms | 2 |
| the window's thread paints its frame | 76 or 77 | 13 to 17 ms | 73 or 74, one per step |

The window behind gets a `WM_NCPAINT` with the strip of its caption that each
step uncovers, as on Windows, and paints just that strip in its thread; the
moving window takes its frame along and is painted no more. What the
composition still does for such a frame is a hash of a few hundred bytes
(`FrameSignature`).

For the subclassed edit, the same kind of measurement: a popup of 120 by 60
pixels moves by a pixel every 10 ms across the edit's frame (400 steps), three
runs each on a machine under heavy load (a load average of 70 on 16 cores),
totals of the whole run of about eight seconds:

| | frame paints (`user_frame`) | USER's render time | `WM_NCPAINT` to the edit |
| --- | --- | --- | --- |
| the composition paints the edit's frame | 214 | 78 to 141 ms | 0 |
| the edit's thread paints its frame | 214 | 68 to 86 ms | 200, one per two steps |

The render time is within the noise of that machine; the frame is painted
as often, now in the edit's thread.

## Controls of the port with a frame of the program's

A list box, a button, a static, a scroll bar control and an edit with a
frame of their own, with or without scroll bars, whose window procedure a
program put in front of the port's, paint their frame in their thread as
the subclassed edit does (`SubclassedControl`), and so does a combo box:
measured in Windows 98 SE and 95 OSR2 with `tools/control_frame_fixture.c`
(each control framed in red by its subclass), Windows sends them
`WM_NCPAINT` for the first paint, a part that comes into view and
`RDW_FRAME`, none for new content or the focus, and the red border stays.
The combo box takes its client edge out of its style and draws it in its
client area, so its own paint covers the red border; it gets the message
anyway, also for a part that comes into view when it has no frame to show
(`ExposeFrame`). `tools/test_control_frame_host.py`, 34 checks.

- `DefWindowProc` of `WM_SETTEXT` redraws the caption of a window with
  `WS_CAPTION` and nothing of one without: a button or static keeps the
  program's border at a change of its text.
- The list box, the combo box and the scroll bar control validate their
  client area alone on `WM_PAINT` (`User::ValidateClient`), as
  `ValidateRect` of Windows does; validating the frame's update with it took
  the `WM_NCPAINT` of `RDW_FRAME` away.
- The owed `WM_NCPAINT` goes out once per paint of the control: a list box
  painted before its first composition, as Task Manager's, owed its whole
  frame again at each new start of the paint and got the message without
  end (`tools/test_taskman_host.py`).

## Scroll bars

USER draws a window's scroll bars at once, in the thread that changes them,
with the window's DC, and the window gets no `WM_NCPAINT` for it: when
`SetScrollInfo`, `SetScrollPos` or `SetScrollRange` redraw a bar, when
`EnableScrollBar` changes its arrows, and while the tracker pushes an arrow
or moves the thumb. A bar set without redrawing keeps its picture until the
frame is painted again. Measured in Windows 98 SE and 95 OSR2, both alike,
with `tools/frame_direct_fixture.c` (a window with a vertical bar that
paints over its caption): the caption stays, the bar has changed before any
message is dispatched, a held arrow is pushed at every `SB_LINEDOWN` and as
before at `SB_ENDSCROLL`, and a dragged thumb moves after the
`SB_THUMBTRACK` that reports its new place. Neo98 counted the bars in the
frame's signature (`FrameSignature`), so every change owed the window a
`WM_NCPAINT` for its whole frame, painted only when its thread next
painted: a held arrow was never seen pushed (`tools/test_frame_track_guest.cpp`)
and the list view of "Open With" kept its pushed arrow and inverted page
after the release (`tools/test_scroll_release_host.py`). The bars are
painted alone now (`PaintScrollBars`, `src/user.cpp`); inside the
composition or under `LockWindowUpdate` the bar is owed as a part of the
frame instead.

A scroll bar control (`SCROLLBAR`) lays its bar into its client area: with
`WS_BORDER` or `WS_EX_CLIENTEDGE` the arrows and the thumb lie inside the
frame (`tools/test_border_colour_host.py`, the last of its lines). It starts
with the range 0 to 0 and the thumb at the start of the track; a paint
before the program set anything gave it the range 0 to 100 of a window's
bars, and `SetScrollPos(50)` moved the thumb to the middle where Windows
keeps it at 0.

When `SetScrollInfo`, `SetScrollPos` or `SetScrollRange` redraw a scroll bar
control, USER of Windows 98 and 95 draws the track and the thumb at once
(DrawThumb, not the arrows) in the control's window DC but at the
coordinates of its client area: with a border they land one border width
up and left, over the top and left rows of the border, and stay so until
the control paints again. It does so also when nothing changed
(`SetScrollPos(50)` at the range of 0 to 0). Measured with
`tools/frame_direct_fixture.c`, `sbctl.set`, `sbctl.range` and
`sbctl.range50`, each row (`tools/test_frame_direct_host.py`). Neo98 drew
the whole bar in place, and `tools/test_control_frame_host.py` listed the
two lines this changes as known; it draws as Windows now
(`PaintControlTrack`, `src/user_scroll_family_draw.inc`).

The checkered track and the inverted page of a held track cannot be measured
under QEMU: its display (Cirrus at 16 bits per pixel) fills a pattern brush
in one colour on the screen, also a checkered brush of the program's own
that fills a DIB section checkered, and `PatBlt` with `DSTINVERT` changes
nothing on the screen (`display.pattern` and `display.invert` of
`tools/frame_direct_fixture.c`). Neo98 keeps both as USER's code draws them.

## Painted without WM_PAINT

Measured in Windows 95 OSR2 and Windows 98 SE with
`tools/frame_direct_fixture.c`, which both answer alike
(`tools/test_frame_direct_host.py`):

- **WM_SYNCPAINT.** When `SetWindowPos` uncovers a window of another thread,
  USER posts it `WM_SYNCPAINT` (88h), once while one waits in its queue, and
  its `DefWindowProc` sends the window `WM_NCPAINT` with the uncovered region
  and `WM_ERASEBKGND`, and does the same for its children; `WM_PAINT` comes
  after (88h, 85h, 14h, 0Fh). A window of the calling thread gets
  `WM_NCPAINT` and `WM_ERASEBKGND` from `SetWindowPos` itself (85h, 14h,
  0Fh). Neo98 left both to the window's next `BeginPaint`: `WM_PAINT` first,
  then the frame and the erase inside it. Now `SettleGeometry` marks the
  windows it uncovers, and the end of `PositionWindows` serves them
  (`SyncPaints`, `src/x86_position.cpp`); `DefWindowProc` of 88h is in
  `src/x86_activation.cpp`. `SPI_SETNONCLIENTMETRICS` gives every window its
  new frame with `SWP_NOREDRAW` and then sends `WM_SYNCPAINT` to every
  visible top-level window, those of the calling thread included
  (`SendSyncPaints`, [FONT-SIZE.md](FONT-SIZE.md)).
  The erase reaches a child only through a parent with `WS_CLIPCHILDREN`
  (measured in Windows 98 SE with `tools/sync_erase_fixture.c`,
  `tools/test_sync_erase_host.py`): under a parent without it, the child is
  erased by its own `BeginPaint`, after the parent's `WM_PAINT`, so what
  the parent paints over it does not stay. Neo98 erased every child at
  once, and a parent that fills its client itself covered them: the
  Contents tree of Windows Help, a child of a tab control without
  `WS_CLIPCHILDREN`, was grey with white boxes behind its items.
  `SyncPaints` and `DefWindowProc` of 88h now descend only through such
  parents (`RedrawImmediate` with 4, not 8).
- **Caption buttons.** A press on a caption button reaches the window as
  `WM_NCLBUTTONDOWN` with the button's hit code (HTCLOSE...), and USER draws
  the button pushed and released at once, in the window's DC: the window
  gets no `WM_NCPAINT`, and what it drew into its caption stays. Neo98 sent
  no `WM_NCLBUTTONDOWN` for a caption button and owed the window a
  `WM_NCPAINT` for its whole frame at each change (three for press, leaving
  and release). The tracking stays the router's (`RouteMouse`); the button
  is painted alone now (`PaintFramePart`, `src/user.cpp`), and the press is
  posted to the window like any other on the frame.
- **The menu bar.** The item the menu selects is drawn at once as well, no
  `WM_NCPAINT` (Neo98: two for a menu opened and closed), `BarHighlight`
  in `src/user_menu_tracking.inc`.

The frame signature (`FrameSignature`) no longer counts the pressed caption
button and the selected item of the menu bar, so neither owes the whole
frame any more.

## A menu bar its owner draws

The items of a menu bar with `MF_OWNERDRAW` are measured with
`WM_MEASUREITEM` and drawn with `WM_DRAWITEM`, sent to the window. Measured
in Windows 98 SE and 95 OSR2 under QEMU with `tools/owner_bar_fixture.c`: a
window with three such items and a subclassed edit field counts what it
hears in a row of steps, once alone and once under the `WH_CBT`,
`WH_CALLWNDPROC` and `WH_GETMESSAGE` hooks of another process
(`tools/owner_bar_hook_fixture.c`), which change nothing; then Notepad,
whose bar that hook DLL turns into owner-drawn items, as a shell that
restyles other programs does:

| step | Windows 98 SE | Windows 95 OSR2 |
| --- | --- | --- |
| creation | 3 `WM_MEASUREITEM` in the `WM_NCCALCSIZE` after `WM_NCCREATE`; 3 draws for `WM_NCACTIVATE`, 3 for `WM_NCPAINT` | the same without the 3 of `WM_NCACTIVATE` |
| idle, another process repainting and retitling a window 20 times a second | nothing | nothing |
| any `WM_NCPAINT`: the whole frame, the caption alone, the bar alone, a popup going from over the bar | all items, whatever the region | the same |
| a popup going from over the client area | a `WM_NCPAINT` with that region, all items | no `WM_NCPAINT`, nothing |
| `WM_NCACTIVATE` | all items, unless the bar was drawn for that state already: Notepad coming to the top gets `WM_NCPAINT` first, which draws them, and then `WM_NCACTIVATE(TRUE)`, which draws none | nothing |
| `HiliteMenuItem` on, off | the item alone, at once | the same |
| `EnableMenuItem` (greyed), `SetWindowText`, a key, a move, a client paint | nothing | nothing |
| `DrawMenuBar`, a resize | `WM_NCCALCSIZE` without `WM_MEASUREITEM`, then `WM_NCPAINT` and all items | the same |
| `SetMenu` with a new menu | its items measured and drawn | the same |

The hooks change none of it.

Neo98 drew such a bar into pixels of its own (`ServeOwnerBars`,
`src/user_menu_owner_bar.inc`) whenever anything on the screen had changed
since the last time, at the next message read of the window's thread, and
the frame copied those pixels. A program in front whose bar is drawn by its
owner, with a clock of another process ticking, heard `WM_DRAWITEM` for
every item on nearly every message it read: Notepad restyled by a hook got
1436 in 20 seconds of a clock ticking 20 times a second (72 a second,
through the hooks of the other process each time). It also measured the
items in the layout `CreateWindow` makes before `WM_NCCREATE`, painted no
item for `HiliteMenuItem`, owed the window a `WM_NCPAINT` when an item was
greyed, and sent no `WM_NCPAINT` for a client area uncovered.

Now:

- A window whose thread paints its frame (`ThreadFrame`) draws its bar in
  that frame paint: `DefWindowProc` of `WM_NCPAINT` sends `WM_DRAWITEM` for
  all items before it paints the frame, and of `WM_NCACTIVATE` when the bar
  was last drawn for the other state (`ServeFrameOwnerBar`); a bar drawn by
  `WM_NCPAINT` counts as active when the window is the active one of its
  queue. An item that `HiliteMenuItem`, the menu's selection or the hot item
  change is drawn alone, at once (`PaintMenuBarItem`, `PaintFramePart`).
- Any other window, whose frame the composition paints, gets its bar drawn
  at the next message read only when what it shows changed: its menu, its
  place, its items and their states, active or not, the colours, the menu
  font (`OwnerBarSignature`).
- A window is not asked for the size of an owner-drawn item before it heard
  `WM_NCCREATE` (`BeginNcCreate`); the item stays unmeasured and the
  `WM_NCCALCSIZE` of its creation measures it.
- The states of the items are no longer part of the frame signature: a
  greyed item shows with the next paint of the bar, which a program asks
  for with `DrawMenuBar`.
- A window of the top level owes `WM_NCPAINT`, with the region, for a part
  of its client area alone that a window going uncovers (`ExposeFrame`), as
  Windows 98 does.

The same 20 seconds now bring Notepad no `WM_DRAWITEM`. The host's
processor time over them does not change beyond the noise of a loaded
machine (before and after, three runs: 4.69 and 4.60, 3.68 and 3.50, 3.82
and 3.91 seconds); the owner's drawing was cheap, the clock's own repaints
dominate. Test:
`tools/test_owner_bar_host.py` (110 checks; the messages an idle loop reads
are the caret's ticks, [USER-TIMERS.md](USER-TIMERS.md), compared give or
take one).

## The region of SetWindowPos, and a resized client area

Measured in Windows 98 SE under QEMU with `tools/frame_region_fixture.c`,
a window of 360 by 240 pixels with a menu bar that writes the `wParam` of
every `WM_NCPAINT` it hears, and four parents with two children each:

- **`SWP_FRAMECHANGED`, `DrawMenuBar`, `SetMenu` and a new size** pass a
  region, not 1: the box of the window before and after the change on the
  screen, cut to the screen, without the new client area (a complex region;
  the client area stays out of it also under another window). 40 pixels
  narrower, the region still reaches the old right edge; with the left edge
  moved in, the old left one. Neo98 passed 1. `InvalidateFrame` now keeps
  that box (`frame_box`, `src/user.cpp`) and `TakeFramePaint` makes the
  region of it, with what the client area owes besides.
- **A window brought to the top by an activation** (`SetForegroundWindow`
  of its own thread or of another) gets 1 for the part another window
  covered; `SetWindowPos(HWND_TOP)` with `SWP_NOACTIVATE` passes the
  uncovered region, as Neo98 did for both. A window that `SetWindowPos`
  brings to the top and activates now owes its whole frame when a part of
  it came into view (`OweWholeFrameUncovered`, after the settle in
  `PositionWindows`).
- **A resized window keeps its client pixels**: without `CS_HREDRAW` and
  `CS_VREDRAW` only what comes into view is invalidated, and the children
  are left alone: a parent 40 pixels narrower paints no client area and
  its children nothing, 40 pixels wider it paints the new strip, and of its
  children only the one the strip uncovers paints. With the left edge
  moved, the client pixels are copied along with the corner of the client
  area. With `CS_HREDRAW` (a change of width) or `CS_VREDRAW` (height) the
  whole client area is invalidated with all children, also under
  `WS_CLIPCHILDREN`. Neo98 invalidated the whole client area of every
  resized window with its children (`Layout` and `MoveWindow` in
  `src/user.cpp`): a subclassed edit field heard `WM_NCPAINT` whenever its
  parent was resized. Now a window of a program's class keeps its pixels
  where its class lets it (`KeepsClientBits`, `src/user_visible.inc`, which
  the settle also copies); the port's own controls are invalidated as
  before.

Not like Windows: a window that goes (hidden or destroyed) passes the
window it uncovers its own whole box as the region, also beyond that window;
Neo98 passes the part within the window ([KNOWN-GAPS.md](KNOWN-GAPS.md)).
Test: `tools/test_frame_region_host.py` (38 checks; the idle part is in
[USER-TIMERS.md](USER-TIMERS.md)).

## WM_PRINT and WM_PRINTCLIENT

A program that wants the picture of a window in a DC of its own sends it
`WM_PRINT`. `DefWindowProc` of Windows 98 SE (USER.EXE, segment 3, 4504h) goes
through these steps:

1. `PRF_CHECKVISIBLE` (1) and a window that is not visible: the answer is 0.
2. `PRF_NONCLIENT` (2): the frame is drawn at the origin of the DC, without a
   `WM_NCPAINT`.
3. Without `PRF_CLIENT` (4) that is all. With it, the window origin moves to the
   client area (only when the frame was drawn), the clip shrinks to it, and the
   window gets `WM_ERASEBKGND` for `PRF_ERASEBKGND` (8) and always
   `WM_PRINTCLIENT` with the flags.
4. `PRF_CHILDREN` (16): every visible child, from the top of the order down,
   gets a `WM_PRINT` with `PRF_NONCLIENT` and `PRF_ERASEBKGND` set and
   `PRF_CHECKVISIBLE` taken out. The clip is the child's window, unless its class
   has `CS_PARENTDC`.
5. `PRF_OWNED` (32): the visible windows this one owns get it with the flags as
   they came.

The answer is 1. The controls of USER draw themselves for `WM_PRINTCLIENT`.

Neo98 answered 0 and drew nothing (`Application::DefaultPrint` in
`src/x86_user.cpp`, `User::PrintFrame` and `User::PrintControl` in
`src/user.cpp`). The playlist of Windows Media Player 9 prints itself into a
picture it shares with the rest of the window, and showed the task bar that was
still in it. Test: `tools/test_print_window_host.py`.

## The visible region and the program's origin

USER gives a DC its visible region in device units: the window's part of the
screen without the windows above it, cut to the update region in a paint. The
viewport, the window origin and the map mode of the program have no part in it.
When the windows above change while a program holds a DC, USER makes the region
anew, and what the program has selected into the DC stays.

Neo98 sent these rectangles through the map mode of the DC
(`Gdi::IntersectClipRegion`). A new DC has none, so this showed only when the
region was made anew: Shanghai II centres its title with the viewport at 10,14,
and with a box standing above the window, the title now and then went over the
top and the left edge of the box and left a strip of the background on the other
sides. A window with `CS_OWNDC` keeps its map mode, and every later `BeginPaint`
got its update region in the wrong place. The region is now set in device units
(`Gdi::IntersectVisibleRegion`), and a region given to `GetDCEx` with
`DCX_EXCLUDERGN` belongs to it instead of to the clip region of the program.
Test: `tools/test_held_dc_origin_host.py`.
