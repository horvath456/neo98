# Controls

Small rules of USER's controls that programs see, one section each.

## A combo box without the focus

The edit field of a combo box (`CBS_DROPDOWN`, `CBS_SIMPLE`) is made with
`ES_NOHIDESEL`, so the edit itself keeps drawing its selection when it loses
the focus. The combo box takes the selection away: when its edit reports
`EN_KILLFOCUS`, USER's kill-focus helper of the combo sets the selection to
0,0 (`EM_SETSEL`), closes the list unless the focus stayed in the combo, and
sends `CBN_KILLFOCUS`. When the focus comes back, `EN_SETFOCUS` selects the
whole text again. Neo98 sent only `CBN_KILLFOCUS`, and the text the focus had
selected stayed highlighted in every combo box a dialog's focus had passed
through (`src/x86_combobox.cpp`). `tools/test_combo_selection_host.py`.

## Buttons of several lines

A button with `BS_MULTILINE` breaks its caption into lines. USER measures the
caption with DrawText (`DT_CALCRECT`, `DT_WORDBREAK`, `DT_EDITCONTROL`) in
the button's content rectangle (for a check box or radio button the client
less the check cell and its gap, for a push button the client less its edge)
less `SM_CXEDGE` at both sides and `SM_CYBORDER` above and below. The block
it answers, as wide as its widest line (a line broken at a space counts the
space) and as high as its lines, is placed as a single line would be:
`BS_LEFT`, `BS_RIGHT` and `BS_CENTER` across, `BS_TOP`, `BS_BOTTOM` and the
centre down, with the height plus one. DrawState gets it as a complex picture
whose callback draws the text again with `DT_WORDBREAK` and `DT_EDITCONTROL`
in a rectangle of the block's size, the accelerator underlined. The focus
rectangle frames the block as it frames a single line, and the check cell
keeps its own place: centred in the button, or in the first or last line of
5/4 of the text height with `BS_TOP` and `BS_BOTTOM`. A caption with more
lines than the button has room for overhangs it at both ends and is cut.

The two versions differ in one byte of the callback: Windows 98 reads the
button's horizontal alignment and draws each line of a right-aligned block
at its right and of a centred block (a push button, `BS_CENTER`) centred,
without the space at the break; Windows 95 reads the empty byte beside it and
draws every line from the left of the block. The vertical bits the callback
looks for are never there in either version, so the lines start at the top
of the block. Neo98 follows Windows 98; `User::SetMultilineButtonLinesLeft`
gives the rule of Windows 95.

A caption without `BS_MULTILINE` stays on one line, however wide, and the
button's edge cuts it. Neo98 drew every caption that way, so Passwords >
User Profiles of Windows 95, whose radio buttons and check boxes have
`BS_TOP` and `BS_MULTILINE`, showed each on one cut line
(`src/user.cpp`, `ButtonCaption`, `DrawMultiline`).

`tools/button_multiline_fixture.c` shows ten such buttons (Passwords' own
three among them) and writes the rows of ink of each, which
`tools/test_button_multiline_host.py` compares row by row with the same
program measured in Windows 98 SE; in Windows 95 OSR2 only the lines of the
right-aligned and centred blocks differ, as above. With
`CheckBoxesFollowFontSize` at 144 dots per inch ([FONT-SIZE.md](FONT-SIZE.md))
the cell is 20 pixels and the block moves with it.

## The children of a message box

USER builds a message box as a dialog template and runs it like any dialog.
After the buttons the template has a STATIC with `SS_ICON` for the icon,
id 10, style `50020003h`, at 7,7 dialog units and of no size (the control
takes the size of its icon), whose name is the icon's resource id (FFh and
the word 7F01h to 7F04h: the hand, the question, the exclamation, the
asterisk; `MB_USERICON` gets 7F03h and the program's icon afterwards), and a
STATIC for the text, id FFFFh, style `50022080h` (`SS_LEFT`, `SS_NOPREFIX`,
`SS_EDITCONTROL`) whatever `MB_RIGHT` says, at the rectangle the box
measured for the text. The icon's control answers `GetWindowText` with those
three bytes, the text's with the whole text. A box without an icon has no
icon control, one with a null text no text control.

