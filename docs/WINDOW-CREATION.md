# What a hook sees when a window is made

`CreateWindowEx` calls the `WH_CBT` hooks with `HCBT_CREATEWND` after the
window exists and before its `WM_NCCREATE`. The hook gets the
`CREATESTRUCT` the window procedure gets afterwards and may change it, veto
the window or subclass it (`src/x86_cbt_hooks.inc`, `Application::CbtCreate`;
the creation in `src/x86_app.cpp`).

Measured in Windows 95 OSR2 and Windows 98 SE, which answer alike, with
`tools/cbt_create_fixture.c`:

- **The class.** `lpcs->lpszClass` is what the caller gave
  `CreateWindowEx`: the name of a class as the program spelled it, or an
  atom. The dialog manager gives the dialog's own class (`#32770`, the
  integer atom 8002h) and the classes of a template named by ordinal
  (button, edit, static, list box, scroll bar, combo box) by their atoms,
  a class the template names by its name by that name; `MessageBox` builds a
  template, so the hook finds the box and its controls by atom too. The
  numbers of the atoms of the classes are each system's own.
- **The style.** USER adds `WS_CLIPSIBLINGS` to a window of the top level,
  and `WS_CAPTION` to an overlapped one, after the hook: `lpcs->style` is
  the caller's style, `GetWindowLong(GWL_STYLE)` the same without
  `WS_VISIBLE`. From `WM_NCCREATE` on the window has the two bits;
  `lpcs->style` of `WM_NCCREATE` and `WM_CREATE` stays the caller's.
- **Dialogs.** Every dialog of a module that expects 4.0 gets `DS_3DLOOK`
  in its style. A control with `WS_BORDER` gets `WS_EX_CLIENTEDGE` in its
  place; a combo box named by its ordinal gets the edge without
  `WS_BORDER` as well (by its name it does not), an edit or list box
  without `WS_BORDER` none.

Neo98 named every class by its name, added the two bits before the hook and
gave a dialog no `DS_3DLOOK`, and a combo box without `WS_BORDER` no edge.

Windows' combo box makes its list (class `ComboLBox`) and the field of a
`CBS_DROPDOWN` or `CBS_SIMPLE` box (class `Edit`) through `CreateWindowEx`,
and a hook sees both, by the class's atom ([COMBO-BOX.md](COMBO-BOX.md));
Neo98's combo box calls the hook for them. Neo98 made the field past the
hook.

## Where a window goes by default

A window of the top level that asks for `CW_USEDEFAULT` gets its place and
size from USER's counter of default windows (in Windows 98 one for each
monitor, in Windows 95 one in all; `User::CreateWindow`,
`NextDefaultRect` in `src/user.cpp`):

- The area is the work area less one row of minimized windows at the corner
  they are arranged from: `SM_ARRANGE` without `ARW_HIDE` names the corner,
  `SM_CYMINSPACING` is taken off the bottom (or the top), `SM_CXMINSPACING`
  off the left or right for an arrangement up the screen.
- The window goes down and right from the area's corner by the counter times
  `SM_CXSIZE + SM_CXFRAME` (and `SM_CYSIZE + SM_CYFRAME`), 22 pixels at
  small fonts; once that step is more than a quarter of the area's width or
  height, the counter starts again at zero. It is three quarters of the
  area wide and high (rounded), and the counter goes up by one. A class
  with `CS_BYTEALIGNCLIENT` puts the client area on a multiple of eight.
  At 640 by 480 with the taskbar: 480 by 321 at 0,0, 22,22, 44,44, 66,66 and
  88,88, then 0,0 again.
- Every window of the top level moves the counter on: a hidden one, a
  visible one, an owned one alike. A window with a place of its own takes
  the step back, and when the step would not have fit it leaves the counter
  at zero. Pop-ups and children never touch it: a default place is 0,0
  for them, a default size 0 by 0.
- `x` alone default: the place, with the size given; the window is then
  moved left and up to stay on the monitor. `cx` alone default: the window
  reaches from its place to the right and bottom of the next default
  rectangle. A default `y` or `cy` with `x` and `cx` of the caller's stays
  8000h (-32768); `cy` is then the height `WM_GETMINMAXINFO` allows at least.
  `y` is the show command when `x` is default.
