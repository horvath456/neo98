# The mouse of a DOS window

In a window, Windows 98's VMD gives the DOS mouse driver the place of the
Windows pointer over the picture, and the steps of the hand for the motion
counters. Neo98 does the same (`src/x86_dos_vm.cpp`, the mouse messages of
the window, `Provider::Mouse` in `src/dos_vm.h`): the driver of the machine
(DOSBox Pure's, with `dosbox_pure_mouse_input=direct`) puts its pointer where
the Windows pointer is, and a step of one pixel of the window is one pixel
of the DOS mode, at the scale the window shows it.

## Programs that count steps

Most programs ask the driver for its place (INT 33h function 3) and follow
the Windows pointer exactly. Some move a pointer of their own by the motion
counters (function 0Bh) instead, Arachne among them. Such a pointer starts
where the program puts it and stops at the program's own edges, so it goes
its own way beside the Windows pointer. When the Windows pointer leaves the
window, the program's pointer has not reached that side of the picture.
Windows 98 left these programs to the exclusive mouse of the Misc page.

Neo98 gives them the exclusive mouse by itself. The machine's driver notes a
program that reads the counters (`DBP_Neo98.mouse_steps`, cleared when a
program starts or ends; `tools/build_dosbox_pure.py`). The window then holds
the mouse:

- In a window, the first click takes the mouse and does nothing else, as with
  the exclusive mouse.
- On the full screen, the first movement takes it.

While the window holds the mouse, the Windows pointer is hidden and kept in
the window. It goes back to the middle once it has gone a quarter of the way
to an edge, so every step of the hand reaches the program and no movement
ends at the edge of the window (`DosVmRecentreMouse`). On the Mac the
title says that Ctrl+Option lets go of the mouse.

The window lets go of the mouse in three cases:

- the window loses the focus;
- the program has ended;
- the running program no longer counts steps.

## Tests

`tools/test_dos_mouse_steps_host.py` runs `tools/dos_mouse_steps_fixture.asm`
twice. Counting steps, a click takes the mouse, thirty movements of 200
pixels to the left reach the program in full (three times the way to the
edge), and the mouse is free again after the program ends. Reading the
place, the click takes nothing, and the place follows the pointer one to one.
