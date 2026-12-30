# The combo box

The combo box of Neo98 is its own implementation of USER's
(`src/x86_combobox.cpp`, `src/win98_combobox.h`): a box with an edit field
or a static field, and a list of the class ComboLBox that drops down. This
page collects what it does the way USER does and how that was found out.

## Enabled and disabled

`EnableWindow` on a combo box sends it `WM_ENABLE`, and the combo box hands
the state on to its edit field and its list. A box made with `WS_DISABLED`
gives the style to both when it creates them. A disabled field takes no
input, and when it paints it asks its parent for the colours of a static
control (`WM_CTLCOLORSTATIC`, from Windows 95 on), so it shows grey; a
field that takes input asks with `WM_CTLCOLOREDIT` and is white. Windows
sends two or three of these messages for one paint, Neo98 one.

Measured with `tools/combo_enable_fixture.c` in Windows 95 OSR2 and
Windows 98 SE. Before, Neo98 left the field enabled: the Name box of the
Sounds applet, which Windows disables while a group of events is selected,
looked like a field to type into.

## Typed text

Text typed into the field selects no item of the list: USER sends
`CBN_EDITCHANGE` and lets the list follow the text (`LB_SETCURSEL` with
-1, the caret and the top of the list at the first item that begins with
the text), and `CB_GETCURSEL` answers `CB_ERR` until an item is chosen
again.

## The list that drops down

The list opens below the box, or above it when it would reach past the
bottom of the screen: its bottom is then the box's top (Windows 98 SE under
QEMU, `tools/control_animation_fixture.c`, `tools/test_control_animation_host.py`).
Neo98 always put it below, where it ran off the screen.

The list of a `CBS_DROPDOWN` or `CBS_DROPDOWNLIST` box is not a popup. USER
makes it a window with `WS_CHILD` whose parent is the desktop (`GetParent`
answers `GetDesktopWindow()`, `GetWindow(GW_OWNER)` answers 0) and
`WS_EX_TOOLWINDOW`; style 44800000h in the high word while it is closed.
When it drops, it becomes topmost (`WS_EX_TOPMOST`, 88h together) and the
first window of the screen, and the frame of the box stays the active
window. Being a child, the list is never activated by a press. The list of
a `CBS_SIMPLE` box is a child of the box itself (54000000h,
`WS_EX_CLIENTEDGE`). `FindWindowA("ComboLBox", NULL)` finds the open list:
`FindWindowA` is `FindWindowExA` from the desktop's first child, children
with `WS_CHILD` included (`User::FindWindow`, `src/user.cpp`).

MFC depends on this. Before it dispatches a press, `AfxCancelModes` closes
the drop-down of the combo box that has the focus unless the window pressed
is the box itself or a window with `WS_CHILD` whose parent is the desktop.
Neo98 had made the list a popup owned by the top-level window: in WordPad
(the size of the font in the format bar) and in Imaging (the zoom) the list
closed when the button went down, nothing was chosen, the press then fell
to the plain list box, which took the focus, and the program lost the
activation to its own hidden list.

Measured with `tools/combo_list_fixture.c` in Windows 98 SE and 95 OSR2:
the style and relations of both lists, the open list, and a press with the
mouse on an item while the fixture runs MFC's test before every message it
dispatches. `WM_MOUSEACTIVATE` sent to the list directly answers 1
(`MA_ACTIVATE`): the list box hands it to `DefWindowProc`, which asks the
parent first, here the desktop, whose answer is 1. Neo98's list box kept the
message from `DefWindowProc` and answered 0; it hands it on now, and
`WM_SETCURSOR` as well (`src/x86_listbox.cpp`). A real press never sends it,
the box holds the capture while its list is open.

The box makes its list through `CreateWindowEx`: a `WH_CBT` hook of the
thread sees `HCBT_CREATEWND` for it between the box's own and the end of the
box's creation, with the class by its atom, the style 54808041h
(`WS_VISIBLE` in the style asked for, not yet in `GetWindowLong`'s
44808041h), `WS_EX_TOOLWINDOW` and the id 1000, for a `CBS_DROPDOWNLIST` box
made by `CreateWindowEx` and for those of a dialog template, in Windows 95
and 98 alike (`tools/cbt_create_fixture.c`). The hook may refuse it, and the
box then fails. Neo98 made the list past the hook; it calls the hook now
with that `CREATESTRUCT` (`src/x86_combobox.cpp`).

The list closes when the box loses the focus, also when the focus goes from
the box's edit field to the box itself: with the list of a `CBS_DROPDOWN`
box dropped down and the focus in its field, the mnemonic of the box's
label (`IsDialogMessage` sets the focus on the box, which hands it back to
its field) closes the list in Windows 98 SE. A `CBS_DROPDOWNLIST` box that
has the focus already keeps its list open, as it does while a mnemonic
presses a button elsewhere. Neo98's box kept the list open whenever the
focus stayed inside the box; it closes now unless the focus goes into the
list. Measured with `tools/sheet_mnemonic_fixture.c`
([PROPERTY-SHEET-KEYS.md](PROPERTY-SHEET-KEYS.md)).

A box that is made higher than its field after its creation (`WM_SIZE`) gives
the rest to its list, as at the creation, and stays as high as the field. The
settings of QuickTime 6.5 make their box 20 pixels high, put the lines in and
give it 300 then; Neo98 kept the first size, and the open list was two pixels
high.

## The field

A `CBS_DROPDOWN` or `CBS_SIMPLE` box makes its field after its list, through
`CreateWindowEx` with the atom of the class `Edit`: a `WH_CBT` hook of the
thread sees style 50000300h asked for (`WS_CHILD`, `WS_VISIBLE`,
`ES_NOHIDESEL` and the internal `ES_COMBOBOX`), 40000300h in
`GetWindowLong`, no extended style, id 1001, and may refuse it; the list of
a `CBS_SIMPLE` box asks for 54008041h with `WS_EX_CLIENTEDGE`. Measured in
Windows 95 OSR2 and 98 SE with `tools/cbt_create_fixture.c`. Neo98 made the
field past the hook (`src/x86_combobox.cpp`).

## Tests

- `tools/test_combo_enable_host.py`: enabled, disabled and enabled again.
- `tools/test_combo_typed_host.py`: the selection after typed text.
- `tools/test_combo_savebits_host.py`: the open list saves what it covers.
- `tools/test_combo_list_host.py`: the list that drops down, and a press on it
  with MFC's test.
- `tools/test_cbt_create_host.py`: what a `WH_CBT` hook sees of the list
  and of the field.
- `tools/test_borland_quicktime_host.py`: a box that is made higher later.