- `STARTUPINFO`'s position (`STARTF_USEPOSITION`) goes to the first window
  of the top level that asks for a default place, its size
  (`STARTF_USESIZE`) to the first that asks for a default size; a window
  with a place of its own that asks for a default size takes the size.
  A pop-up asking for defaults uses neither.

Measured in Windows 98 SE and 95 OSR2, which answer alike, with
`tools/default_position_fixture.c` at 640 by 480, 800 by 600 and 1024 by
768, with work areas lower, inset, higher than wide and below a bar at the
top, minimized windows arranged from every corner and with other spacing.
On a screen of 720 by 1560 with a taskbar of 28 the default window is 540
by 1131. Neo98 put every default window at 64,55, 672 by 480, and its
`CreateProcess` refused `STARTF_USEPOSITION` and `STARTF_USESIZE` (error 50),
so the jobs RUNONCE.EXE starts at the first start after setup never ran
(`docs/FIRST-START.md`). Test: `tools/test_default_position_host.py`. A 16-bit window with
`CW_USEDEFAULT` (8000h) follows the same rule (measured in Windows 98 SE);
`tools/test_win16_default_window_host.py` runs ten such windows.

## The window edge and the context help button

USER gives `WS_EX_WINDOWEDGE` by the style the caller asks for
(`Win98Nonclient::HasWindowEdge`): always with `WS_EX_DLGMODALFRAME`, never
with `WS_EX_STATICEDGE`, for a sizing frame or a dialog frame without a
border, and for a caption only in a window of a module that expects 4.0
(the version of the instance, `GetExpWinVer`). This is what the `WH_CBT`
hook sees; an overlapped window of a module for 4.0 gets the edge
afterwards in any case, also with `WS_EX_STATICEDGE`. `SetWindowLong` with
`GWL_EXSTYLE` sets the edge again by the same rule (0 on a window with a
sizing frame answers `WS_EX_WINDOWEDGE`), and so does `SetWindowLong` with
`GWL_STYLE`, with the new style, before `WM_STYLECHANGED`
(`WM_STYLECHANGING` still sees the old extended style): a pop-up of a module
for 4.0 that gets a caption, a sizing frame or a dialog frame gets the edge,
one of a module for 3.10 only for the frames, an overlapped window that
becomes a bare pop-up loses it; `WS_EX_STATICEDGE` keeps it away and
`WS_EX_DLGMODALFRAME` keeps it. Neo98 left the extended style alone there
(measured in Windows 98 SE with the restyle cases of
`tools/dialog_edge_fixture.c`).

The dialog manager gives `DS_CONTEXTHELP` `WS_EX_CONTEXTHELP`, and
`DS_CENTER` its place, only for a dialog of a module for 4.0, again by the
dialog's instance, not by the program.

Measured in Windows 98 SE and 95 OSR2 with `tools/dialog_edge_fixture.c`,
the same dialogs and windows with the program's instance and with that of a
library for 3.10. Phone Dialer of Windows 98 is a 16-bit program for 3.10
whose Location Information box is a dialog of TAPIUI.DLL, a library for
4.0: the box has `WS_EX_CONTEXTHELP` (00010501h), the program's window,
an overlapped dialog, no edge (00050000h); Windows 95's Phone Dialer
expects 4.0, and its window has the edge. Neo98 asked the program's version
for `DS_CONTEXTHELP`, gave every captioned window the edge after the hook,
and left the edge alone in `SetWindowLong`. Tests:
`tools/test_dialog_edge_host.py`, `tools/test_taskbar_button_host.py`.

## The default button of an inactive dialog

A dialog that loses the activation saves the control with the focus and
takes `BS_DEFPUSHBUTTON` from every push button. The activation gives the
focus back, and the default frame to the push button with the focus, or
else to the button `DM_GETDEFID` names. An `MB_OK` box renumbers its one
button to `IDCANCEL` (so Esc closes it) and keeps `IDOK` as its default id,
which no control has: the button has the default frame while the box is
active and loses it while it is not.

