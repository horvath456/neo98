# The picture for another program

With `NEO98_PICTURE_FILE` set to the path of a file, the host writes each new
frame of the Windows screen into that file, for another program to show. The
host installs no menu; with `SDL_VIDEODRIVER=dummy` it shows no window either.
It works for the normal machine and for a game machine (`--game-machine`), in
the macOS host only.

The viewer makes the file, maps it and fills in `magic` and `bytes` before it
starts the host. `tools/host_picture.h` has the layout and is the only header a
viewer needs:

| Field | Written by | Meaning |
|---|---|---|
| `magic` | viewer | `HostPicture::Magic` |
| `bytes` | viewer | room for one picture; a larger frame is left out |
| `alive` | viewer | counted up while it shows the picture |
| `frame` | host | counted up with each new frame; the frame is in picture `frame & 1` |
| `size` | host | width and height of the two pictures |

The two pictures start at byte 4096, `bytes` apart: four bytes per pixel, blue
first, top row first, no gap between the rows. A frame equal to the one before
is not written again. A viewer reads with `HostPicture::Read`, which leaves out
a picture the host has started to replace.

The host ends with its program, when `alive` has not changed for five seconds, or when the file
cannot be used. A viewer that was killed leaves no machine behind.

Only the picture goes this way. There is no input, and what the host itself
draws over the Windows screen (video in the window, the picture of the Glide
driver) is not in it.

## A Windows screen saver as the screen saver of macOS

`tools/macos_screen_saver` uses this. macOS runs a screen saver in a sandbox
that may read the disk but write only to its own container, so the saver starts
the host itself, on a copy of a game machine in that container.

1. Make a game machine of the Windows screen saver, with the argument `/s`:
   `--game-machine-create 'C:\WINDOWS\SYSTEM\3D Pipes.scr' --game-machine-name '3D Pipes' --game-machine-arguments '/s'`
2. Build the app and then the saver, with a picture for its tile if you like:
   `tools/macos_screen_saver/build.sh "<folder of the game machine>" [picture]`
3. Copy `build/<name> (Neo98).saver` to `~/Library/Screen Savers` and choose it
   in System Settings.

The saver holds its own copy of Neo98 and the path of the game machine, so it
works only on the Mac it was built on, and only while that folder exists.
