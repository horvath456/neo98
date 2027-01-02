# Child windows: minimized ones, whose turn it is, and the bars that scroll them

Measured with `tools/minimized_child_fixture.c` in Windows 98 SE under QEMU
(`tools/minimized_child_windows98.txt`, `tools/test_minimized_child_host.py`).
The windows inside a program's window, MDI children and others, are in
`src/x86_mdi.cpp`, their bar in `src/user.cpp`.

## The bar of a minimized child

- A minimized child window is a caption of `SM_CXMINIMIZED` by
  `SM_CYMINIMIZED` (160 by 24) with its icon and the buttons Restore, Maximize
  and Close. It has no client area, and its own children are not shown. A
  minimized window of the top level is on the taskbar only.
- It goes to the first free place in the rows from the bottom left of the
  parent, where no other bar covers a part of it. It looks for a place every
  time it is minimized. Only a place a person dragged it to, or one from
  `SetWindowPlacement`, is kept.
- `ArrangeIconicWindows` and `WM_MDIICONARRANGE` keep the order of the bars: by
  the row each is nearest to, counted from the bottom, and in a row from the
  left. Kept places are forgotten.
- A child window has an icon in its caption like any other window: its own, that
  of its class or the Windows logo. Only the frame of a dialog box
  (`WS_EX_DLGMODALFRAME`) leaves the logo out, and a tool window has none
  (`tools/child_icon_fixture.c`, `tools/test_child_icon_host.py`).
- A click on the bar that is no drag opens the system menu
  (`SC_KEYMENU` with the minus). A second press within the double-click time
  takes the default item, Restore. So does a double click on the icon, which
  closes any other window.

## The active child

- A press of the left button on an MDI child, or on a window in it, makes it
  the active child before `WM_MOUSEACTIVATE` is sent: `SetWindowPos` with
  `HWND_TOP`, and the `WM_CHILDACTIVATE` of that activates it. Other buttons
  do not, and a child window outside an MDI client stays where it is.
- A new active child gets the focus while the frame is the active window, also
  when the MDI client had the focus itself. A minimized one leaves it there.
- Ctrl+F6, `WM_MDINEXT` and the child that follows one that closes go by the
  order from the top to the bottom, past hidden and disabled ones. The child
  that was active goes to the bottom; the way back takes the one at the bottom
  and leaves it at the top.
- `WM_MDIACTIVATE` for the child that is active already does nothing.

## The scroll bars of the client

Measured with `tools/mdi_scroll_fixture.c` (`tools/mdi_scroll_windows98.txt`,
`tools/test_mdi_scroll_host.py`).

- An MDI client created with `WS_HSCROLL` or `WS_VSCROLL`, either one is
  enough, loses both styles when it is created and shows both bars by need.
  Without these styles it never has one.
- It shows the bar of a direction in which a visible child reaches past its
  area, by one point or more. A bar takes room from the other direction, which
  may need its bar then. With a maximized child there is none.
- A move or a new size of a child or of the client posts
  `WM_MDICALCCHILDSCROLL` (3Fh) to the client, one at a time; the bars change
  when it is handled. Hiding or showing a child posts none.
- The range counts in steps of eight points, from the left edge of the first
  child (or 0) to the right edge of the last one (or the page less one). The
  page is the area. After a measurement the position is 0.
- A line is 24 points, a page the area less eight, the thumb counts when it is
  let go. The children move with `ScrollWindow`; the range is measured anew at
  `SB_ENDSCROLL`, so a bar that is no longer needed goes then.
- Minimized children stand in the area without the bars, and may be under one.
- `WM_MDITILE` and `WM_MDICASCADE` hide the bars first. `WM_MDIICONARRANGE`
  measures without the minimized children (`wParam` 1), arranges them and
  measures again.

Right after a change of the bars Windows 98 often has the page of the area
before it, until the next scrolling. Neo98 has that of the area now.

## Tiles and cascades

`TileWindows` and `WM_MDITILE` begin with the window on top, in the left upper
corner, and go down the columns. `CascadeWindows` and `WM_MDICASCADE` begin
with the one at the bottom, so that the one on top lies in front.

## The system menu

- Only an MDI child has the menu with Ctrl+F4 and Next. Any other child
  window has the menu of a window of the top level.
- The menu opens below the icon, or below all of a minimized window. Without
  the room for that at the bottom of the screen it opens above it, and the
  menus of a menu bar do the same. Neo98 once laid it over the caption there:
  the release of the button chose the item under the pointer, and a click on
  the icon of a window at the bottom of the screen closed it.
- At the right edge of the screen these menus move to the left as far as they
  have to. A menu of `TrackPopupMenu` opens to the left of its point instead.

What stays different: when a press closes such a menu, its release still
reaches the window as `WM_NCLBUTTONUP`.