| A dialog with OK (default), Cancel and a field | OK | Cancel |
| --- | --- | --- |
| the focus on Cancel | default | |
| deactivated | | |
| activated again, the focus back on Cancel | | default |
| the focus on the field, deactivated | | |
| activated again | default | |

Neo98 left the frames as they were on a deactivation and renumbered the
default id of the `MB_OK` box with its button; activated again, the box's
button lost its frame (`src/x86_dialog.cpp`, `DialogRemoveDefault`;
`src/x86_message_box.cpp`).

Tests: `tools/test_cbt_create_host.py` compares every line of the fixture
with Windows; `tools/test_message_box_children_host.py` checks that the hook
sees a message box's classes as atoms.

## When the window joins the list of its parent

USER sends `WM_NCCREATE` first and links the window into the list of its
parent (the desktop's for a window of the top level) only when the answer
lets it live (USER.EXE of Windows 98 SE, segment 11: 154Fh sends, 15B3h
links; `WM_NCCALCSIZE` and `WM_CREATE` follow). In its `WM_NCCREATE` a window
has its parent, but `GetTopWindow`, `EnumChildWindows` and
`EnumThreadWindows` do not find it.

MFC's splitter window counts on it: it takes `WS_EX_CLIENTEDGE` off its
frame there, the frame gets a `WM_SIZE` and lays out the children it finds.
Neo98 linked the window before the message; the frame sized the splitter
before it had any columns, and Nero BackItUp ended with a page fault at every
start. `User::BeginNcCreate` takes the window out of the list now and
`User::EndNcCreate` puts it in.

The `HCBT_CREATEWND` hook runs before `WM_NCCREATE`, so the window is not in
the list then either. Neo98 had it there during the hook: a program that
polled `FindWindow` for the window of another one could find it before the
hook had changed its place and size, and read the old ones.
`Application::CbtCreate` keeps it out for as long as the hook runs
(`User::HoldLink`, `User::LinkHeld`). Test:
`tools/test_nc_create_link_host.py`.

## How deep window procedures stand in each other

Windows 98 has no number for it: a thread ends with a stack overflow when its
stack is full. Neo98 runs every callback on the host stack of the thread's
fiber as well and ended a program at 32 levels with "Window callback nesting
exceeded". The browser window of Ulead Photo Explorer 7 has a dialog and a
toolbar in the innermost of three nested splitters; `WM_WINDOWPOSCHANGED`,
`WM_SIZE`, `EndDeferWindowPos` and the hooks of MFC stand in each other 37 deep
while it is laid out, so every start ended there.

The limit is 128 now (`Application::EnterCallback`), and a fiber has 4 MiB of
host stack for it. A sent message takes about 12 KiB of it per level, a long
API call up to 45 KiB; a callback is also refused when less than 256 KiB are
left, since the memory of a fiber has no guard page. Test:
`tools/test_callback_depth_host.py`.

## The place a program keeps

A program asks `GetWindowPlacement` when it ends, writes the 44 bytes into the
registry and hands them to `SetWindowPlacement` at its next start. `flags` is 2
(`WPF_RESTORETOMAXIMIZED`) for a window that is maximized, or an icon that
restores to a maximized window. Neo98 took no flags: the call failed with error
120. Outlook Express has no other first show, so its window never came up once
it had been left maximized.

Both follow USER.EXE of Windows 98 SE now (`User::GetPlacement`,
`User::SetPlacement`, `User::FinishPlacement`):

- `SetWindowPlacement` checks neither the flags nor the show command and
  answers 1. An icon position or a maximized position with a -1 in it is none.
- The place of a top-level window without `WS_EX_TOOLWINDOW` counts from the
  corner of the work area. One that lies wholly beyond a side of the work area,
  from a larger screen for example, moves back to that side at its size; an
  icon position there is forgotten, a maximized one becomes 0,0.
- A window in its normal state moves with `SWP_NOZORDER|SWP_NOACTIVATE`, an
  icon only with `WPF_SETMINPOSITION`. Then comes the show command, and for an
  icon the flag 2 decides whether it restores to maximized.
- `GetWindowPlacement` answers 2 for the two cases above and 1 for a child
  window placed with `WPF_SETMINPOSITION`.

Test: `tools/test_window_placement_host.py`.
