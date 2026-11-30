# The Start menu and the taskbar

Explorer builds the Start menu and the taskbar itself; Neo98 answers what
it asks of USER.

## Log Off

Windows 98 SE shows "Log Off *user*..." above Shut Down. Explorer keeps the
item when `SHRestricted(REST_STARTMENULOGOFF)` is off and
`GetSystemMetrics(SM_NETWORK)` has bit 1 set; Windows 98 SE answers 2 there
(measured, `tools/shell_walk_fixture.c`). Neo98 answered 0, and the Start
menu had no Log Off. The name is `GetUserNameA`'s, in capitals.

## Gone through and found as Windows does

- The taskbar's toolbars: Quick Launch, Address, Links, Desktop, and a new
  toolbar from a folder (its folder dialog, the band with the folder's
  items).
- Taskbar Properties: Always on top, Auto hide (the taskbar hides and comes
  back at the edge, a maximized window takes the whole screen), small icons,
  the clock; Start Menu Programs: Add, Remove, Advanced (Exploring - Start
  Menu), Clear.
- Shut Down: the dimmed screen, Shut down, Restart, Restart in MS-DOS mode
  (Windows' COMMAND.COM in the MS-DOS machine after DOSSTART.BAT, `exit` and
  `win` return to Windows; DOS-WINDOW-START.md).
- Explorer's Web view of a folder (the panel with the description and the
  preview of a picture), Thumbnails after "Enable thumbnail view" (from the
  next opening of the folder, as in Windows), Customize this Folder.
- Active Desktop (View As Web Page): MSHTML's window behind a regional list
  view; Windows 98 SE keeps the icons' captions on their background colour
  there too (measured).

## Tests

`tools/test_shell_walk_host.py`: `SM_NETWORK` and `GetWindowRgn`'s answer
for a region of two rectangles (`COMPLEXREGION`, which Neo98 answered as
`NULLREGION`), as Windows 98 SE.
