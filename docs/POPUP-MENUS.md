# Popup menus and the menu bar

A popup menu is drawn by USER in a window of its own, the class `#32768`;
the menu bar in the frame of its window. This page says how Windows 98 SE
draws them and ends a menu where a program can see the difference, as
measured in Windows 98 SE and Windows 95 OSR2 under QEMU with the same
programs the tests run; both behave the same unless the page says otherwise.

## The frame

The frame of a popup is three pixels on every side: a raised edge of two
(`COLOR_3DLIGHT` and `COLOR_3DHILIGHT` at the top and the left,
`COLOR_3DSHADOW` and `COLOR_3DDKSHADOW` at the bottom and the right) and one
pixel of `COLOR_3DFACE` inside it. The items begin three pixels in, the
client area of the window begins there too, and the window is six pixels
wider and higher than its items. Neo98 drew a frame of two pixels, so every
popup was two pixels smaller than on Windows and its items one pixel nearer
the edge.

The frame is the window's non-client area. The window carries `WS_BORDER`
and `WS_CLIPSIBLINGS` and the extended styles `WS_EX_DLGMODALFRAME`,
`WS_EX_TOPMOST`, `WS_EX_TOOLWINDOW` and `WS_EX_WINDOWEDGE`; `GetClientRect`
gives the window less three pixels on each side, `ClientToScreen` and the
origin of `GetDC` its corner plus (3,3), and `WM_NCHITTEST` on the frame
answers `HTBORDER`. Neo98 made the window `WS_POPUP` alone, its client area
the whole window and every point `HTCLIENT`; it gives it Windows' styles
now. The frame is painted with the menu's own picture and slides in with it
(`MenuWindow` in `src/user.cpp`): neither `WM_NCPAINT` nor the composition
paints it. With a frame of its own the window of class `#32768`, whose
procedure is the port's, counted as a window whose thread paints its frame;
its first `WM_NCPAINT` put the whole frame of three pixels on the screen
before the slide began, so the first picture showed the menu's full extent
(`tools/test_animation_host.py`, 9 of 10 with the styles alone). Any
inset did it because only a window with a frame has one to paint.
`GetMenuItemRect` without a window fails for a popup in Windows as in Neo98.

The label of an item stands where it stands on the bar (below): one row
below the item's top for MS Sans Serif 8 in an item of 17 rows, where Neo98
had two. Its text begins at the column of the check marks and bitmaps or,
in a menu without one, at the check mark's width rounded by the border
(USER's `Scale`: 21 pixels at 96 dots per inch); Neo98 began it at a fixed
20. The text after a tab begins at the column's origin plus the menu font's
average width: 9 empty pixels after "Find Next" in Notepad's Search menu. Windows 95 OSR2 places the frame, the client area and the labels the
same way.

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

## The menu bar

The label of a bar item begins the menu font's average character width
into the item (6 pixels for MS Sans Serif 8 at 96 dots per inch; that is
where the underline of its mnemonic starts, the letter itself one further).
Its top is the font's external leading below the item's top, plus half of
what is left of the item after that leading, one border row
(`SM_CYBORDER`) and the font's height, never less than nothing; the same
rule places the labels of a popup. For a font without external leading, as
MS Sans Serif, that is (height - 1 - cell) / 2; Arial of 24 pixels, whose
external leading is 1, stands one row lower. Neo98 first drew the label two
pixels further right and always two rows down, then took the formula
without the external leading, one row too high for Arial in the preview of
the Appearance page; the text metrics of that font were Windows' all along
([FONT-SIZE.md](FONT-SIZE.md), TrueType sizes).

A selected bar item, the one whose menu is open (by the mouse, by Alt and
a letter, or by Alt alone, which selects the first item) or one hilited
with `HiliteMenuItem`, keeps the menu's colours in Windows 98 and gets a
sunken border of one pixel: `COLOR_3DSHADOW` on its top row and left
column, `COLOR_3DHILIGHT` on its bottom row and right column; its label
moves one pixel right and down. While no menu is open, the item under a
resting pointer is raised (the colours the other way round), in an
inactive window as in the active one, and is flat again once the pointer
has left it; that is hot tracking, bit 7 of the preferences mask
(`SPI_SETHOTTRACKING`). The system bitmaps of an MDI bar carry no border.
Neo98 drew a selected item in the highlight colours and had no hot item.
Windows 95 does draw the selected item in the highlight colours, without a
border and without moving its label, and has no hot item.

The decision is that of USER's routine (`Win98MenuDraw::ItemColors` and
`ItemEdge`): bit 0 of the menu record's flags marks a popup, whose selected
item takes the highlight colours; Neo98 had read that bit as "a bar" and
so drew the bar like a popup. The hot item carries bit 8 of its state,
which `GetMenuState` shows as Windows does, and `WM_DRAWITEM` of an
owner-drawn bar item reports it as `ODS_HOTLIGHT`; `DefWindowProc` sets it
for `WM_NCMOUSEMOVE` on `HTMENU`, the pointer leaving the bar or a menu
opening clears it.

`DrawMenuBarTemp`, with which the Appearance page draws the bar of its
preview, lays the menu out for the caller's rectangle with the caller's
font: USER puts the font and its metrics in the place of the menu font for
that layout, so an item is as wide as its label in that font and twice
the font's average width; it is as high as the rectangle less one row, but
not lower than `SM_CYEDGE` and the font's height with its external leading.
The items' strip is filled with `COLOR_MENU`, the last row of the
rectangle is left as it was, the items are drawn as the bar draws them,
and the answer is the height of the rectangle. Neo98 laid the menu out
with its own menu font, so the labels of a larger font ran into each
other, filled the whole rectangle, and answered the menu's height before
the call. In Windows 98 the layout stays in the menu afterwards, so the bar
of a window whose menu was drawn this way is laid out wrongly until it is
measured again; Neo98 keeps a window's bar as it was.

USER marks the menu of a bar before it draws it when the window's frame is
not active (or its queue is not the active one), and then draws every text
item of that bar greyed, with `DrawState`'s style 100h: the label once in
`COLOR_3DSHADOW`, without the white copy one pixel down and right that
`DSS_DISABLED` adds (`DrawState` tests 100h first); in a scheme whose menu
colour is not the face colour, in `COLOR_GRAYTEXT`. So the whole bar of an
inactive window is grey in Windows 98, its greyed items one grey; the hot
item is raised there as well, and a greyed item under the pointer is raised
in the active window too. Neo98 drew the bar of an inactive window as the
active one and its greyed items etched. Windows 95 draws the bar of an
inactive window as the active one.


## Tests

| Test | What it holds |
| --- | --- |
| `tools/test_menu_bar_look_host.py` | a bar item plain, hilited, open from the keyboard and by a click, hot under the pointer in an active and an inactive window, a greyed item under the pointer, after the pointer left, in the mode of Alt alone; `DrawMenuBarTemp` with the menu font and with Arial of 24 pixels: every border, the place and the colours of every label, the strip and the answer as Windows 98 SE gave them (`tools/menu_bar_look_fixture.c`) |
| `tools/test_popup_client_host.py` | the window of a popup and of a menu opened from a bar: its styles, client area, `ClientToScreen`, the origin of its DC, the hit codes of frame and middle, the rows and the first column of the labels (`tools/popup_client_fixture.c`) |
| `tools/test_menu_owner_arrow_host.py` | the frame and its colours, the arrow of an owner-drawn submenu item unselected, selected and greyed, the arrow of a text item, the colours of the owner's DC, `WM_CANCELMODE` to the owner and the screen after it |
