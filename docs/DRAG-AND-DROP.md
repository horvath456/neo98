# Drag and drop of files

Explorer's drag and drop is Windows' own code: SHELL32 and OLE32 run as they
are, COMCTL32 draws the image that follows the pointer. What Neo98 adds is
the USER underneath: the device contexts the image is drawn through, the
copy of a `WM_DROPFILES` for a program that only takes dropped files, and
what an edit does when files are pasted into it. Measured in Windows 98 SE
with `tools/shell_walk_fixture.c` (`tools/test_shell_walk_host.py`).

## The image that follows the pointer

While a file is dragged, the shell locks the window it is over
(`LockWindowUpdate`), hides the pointer and lets COMCTL32 draw the icon with
the pointer merged into it, through
`GetDCEx(window, NULL, DCX_WINDOW | DCX_CACHE | DCX_LOCKWINDOWUPDATE)`.
Neo98 had nothing following the pointer: its `GetDCEx` gave that DC the
empty visible region of a locked window, and the window's own
`WS_CLIPCHILDREN` took the folder view out of it as well. Windows 98:

| DC of a locked window, or of a `WS_CLIPCHILDREN` window | Windows 98 SE |
| --- | --- |
| `GetDC` while locked | empty (`NULLREGION`), draws nothing |
| `GetDCEx` with `DCX_LOCKWINDOWUPDATE` while locked | the whole window, draws |
| `GetDC(NULL)` while a window is locked | reads and draws over the locked window as well |
| after the unlock | what was drawn through either DC is repainted |
| `GetDCEx` with `DCX_CACHE`, `DCX_WINDOW` (no `DCX_USESTYLE`) | not clipped by the window's `WS_CLIPCHILDREN` |
| `GetDC`, `BeginPaint`, `DCX_CACHE \| DCX_USESTYLE`, `DCX_CLIPCHILDREN` | children clipped |
| `GetWindowDC`, `DCX_WINDOW \| DCX_USESTYLE` | children not clipped |

The image itself depends on the depth of the display. With 256 colours
COMCTL32 drags a 4-bit copy of the image list and draws its colours as they
are: a green square of an image list of `ILC_COLOR` is 00FF00h, in Windows
98 SE as in Neo98. With 16 bits and more it drags a 16-bit copy and mixes
it, pixel by pixel in the bits of that copy, with a bitmap it has just made
with `CreateCompatibleBitmap`. Windows 98 leaves such a bitmap holding
whatever its memory held before (000080h, 188800h, FF00FFh and other
colours, measured in Windows 98 SE under QEMU at 8, 16 and 24 bits with
`tools/image_list_colors_fixture.c`), so the image comes out lighter or
darker or tinted from one drag to the next; Neo98's new bitmaps are black
and its image always comes out darker, the green 007F00h. The lines of
`tools/test_shell_walk_host.py` were measured at 8 bits and Neo98 runs that
test at 32, where its answer is that mixture (docs/KNOWN-GAPS.md).

## WM_DROPFILES

A program that takes dropped files with `DragAcceptFiles` (Notepad, WordPad)
gets `WM_DROPFILES` with a global block (`HDROP`) that SHELL32 posts. A
global block is the memory of the process that made it; Notepad read
Explorer's at address 0 and ended with an invalid page fault. USER of Windows
98 copies the block:

| The drop is | the window gets | the sender's block |
| --- | --- | --- |
| posted, to a window of the sender's own thread or of another process | a copy, its size rounded up to 32 bytes | freed |
| sent to a window of another process | a copy | kept |
| sent within the process | the sender's block | kept |

A 16-bit window always gets a copy in a block of its task
(`src/win16_windows_entries.inc`).

## Pasting into an edit

Explorer's Copy and Cut leave files on the clipboard (`CF_HDROP`, the
shell's IDList array, "Preferred DropEffect") and no text. `WM_PASTE` and
Ctrl+V in a single-line edit delete the selection all the same, as they do
with an empty clipboard; a multiline edit leaves its text when there is no
text to paste. Neo98 deleted the selection in both.

## What was gone through and found as Windows does

Moving a file to another folder by dragging, copying it with Ctrl held,
the right-drag menu (Move Here, Copy Here, Create Shortcut(s) Here,
Cancel), dragging onto the desktop and onto the Recycle Bin (its question,
the full bin's icon), Cut and Paste, the replace question, Undo of a move
and of a delete.

## Tests

| Test | What it holds |
| --- | --- |
| `tools/test_shell_walk_host.py` | the DCs of a locked window and of a `WS_CLIPCHILDREN` window, COMCTL32's drag image over a locked window, pasting files and nothing into edits, `WM_DROPFILES` posted and sent within the process and to another, as Windows 98 SE |
| `tools/test_lock_window_update_native.py` | the lock itself: its owner, the clips of the locked subtree, drawing elsewhere, the repaint and the teardown |
