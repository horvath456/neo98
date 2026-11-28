# Popup menus

A popup menu is drawn by USER in a window of its own, the class `#32768`.
This page says how Windows 98 SE draws it and ends it where a program can
see the difference, as measured in Windows 98 SE and Windows 95 OSR2 under
QEMU with the same programs the tests run; both behave the same here.

## The frame

The frame of a popup is three pixels on every side: a raised edge of two
(`COLOR_3DLIGHT` and `COLOR_3DHILIGHT` at the top and the left,
`COLOR_3DSHADOW` and `COLOR_3DDKSHADOW` at the bottom and the right) and one
pixel of `COLOR_3DFACE` inside it. The items begin three pixels in, the
client area of the window begins there too, and the window is six pixels
wider and higher than its items. Neo98 drew a frame of two pixels, so every
popup was two pixels smaller than on Windows and its items one pixel nearer
the edge.

## Owner-drawn items

USER puts `COLOR_MENUTEXT` and `COLOR_MENU` into the DC before
`WM_DRAWITEM` of an item of a popup, whatever the item's state: a selected
item and a greyed one get the same colours, and the owner, which sees the
state in `itemState`, sets its own. Owners such as the shell's file menus
set colours only for the selected item and paint the others in what they
find. Neo98 put the highlight colours into the DC of a selected item and
the grey text into that of a greyed one.

An owner-drawn item that opens a submenu gets the submenu's arrow after
`WM_DRAWITEM`, drawn by USER over what the owner drew: seven rows and four
columns, its first column ten pixels from the item's right edge, its top
row `(height - 9) / 2` below the item's top; white when the item is
selected and black otherwise, for a greyed owner-drawn item too. The arrow
of a text item sits at the same place; Neo98 drew it one pixel to the left
and one lower, and drew none after an owner-drawn item.

## What ends a menu

`WM_CANCELMODE` ends the open menu when it reaches the menu's owner, sent
from the thread of the menu, from another thread or from another process,
or posted. Sent to another top-level window of the same thread, to a child
of the owner or to the menu window itself it does nothing to the menu, and
neither does a change of the display mode: the menu stays open in the new
mode. Neo98 does the same in every one of these cases.

## Tests

| Test | What it holds |
| --- | --- |
| `tools/test_menu_owner_arrow_host.py` | the frame and its colours, the arrow of an owner-drawn submenu item unselected, selected and greyed, the arrow of a text item, the colours of the owner's DC, `WM_CANCELMODE` to the owner and the screen after it |