Whoever asks for the box, USER hands the dialog manager its own instance
(USER.EXE segment 2, 0F3Fh), a module for Windows 4.0. The box and its
controls are therefore those of a 4.0 program, grey throughout, also when the
caller is a program for Windows 3.1, whose own dialogs are white. Neo98
passed the program's instance on: the box itself was grey, but the icon and
the text of a 3.1 program stood in white fields on it. Now the box has USER's
instance (`Application::UserInstance`); only the icon of `MB_USERICON` still
comes from the caller. `tools/test_old_program_box_host.py` counts the white
pixels in the boxes of a 16-bit and a 32-bit program for Windows 3.1.

The template holds dialog units. USER turns the pixels of its layout into
them with MulDiv (and gives the left-aligned text one unit more each way),
the dialog manager turns them back, so every place and size is rounded on
the way. The header gets the box's client area, at its place inside the
frame and caption; the dialog manager of Windows 95 and 98 takes that place
for the window's own corner, so a box stands a frame to the right and a
frame and a caption lower than USER centred it. `MB_SETFOREGROUND` adds
`DS_SETFOREGROUND`. The controls draw the icon and the text; the box paints
only its face. A STATIC draws with `DT_EDITCONTROL` when it has
`SS_EDITCONTROL` (but not with `SS_LEFTNOWORDWRAP`), so the text breaks its
lines as the box measured them.

Neo98 made the buttons only and painted icon and text into the box itself:
`EnumChildWindows` found no STATIC, `GetDlgItemText(box, 0xFFFF)` nothing,
and a `WH_CBT` hook saw no control for the text (`src/x86_message_box.cpp`).
The hook gets the classes as atoms, as from any template, and the box's
style without the `WS_CLIPSIBLINGS` USER adds after it
([WINDOW-CREATION.md](WINDOW-CREATION.md)). The box's one `MB_OK` button
becomes `IDCANCEL`, its default id stays `IDOK`, and the button shows the
default frame only while the box is active.

