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

Windows' combo box makes its list (class `ComboLBox`) through
`CreateWindowEx`, and a hook sees it, by the class's atom
([COMBO-BOX.md](COMBO-BOX.md)); Neo98's combo box calls the hook for it.
Not the same in Neo98: the field of a drop-down combo box (`CBS_DROPDOWN`),
which Windows makes the same way, Neo98 makes past the hook (not measured).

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
