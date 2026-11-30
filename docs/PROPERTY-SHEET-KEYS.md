# The keys of a property sheet

A property sheet takes some keys before the dialog manager does. COMCTL32's
IsDialogMessage of a sheet, which the loop of a modal `PropertySheet` calls
and `PSM_ISDIALOGMESSAGE` answers for a program with a modeless sheet,
looks at a key going down with CTRL held:

| Key | An ordinary sheet | A wizard |
| --- | --- | --- |
| CTRL+TAB, CTRL+PAGE DOWN | the next page, after the last the first | the step of Next |
| CTRL+SHIFT+TAB, CTRL+PAGE UP | the page before, before the first the last | the step of Back |

Everything else goes to `IsDialogMessage`, where TAB alone moves the focus to
the next control of the page. Neo98's sheet does this in the branch of
`DialogMessage` (`src/x86_dialog.cpp`) for a sheet's window.

The two versions of COMCTL32 differ in how they ask whether CTRL is held.
Windows 98's asks `GetKeyState`, the state that goes with the message being
handled, so CTRL+TAB turns the page however fast the keys came. Windows 95's
asks `GetAsyncKeyState`, the state of the moment: CTRL+TAB turns the page
only while CTRL is still down when the sheet reads the TAB, as when a person
holds CTRL; keys sent as one burst (CTRL down, TAB down and up, CTRL up)
before the program reads them move the focus as TAB alone does. That holds
for a program of the time that runs Windows 95's COMCTL32 as well.

`tools/test_sheet_keys_host.py` presses the four keys and TAB alone in a
modal and in a modeless sheet of three pages (`tools/sheet_keys_fixture.c`).

## Enter on a button of a page

ENTER goes to `IsDialogMessage` of the sheet. When the focus is on a push
button, it sends the sheet `WM_COMMAND` with that button's ID and window,
and the sheet hands the command to its page: the button is pressed, as a
click would press it. With the focus elsewhere (a check box, a list), ENTER
goes to the default button `DM_GETDEFID` names, or OK. USER of Windows 98
(`IsDialogMessage`, USER.EXE) presses the focus window itself when it
answers `WM_GETDLGCODE` with `DLGC_DEFPUSHBUTTON`. Measured in Windows 98
SE with `tools/sheet_enter_fixture.c`: Enter on the page's push button
gives the page a `BN_CLICKED`.

Neo98's `DialogMessage` (`src/x86_dialog.cpp`) took the button's ID from
the focus and looked the button up again with `GetDlgItem` of the sheet,
which knows only the sheet's own children; a button of a page is the page's
child, was not found, and ENTER did nothing: "Browse..." of Display
Properties and "Change Windows Password..." of Passwords, among all the
buttons of Control Panel's pages, could not be pressed from the keyboard.
It now presses the focus window itself.

`tools/test_sheet_enter_host.py` runs the fixture and checks that press.

Once the page's push button has the focus, COMCTL32 sends the page
`DM_SETDEFID` with the button's ID, and the page, a dialog that is a control
of another (`WS_CHILD` and `DS_CONTROL`), passes it on to the sheet: sheet
and page answer `DM_GETDEFID` with the page's button (534B0064h), before and
after Enter and with the focus on the check box, and Enter there presses the
page's button again, not OK. USER's Enter sends `WM_COMMAND` with the default
ID whatever the control is, also when no control has that ID (lParam 0) or
the control is hidden; only a disabled one makes it beep instead. Measured in
Windows 98 SE with `tools/dialog_enter_fixture.c`. Neo98's page kept the
default for itself, the sheet answered IDOK and Enter on the check box
pressed OK; and Enter sent nothing for a missing or a hidden control
(`Application::DialogProcedure`, `DialogMessage`). Test:
`tools/test_dialog_enter_host.py`.

## Mnemonics on a page

A mnemonic of a control on a page works from every control of the page:
`IsDialogMessage` of the sheet searches the page, a dialog that is a control
of the sheet (`DS_CONTROL`, `WS_EX_CONTROLPARENT`), as part of the sheet's
own controls, the group of the focus first, and from a combo box's edit
field as from any other control. Measured in Windows 98 SE under QEMU with
`tools/sheet_mnemonic_fixture.c`: a page with an edit, a drop-down list, a
drop-down combo box, two push buttons and a check box, the statics before
the fields with mnemonics of their own; ALT with each mnemonic, ALT with a
letter no control has and two letters alone, with the focus in each
control and with each list dropped down, 63 cases.

- ALT and a push button's letter press it (`BN_CLICKED`) and leave the
  focus where it was, also in a combo box whose list is dropped down: the
  list stays open.
- ALT and the check box's letter give it the focus and check it; a
  static's letter gives the focus to the next tab stop, the edit field of a
  combo box for a drop-down combo box.
- ALT and a letter no control has: `WM_SYSCOMMAND SC_KEYMENU` reaches the
  sheet (the beep of a window without a menu), and the focus stays. ALT and
  the A of the disabled "&Apply" is the same.
- A letter alone in an edit field or a combo box's field is typed; on a
  button or the check box it works as with ALT; on a drop-down list it is
  the list's (it selects by the first letter) and presses nothing.

Display Properties on its page Settings: the button is "A&dvanced...", so
ALT+D opens the adapter's sheet with the focus on the box Colors, and ALT+V
does nothing (Windows 98 SE as Neo98). An earlier note here had ALT+V
beeping in Neo98 as a fault; it was the wrong letter.

Neo98 gave the same answers in 62 of the 63 cases. The one apart was the
combo box: with its list dropped down and the focus in its field, the
mnemonic of its own label closed the list in Windows and not in Neo98
([COMBO-BOX.md](COMBO-BOX.md)). `tools/test_sheet_mnemonic_host.py` runs the
fixture and compares every line.

## The default button when the pages change

When a page becomes the current one and the focus is not on the tab,
COMCTL32 (and the 16-bit COMMCTRL, whose sheet Neo98 makes for 16-bit
programs) looks at the page's first tab stop: the text of an edit is
selected, the control gets the focus (the tab does when it is hidden,
disabled or no tab stop), and then, if it is a push button, the page gets
`DM_SETDEFID` with its ID, otherwise the sheet gets `DM_SETDEFID` with its
own default, IDOK. COMCTL32 asks `PSN_QUERYINITIALFOCUS` before it sets the
focus. A change with the focus on the tab (CTRL+TAB) does none of this; a
click on a tab changes the page before the tab takes the focus, so it does.

A page has no default of its own: a dialog that is a control of another
(`WS_CHILD` and `DS_CONTROL`) passes `DM_SETDEFID` on to that dialog and
answers `DM_GETDEFID` with that dialog's default, so all pages answer the
sheet's, also one that never set any. Measured in Windows 98 SE under QEMU
with `tools/sheet_default_fixture.c` (`tools/test_sheet_default_host.py`).

The Network applet's Configuration page makes Add... its default while it
is made. Neo98's sheet (`src/x86_property_sheet.cpp`, `FocusPage`) only
set the focus when a page became the current one, so the sheet kept Add...
as its default: Enter on the Identification page sent `WM_COMMAND` with
Add...'s ID and no window, nothing was applied and no restart was asked
(`tools/test_network_identification_host.py`). Neo98's page also kept the
default it had set for `DM_GETDEFID` (`Application::DialogDefault`).