A dialog's modal loop, the message box's among them, dispatches what it
takes from the queue: a `WM_TIMER` with a procedure (SetTimer's `TIMERPROC`)
calls the procedure, also for the timer of a thread, which has no window.
Neo98's loop sent every message to its window, and such a timer did not run
while a dialog was open (`src/x86_dialog.cpp`, `RunModal`).

`tools/message_box_children_fixture.c` opens five boxes and records what its
CBT hook and, from such a timer, `EnumChildWindows`, `GetDlgItem` and
`GetDlgItemText` find; `tools/test_message_box_children_host.py` compares
every line with the same program in Windows 98 SE (Windows 95 OSR2 answers
the same).

## The formatting rectangle of an edit

The formatting rectangle is the part of an edit control its text goes in
(`EM_GETRECT`, `EM_SETRECT`, `EM_SETRECTNP`). Measured in Windows 95 OSR2
and Windows 98 SE, which answer alike, at 96 and 144 dots per inch with
`tools/edit_rect_fixture.c`:

- **WS_BORDER.** An edit with `WS_BORDER` and without `WS_EX_CLIENTEDGE`
  takes the bit out of its style when it is made (`GetWindowLong` shows
  none) and draws the border itself, one pixel of `COLOR_WINDOWFRAME` at the
  edge of its client area, which is the whole window. With
  `WS_EX_CLIENTEDGE` the bit stays and `DefWindowProc` draws it outside the
  edge.
- **The rectangle.** The client area inset by 2 for that border, by 1 for
  `WS_EX_CLIENTEDGE`, and by the margins at the sides; it starts at the
  inset when the client area holds a line and both insets, otherwise at the
  top. A single-line edit's is one line high, or what the client area has.
  A multi-line edit cuts it to whole lines; while its client area holds less
  than a line it keeps the rectangle it had, none at first (`EM_GETRECT`
  answers 0,0,0,0 and no text shows).
- **EM_SETRECT, EM_SETRECTNP.** A multi-line edit insets the rectangle it is
  given by the border the same way, cuts it to whole lines, changes nothing
  for one lower than a line, and answers 1; without a rectangle it takes the
  client area's again. The margins are not added to a rectangle given this
  way, but `EM_SETMARGINS` moves the sides of the rectangle by the change of
  the margins. A single-line edit keeps its rectangle and answers 0.

Neo98 gave `WS_BORDER` a pixel of frame on each side, so the rectangle was
two pixels narrower than Windows' and the text a pixel to the right; it gave
a multi-line edit lower than a line a rectangle of one line, took
`EM_SETRECT`'s rectangle as it came, answered 0 and ignored `EM_SETRECT`
without a rectangle (`src/user.cpp`, `EditFormat`, `SetEditFormat`,
`EditTakeBorder`).

`tools/test_edit_rect_host.py` compares all 104 lines of the fixture with
Windows', at 96 and at 144 dots per inch. One thing is left out: the outer
pixel of an edit with both `WS_BORDER` and `WS_EX_CLIENTEDGE`, which
`DefWindowProc` paints c0c0c0h in Windows and Neo98 808080h.

## Soft line breaks in the text of an edit

`EM_FMTLINES` (C8h; `WM_USER+24` from a 16-bit program) puts the line
breaks a multi-line edit makes when it wraps into its text, or takes them
out. The Notepad of Windows 98 sends `EM_FMTLINES(TRUE)` to its edit in
`WM_CREATE` when it starts with Word Wrap stored. Measured in Windows 95
OSR2 and Windows 98 SE, which answer alike, with
`tools/fmtlines_fixture.c`:

- **TRUE** puts CR CR LF into the text at each soft break as the edit has
  laid the text out then, and answers 1. They are characters of the text:
  `GetWindowTextLength` and `GetWindowText` count and give them, and the
  next line starts behind them (`EM_LINEINDEX`). A hard break stays CR LF.
- **No lasting mode.** Text typed or set afterwards gets no CR CR LF, and
  neither does the text of an edit that got `EM_FMTLINES(TRUE)` while it was
  empty. An edit made wider keeps the breaks it has, and still ends a line
  at each.
- **FALSE** takes every CR CR LF out of the text, also one the program put
  into it with `WM_SETTEXT`, and answers 0.
- **The selection** keeps its numbers both ways, also where the text moved
  under it: `EM_GETSEL` answers after `EM_FMTLINES` what it answered before,
  so a caret behind a break stands three characters further on, or back.
- **A single-line edit** answers 0 and keeps its text.

The same measurement showed how an edit wraps a line at a space: a space
stays at the end of its line even where it passes the edge, and the word
after it goes to the next line ("alpha beta gamma delta " in the System
font is one line of the fixture's edit, 160 pixels wide with `WS_BORDER`,
whose rectangle is 156 wide).

Neo98 failed the program on `EM_FMTLINES(TRUE)`: Notepad started with Word
Wrap stored stopped in `WM_CREATE` behind the box of the fault, and so did a
16-bit program. It now keeps a soft break as CR LF in its own text, where a
hard break is a lone LF that goes out as CR LF, so the program sees
CR CR LF (`src/text_edit.cpp`, `TextEdit::FormatLines`; `src/user.cpp`,
`SetEditFormatLines`; `src/x86_app.cpp`, which puts the selection back at
its numbers). A single-line edit answers 0 to `EM_LINEINDEX` for any line,
as in Windows. `EM_GETSEL` and `EM_SETSEL` counted the CR of each line break
only in the first 4095 characters of the text; they count it in the whole
text now.

`tools/test_fmtlines_host.py` compares all lines of the fixture with
Windows', and runs `tools/fmtlines_win16_fixture.asm`, which sends
`WM_USER+24` from a 16-bit program: Windows 95 and 98 have one edit control
for both kinds of program, so its records are those of the 32-bit lines.
`tools/test_notepad_wrap_host.py` starts Notepad twice with Word Wrap stored
and switches Word Wrap through its menu (`tools/notepad_wrap_fixture.c`,
measured in both Windows). The Notepad of Windows 98 reads Word Wrap from
the registry (`fWrap` under `HKEY_CURRENT_USER\Software\Microsoft\Notepad`);
the Notepad of Windows 95 does not, and starts without it.

## The entries of a directory listing

`LB_DIR` (and `CB_DIR`, `DlgDirList`) puts each file and directory into the
list through USER's insertion with the flag of `LB_ADDSTRINGLOWER`: the
entries show in lower case, "readme.txt" and "[windows]"; the drives,
"[-c-]", come at the end. A sorted list box compares an entry in brackets
as greater than one without, whatever the letters say, so the files come
first, then the directories and drives. `LB_ADDFILE` adds one file the
same way: USER looks the name up as DOS does (files of any attribute, no
directory) and answers `LB_ERR` when there is none. The four messages
`LB_INSERTSTRINGUPPER`, `LB_INSERTSTRINGLOWER`, `LB_ADDSTRINGUPPER` and
`LB_ADDSTRINGLOWER` (1AAh to 1ADh) are the insertion with the case flag for
a window of a 4.0 module. Neo98 listed the names as the drive spells them,
sorted brackets among the letters, and ended the list box on `LB_ADDFILE`
("unsupported listbox message") (`src/x86_listbox.cpp`,
`src/x86_dlgdir.cpp`). Measured in Windows 95 OSR2 and Windows 98 SE with
`tools/cross_process_lists_fixture.c`.

## A list box of a count only

`LB_SETCOUNT` gives a list box its number of items without adding them one
by one; a list of many thousand rows that its owner draws from its own data
(`LBS_NODATA`) is made that way. Measured in Windows 98 SE with
`tools/hook_types_fixture.c` (`tools/test_hook_types_host.py`):

- `LB_SETCOUNT` answers `LB_OKAY` for any list its owner draws without
  strings, with `LBS_NODATA` or not, sorted, of fixed or of variable height
  (which measures each new item) and of several selections; a list with
  strings (`LBS_HASSTRINGS`, or not drawn by its owner, also with
  `LBS_NODATA`) answers `LB_ERR`.
- The new items have the item data 0. Windows 98 keeps the items of an
  `LBS_NODATA` list as those of any list its owner draws: `LB_ADDSTRING`,
  `LB_INSERTSTRING` and `LB_DELETESTRING` work and change the count,
  `LB_SETITEMDATA` keeps a value, `LB_GETTEXT` copies the four bytes of the
  item data, `LB_FINDSTRING` compares the item data.
- `LB_RESETCONTENT` answers `TRUE`.

Neo98 stopped the run at the creation of an `LBS_NODATA` list ("LBS_NODATA
storage is not implemented") and at any `LB_SETCOUNT`, and answered 0 for
`LB_RESETCONTENT` (`src/x86_listbox.cpp`).

## How much a list box holds

Measured in Windows 98 SE with `tools/listbox_limits_win16_fixture.asm` and
`tools/listbox_limits_fixture.c` (`tools/test_listbox_limits_host.py`):

- A list box holds 32736 items, in a 16-bit and in a 32-bit program alike,
  with strings or of a count only. `LB_ADDSTRING` and `LB_INSERTSTRING` past
  that answer `LB_ERR` (not `LB_ERRSPACE`); a deleted item makes room for
  one again.
- `LB_SETCOUNT` up to 32767 answers `LB_OKAY` and keeps as many items as
  the list holds (32767 makes 32736); more answers `LB_ERR` and leaves the
  list as it was.
- `LB_INITSTORAGE` of an empty list answers the number of items asked for
  (100 for 100); more than the list holds (40000) answers `LB_ERRSPACE`.
- A process makes as many list boxes as it asks for: 300 took an item each.
- A string pointer to memory that is not there (3039h): `LB_ADDSTRING` and
  `LB_INSERTSTRING` add an empty item, in a sorted list at its place among
  the others; `LB_FINDSTRING` with it answers `LB_ERR`, also when the list
  has empty items. A null pointer adds an empty item too.

Neo98 kept 1024 items in arrays of that size and answered `LB_ERRSPACE` for
one more, had room for 64 list boxes per process (the 65th answered
nothing), and ended the program on a pointer it could not read ("Guest read
violates page protection"). The items and the table of list boxes now grow
as the list does (`src/x86_listbox.cpp`).

## An owner-drawn list's item height, and the bar of WS_HSCROLL

Measured in Windows 98 SE with `tools/program_walk_fixture.c`
(`tools/test_program_walk_host.py`), in a dialog of MS Sans Serif 8:

- A list box drawn by its owner with items of one height
  (`LBS_OWNERDRAWFIXED`) offers the height of the System font, 16 pixels,
  in `WM_MEASUREITEM`, and keeps it when the owner leaves the message alone,
  also after `WM_SETFONT` (`LB_GETITEMHEIGHT` 16). Disk Cleanup does so:
  its rows of check box, icon and name are 16 pixels high. Neo98 offered 13
  and drew the rows over each other's icons.
- A list box with `WS_HSCROLL` and no horizontal extent has no horizontal
  bar after its creation, also after `LB_ADDSTRING` (the style bit is
  cleared, the client area is the bar's height higher); with
  `LBS_DISABLENOSCROLL` the bar stays, disabled. Neo98 showed the bar under
  every such list (Disk Cleanup's).
- The same list made with `CreateWindow` in a window of the program offers
  16 as well.

`GetScrollInfo` of the hidden bar answers the range 0 to 0 and the page 1
in Windows, 0 to 100 and 0 in Neo98 (the bar's records go and come back
with their defaults, `Win98Scroll::Set`); nothing seen depends on it.

## A list box under the wheel

USER's list box takes `WM_MOUSEWHEEL` itself. It adds the delta to what is
left of the last one and scrolls only whole notches: a list of one column
by the lines of a notch (`SPI_GETWHEELSCROLLLINES`), but by no more than the
rows it shows less one, each notch from the top it has; it then sets that
top in one step, as `SB_THUMBPOSITION` does, and ends with `SB_ENDSCROLL`,
without a message and without the smooth scrolling of a line (USER.EXE of
Windows 98 SE). Neo98 keeps its own thirds of a notch, one line each, for
the steps of a trackpad (`User::RouteWheel`).

Neo98 scrolled a list of one column line by line, each line drawn on its
own and, with "Animate windows, menus and lists", smoothly in 200 ms: File
Manager's tree, which File Manager draws itself, took seconds for a few
notches and went on scrolling after the wheel had stopped, and
`tools/test_wheel_host.py` read it there (13, 5, 2, 6, 1 where the steps had
asked for 0, 1, 3, 6, 0). The list now jumps to its new top
(`Application::ListBoxMessage`).

## BM_CLICK

A button that gets `BM_CLICK` sends itself `WM_LBUTTONDOWN` and
`WM_LBUTTONUP` at 0,0 through its own procedure, so a subclass sees both:
the press takes the focus (`WM_SETFOCUS`) and the capture and draws the button
pushed (`BM_SETSTATE`, the parent's `WM_CTLCOLORSTATIC` or `WM_CTLCOLORBTN`),
the release draws it released, changes an automatic check box, three-state
box or radio button (`BM_SETCHECK`, drawn at once, without a `BM_GETCHECK`
first), lets the capture go (`WM_CAPTURECHANGED`) and tells the parent
`BN_CLICKED`. A disabled button does the same without the focus, which
`SetFocus` refuses it. Neo98 changed the check without drawing it and without
any of the messages: an automatic check box clicked off stayed drawn checked,
also after `UpdateWindow` (System Properties > Device Manager, a device's
"Remove from this hardware profile"). Measured in Windows 98 SE with
`tools/button_click_fixture.c`; test: `tools/test_button_click_host.py`
(`Application::ButtonProcedure`, `src/x86_app.cpp`).

## The up-down control

The up-down of COMCTL32 and Neo98's own, which the 16-bit COMMCTRL makes,
place themselves beside their buddy with `UDS_ALIGNRIGHT` and
`UDS_ALIGNLEFT`: the buddy gives up 15 pixels on that side, and the
up-down, 17 pixels wide and as tall as the buddy, lies over the 2 of them
next to it, whatever the buddy's border; `UDM_SETBUDDY` places it the same
way. A message of the control's range it does not know answers 0
(measured in Windows 98 SE, `tools/windows_entries3_fixture.c`: the
geometry of ten cases, the `UDM_` messages, the pixels of the right-aligned
control). Where the up-down overlaps its buddy, Windows paints the up-down
over the edit: it is below the edit in the order and paints after it
([WINDOW-ORDER.md](WINDOW-ORDER.md)); Neo98 does the same now.

## WM_SETTEXT and the window text of controls

`DefWindowProc` of Windows 98 answers 0 to `WM_SETTEXT` after it set the
text, and STATIC, BUTTON and LISTBOX, which hand the message on, answer 0
too; an EDIT and a combo box with an edit answer 1, and a drop-down list
answers `CB_ERR` and changes nothing, neither the selection nor its text.
`SetWindowText` answers TRUE for all but the drop-down list. An EDIT and a
combo box keep the window text they were created with: they never hand
`WM_SETTEXT` to `DefWindowProc`, and `GetWindowText` of a window of another
process reads that text, not what the control shows (an edit that a
program filled after creating it reads empty from another process, as the
edits of FindText's and the Print dialog do; `WM_GETTEXT` from there reads
what it shows, and for a drop-down list its selection). Measured in Windows
98 SE with `tools/window_text_fixture.c`, in the window's process and from
another. Neo98 answered 1 for `DefWindowProc` and the controls that hand
the message on, set the text of a drop-down list as its window text and
answered TRUE, and copied the text of a combo box's edit into the box's
window text; it does as Windows now, but for the window text of a
drop-down list, which keeps the item it shows ([KNOWN-GAPS.md](KNOWN-GAPS.md)).
Test: `tools/test_window_text_host.py`.

## The messages of controls across processes

A program may send a list box, a combo box or an edit control of another
process the messages that carry a pointer. USER32 of Windows 95 and 98 hands
them to the 16-bit USER, whose thunk knows the control's messages by its
class and copies what the pointer reaches into its own memory and back, so
they work as within one process:

| What the pointer reaches | Messages |
| --- | --- |
| a string the control reads | `CB_ADDSTRING`, `CB_INSERTSTRING`, `CB_FINDSTRING`, `CB_FINDSTRINGEXACT`, `CB_SELECTSTRING`, `CB_DIR`, the same of `LB_`, `LB_ADDFILE`, `EM_REPLACESEL` |
| a text the control writes, as long as its length says | `CB_GETLBTEXT`, `LB_GETTEXT` |
| a rectangle the control writes or reads | `CB_GETDROPPEDCONTROLRECT`, `LB_GETITEMRECT`, `EM_GETRECT`; `EM_SETRECT`, `EM_SETRECTNP` |
| an array | `LB_GETSELITEMS` (written), `LB_SETTABSTOPS`, `EM_SETTABSTOPS` (read) |
| two `DWORD`s behind `wParam` and `lParam` | `CB_GETEDITSEL`, `EM_GETSEL` |
| a structure read and written | `WM_GETMINMAXINFO` |

An owner-drawn list or combo box without `LBS_HASSTRINGS` or
`CBS_HASSTRINGS` takes the value itself for the string messages and answers
its item's `DWORD` to `LB_GETTEXT` and `CB_GETLBTEXT`. `WM_GETTEXT` gets a
buffer of `wParam` bytes and all of them come back: the text, its end and
zeros. `EM_GETLINE`, whose first word gives the size, ends its sender with a
fault in Windows 95 and 98; here it is copied like the others.

Neo98 copied the strings of `WM_SETTEXT` and `WM_GETTEXT` and the block of
`WM_COPYDATA` only; the other pointers reached the other process as numbers
of the sender's memory, so `CB_SELECTSTRING` to another program's combo box
selected nothing. The receiver now gets a copy in its own memory for the
time of the send, filled from the sender's buffer, and every byte of it
goes back (`SendCrossProcess`, `src/x86_send_message.inc`; the table is the
one of the 16-bit messages, `Win98Win16Controls::MessageBuffer`). A 16-bit
program's message takes the same way, after its pointer was made a flat one
of its own memory.

`tools/cross_process_lists_fixture.c` starts itself as a server with the
controls and sends them the messages;
`tools/cross_process_lists_win16_fixture.asm` sends some from a 16-bit
program; `tools/test_cross_process_lists_host.py` compares every answer and
buffer with Windows 98 SE (Windows 95 OSR2 answers the same). The edit's
formatting rectangle differs and is not compared: Windows' is two points
wider, and its `EM_SETRECT` insets the rectangle, cuts it to whole lines and
answers 1.

An edit with `ES_UPPERCASE` turns every text it takes in to capitals, typed,
pasted, set with `WM_SETTEXT` or `EM_REPLACESEL`, or given at its creation;
Neo98 does so with the guest's `CharUpperBuff` (`ES_LOWERCASE` with
`CharLowerBuff`). The password box of a screen saver has the style
([CONTROL-PANEL.md](CONTROL-PANEL.md), Display, Screen Saver).

`WM_PASTE` and Ctrl+V with no text on the clipboard (files that Explorer
copied, or nothing): a single-line edit deletes its selection all the same, a
multiline edit leaves its text (measured, [DRAG-AND-DROP.md](DRAG-AND-DROP.md)).

## The list view's search by typing

A list view answers `WM_CHAR` with a search (`ListView_OnChar` of COMCTL32
4.72; the 16-bit COMMCTRL has the same in its own code). Measured in Windows
98 SE under QEMU with `tools/list_typing_fixture.c`, 40 characters each
after a pause of its own, and read out of both DLLs:

- A character continues the search when the time of its message
  (`GetMessageTime`) is at most 1000 ms after the last one's; otherwise the
  letters typed so far are dropped and a new search begins with it.
- A new search looks at the items after the focused one, a longer one from
  the focused item on (it matched the shorter beginning), to the end and on
  from the top (`LVFI_STRING`, `LVFI_SUBSTRING`, `LVFI_WRAP`): the first item
  whose label begins with the letters, without regard to case.
- One letter typed again and again goes from item to item that begins with
  it: COMCTL32 searches the letter alone after the focused item; the 16-bit
  COMMCTRL first tries the letters together and takes whichever of the two
  comes first after the focused item, and when nothing begins with them
  starts a new search with the letter.
- The item found gets the focus and the selection alone and is scrolled
  into view; when nothing is found the list view beeps (`MessageBeep(0)`),
  once until the search begins anew.
- A space alone selects the focused item; a control character, or any
  character typed with CONTROL held, ends the search.
- COMCTL32 keeps the search per list view; COMMCTRL keeps one for all of its
  list views, in its data segment.

Neo98's own list view (`src/x86_list.cpp`), which serves the class
`SysListView` of the 16-bit COMMCTRL (the lists of the Add Printer wizard:
G goes to "Generic") and `SysListView32` where no COMCTL32 is loaded,
answered no character. `tools/test_list_typing_host.py` runs the fixture
with that list view and with COMCTL32's; both give Windows' 40 answers.
