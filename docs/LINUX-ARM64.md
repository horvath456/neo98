# Neo98 on 64-bit ARM Linux

A Raspberry Pi Zero 2 W has a Cortex-A53, 512 MB of memory, a slow card and no
Vulkan. This page is about Neo98 on such a board: building it on a PC, starting it
from a text console or without a monitor, and what makes it quick enough there.
[RASPBERRY-PI.md](RASPBERRY-PI.md) is about the Raspberry Pi 4 and 5, which build
Neo98 themselves and also have the window and Vulkan.

The package for the board has two programs: `neo98-kms`, which shows Windows on
the whole screen without X11 or Wayland, and `neo98-cli` for console programs.

This port is new. The desktop, 32-bit, 16-bit and DOS programs run. On a Pi
Zero 2 W the desktop appears 6 to 7 seconds after the start and the taskbar is
complete after about 8. Right after switching the Pi on it takes about 25,
because the system itself is still loading. With
the desktop open, Neo98 needs about 140 MB of memory there.

## How it differs from the other hosts

| | macOS | Linux x64 | Linux ARM64 |
|---|---|---|---|
| 32-bit programs | FEX | the processor itself | FEX |
| 16-bit programs | Unicorn | the processor itself | Unicorn |
| Host pages | 16 KiB | 4 KiB | usually 4 KiB |

FEX needs an ARMv8.0 processor with CRC32 and nothing newer. That covers the
Cortex-A53 of the Raspberry Pi 3 and Zero 2 W.

FEX uses every guest page through two addresses: one carries the rights the
guest has, the other is always writable for the host (`tools/host_fex_cpu.cpp`).
macOS can map any memory a second time. Linux can do that for files only, so
here the private pages of a process are a memory file (`memfd`), at the offset
of their guest address, and memory that Windows processes share is one too
(`src/linux_shared_memory.h`). `X86::ProcessCpuMapsFiles` answers whether the
engine needs that. Releasing a page punches a hole into the file, which gives
the memory back and makes the next page there read as zeros.

Windows protects memory in pages of 4 KiB. On a Mac the host page is four times
as large, and Neo98 has to carry out some accesses itself where the pages of one
host page have different rights. With 4 KiB host pages that never happens.

FEX translates x86 code while it runs, and on a small processor that is a good
part of every program start. So this host keeps the translated code in
`~/.cache/neo98/Translations` (or below `XDG_CACHE_HOME`) and takes it from there
the next time (`fex/patches/0021-code-store.patch`). An entry is used only if
the guest's code at that address is the same, byte for byte, as when it was
translated; the file belongs to one build of FEX and one kind of processor. Code
in memory the program may write is not kept. The files grow to 96 MB at most,
and those of older builds go away after a month. They can be deleted at any
time. Do not pass them on: they contain the code of Windows and of your programs
in another form. For looking into problems, `NEO98_FEX_STORE=0` does without
them, `NEO98_FEX_STORE=verify` translates everything again and reports a
difference, and `NEO98_FEX_STORE_DIR` names another folder.

A program that unloads a DLL and loads it again at the same address, as Explorer
does with every folder window, finds its translations where they still lie in
memory (`NEO98CodeStore::Reuse`), under the same condition. Before, each of the
about 5,500 blocks of a folder window was read from the file and copied once
more, and the memory for translated code grew with every window.
`tools/test_fex_code_kept.cpp` puts other code at the address, patches it and
takes a part of it away.

The pages of a DLL go in and out in one piece: neighbouring host pages of the
same kind share one `mmap` or `mprotect` (`FexCpu::ApplyHosts`,
`tools/test_cpu_memory_random.cpp`). A folder window opens some DLLs as data in
all seven Windows processes, and that took 17,000 calls of the kernel.

### A slow card and little memory

A DLL on drive C: is read where it lies in the memory of the file system
(`Files::Image`, `HostVolume` in `tools/host_volume.h`); a process used to copy
the whole file first. That saves about 25 MB on the desktop, and only the parts
in use come from the card. A program that writes to such a file, renames or
shortens it makes the view a copy of its own before
(`tools/test_image_in_place.py`).

The first folder window after a start needs some twenty DLLs. While Windows
stands still, a thread reads the DLLs of the last sessions into the free part
of the memory, a third of it at most (`tools/linux_read_ahead.h`, the list is
`~/.cache/neo98/ReadAhead`; `NEO98_READ_AHEAD=0` turns it off).

### Asking less

A Cortex-A53 waits for its memory most of the time: a folder window ran 0.37
instructions a clock. What helps is to touch less.

- The scheduler asks every waiting thread whether it can go on, and each answer
  walked the window table four or five times. One walk now answers all of it
  (`User::TaskOwes`), and between two turns the answer stands as long as nothing
  it depends on has changed. The fields it needs of a window share one line of
  the cache. After a round without a turn the host waits at once
  (`Application::turns_total`).
- USER finishes several pictures for each one the host shows. The KMS host
  copies the screen when it shows a picture, not after each of them
  (`User::SetLatePublishing`), and only the rows that differ. The browser view
  gets the bands of 32 rows that changed (`User::TakePublishedBands`). Of a
  16-bit screen only those rows are converted (`PublishSixteen`,
  `tools/test_user_scanout.py`): a program that showed one picture while it
  loaded spent a third of the processor on converting it again and again.
- `EnterCriticalSection`, `LeaveCriticalSection` and a few others run as code of
  the guest where nobody has to wait. With FEX they do so without a visit of the
  host now (`fex/patches/0022-plain-gates.patch`, `FexCpu::PlainGate`). A program
  that reads a file byte by byte makes half a million such calls a second.
- Code on a page the program also writes to checks its own bytes while it runs.
  It did so again after every instruction that touched memory. Loads no longer
  count, and a store compares its address first
  (`fex/patches/0023-checks-after-stores.patch`). Programs made with Blitz Basic,
  such as Wonderland, keep their variables between their code.
  `tools/test_cpu_self_patch.py` compares programs that change themselves with
  the results of a real x86 processor.
- Of the translated code that ran most, 30 % was there for rare cases: the end of
  a time slice at the head of every block, and the search for the target of a
  return that was not expected. Both lie behind the translation now
  (`fex/patches/0024-cold-code-behind.patch`), and more of the code that runs
  fits into the 32 KiB the processor keeps at hand.
- Walks over all windows end at the highest slot in use.

"My Computer" on the Zero 2 W, from the double click to the last picture:

| | before | now |
|---|---|---|
| first window after a start | 8 to 10 s | 4 to 5.5 s |
| later windows | 2.0 to 2.7 s | 1.4 to 1.7 s |
| one core with the desktop at rest | 14 % | 5 % |

Wonderland, a 3D game made with Blitz Basic, before and after the two patches of
the translator (three to five runs each at 1000 MHz, with the translations of an
earlier start on the card):

| | before | now |
|---|---|---|
| from the start to the menu | 48.5 to 53.5 s | 44.7 to 44.9 s |
| no picture while a level loads | 5.1 to 5.5 s | 4.6 to 4.8 s |

A Zero 2 W without a heat sink gets 80 °C hot in such a game and then lowers its
clock, down to 600 MHz. `vcgencmd get_throttled` tells.

Two things were tried and left out: link-time optimisation of the host
changed nothing, and a build with a recorded profile saved 6 % of the clocks,
too little for a profile that has to be renewed with every change.

### 3D graphics

The GPU of a Zero 2 W has OpenGL ES 2.0 and no Vulkan. `tools/host_gles.cpp`
draws Direct3D, OpenGL, Glide and the 3dfx card of DOS programs with it, without
a window or a monitor. Neo98 takes it where it finds no Vulkan; `NEO98_GPU=gles`
asks for it, `NEO98_GPU=none` does without a GPU.

- Each combination of texture stages, fog and tests gets a shader of its own that
  holds nothing else (`tools/gles_shaders.h`): a small GPU has no cheap branches.
- Draws in a row with the same state go to the GPU as one. Vertices that come
  transformed go there as the program wrote them.
- The transform and lighting of DirectX 7 is a vertex shader too, written for the
  lights, the fog and the coordinates of the draw (`FixedProgram` in
  `tools/gles_shaders.h`). The processor keeps draws of less than 24 vertices,
  of which it can put several with different matrices into one, flat shading,
  vertices blended by weights, points, and more than four lights.
  `NEO98_GLES_TRANSFORM_FROM` is another number than 24.
- A picture comes back into the memory of Windows only when somebody reads it,
  and of it only the part that was drawn on. The VideoCore IV copies large parts
  into memory the processor reads through its cache first
  (`tools/gles_shared_picture.h`): 4 ms instead of 32 for 800 x 600 pixels.
  A program that clears its whole picture or depth buffer does not wait for the
  old one (`Gpu::Backend::Discard`).
- `neo98-kms` shows the picture of a full-screen program as the GPU has it
  (`HostGles::Picture`). It does not pass through the 16-bit screen of Windows
  and is not read twice.

- The vertex and pixel shaders of Direct3D 8 and 9 go through the translation
  that Metal and Vulkan use; `tools/gles_program.cpp` takes its text apart into
  GLSL ES 1.00, which knows no arrays of inputs and no integers. The GPU gets
  only the constants a program reads.
- The driver of the VideoCore IV unpacks compressed textures to four or eight
  times their size. Neo98 does that itself and counts what they really take: 48
  MB for all of them, a quarter of that for one. A DXT1 texture of 1024 x 1024
  pixels or more keeps 16 bits a pixel. What still does not fit is made smaller,
  and no more than 16 MB of vertices wait for the GPU. Without all that,
  3DMark2001 brought the board to a standstill.

A Zero 2 W has vertex shader 1.1 and pixel shader 1.1 to 1.4, that is all of
DirectX 8.1. Shader model 2 needs more registers than its GPU has; larger GPUs
with OpenGL ES get it. There are no volume textures, and a vertex shader cannot
be combined with flat shading. The largest texture has 2048 x 2048 pixels.

3DMark2001 SE on a Zero 2 W, 1024 x 768 with 32 bits and without a viewer, in
pictures a second:

| test | |
|---|---|
| Game 4 - Nature | 5 to 8 |
| Environment bump mapping | 17 to 20 |
| DOT3 bump mapping | 16 to 24 |
| Vertex shader | 7 to 9 |
| Pixel shader | 26 to 30 |
| Advanced pixel shader | 43 to 50 |
| Point sprites | 1 |

`tools/test_gles.py` runs the pixel tests of the Vulkan renderer on it, and
`tools/test_gles_random.py` draws random pictures with both and compares them;
those from number 1000 on have random shader programs, those from number 2000 on
random lights, materials, fog and generated coordinates.
`NEO98_GLES_WITHOUT` takes extensions away (a list with commas), `ES3` stands for
everything beyond OpenGL ES 2.0, and `NEO98_GLES_DEVICE=software` computes on the
processor. `NEO98_GLES_DEBUG=1` prints the shaders, `NEO98_GPU_STATS=1` counts
at the end, and `NEO98_GLES_TEXTURE_MB` is the memory
for textures. On x64 the renderer is in `neo98-kms`; `NEO98_WITH_GLES=1` builds it
into the window host as well.

It runs on the GPU of a Zero 2 W, on that of a PC and on Mesa's software driver.
For the Zero 2 W the pictures of Vulkan come from a PC, as it has none:

```
NEO98_GLES_RANDOM_SAVE=pictures build/gles-test/random 0 1000    # on the PC
NEO98_GLES_RANDOM_LOAD=pictures ./random 0 1000                  # on the board
```

Wonderland, a game for Direct3D 7, on a Zero 2 W in 800 x 600
without a viewer: 55 to 60 pictures a second in the first level instead of 17,
and 51 seconds from the start to the menu instead of 100. It is 38 as
long as the greeting of the level is on the screen.

The program for the board is `tools/test_gles_random.cpp` built with
`NEO98_WITHOUT_VULKAN`. Of 1,000 pictures five differ there by more than three
percent of their pixels: two along edges, and three because this GPU takes a
finer mipmap level where a texture lies askew. Of 500 pictures with shader
programs three differ that much, the largest by the mipmap level. Of 400 with
random lights, materials and fog, all of them computed by the GPU, none does. It
places corners on 1/16 of a pixel, so edges can be a pixel off elsewhere. `NEO98_GLES_COPY_FROM=1` sends
small pictures through the copy as well, for a test.

### Address space

Every Windows process reserves about 24 GiB of address space, not memory. The
kernel of the Raspberry Pi gives a program 512 GiB, enough for about 20 Windows
processes at a time.

## Building on a Linux x64 PC

The Pi is too small to compile Neo98, so a PC builds for it. Besides clang 18,
lld and pkg-config this needs the headers and libraries of the target. This
script puts them into `build/arm64-sysroot`, from the packages of Debian 12,
checked against Debian's signature:

```sh
python3 tools/arm64_sysroot.py
NEO98_CROSS=linux-arm64 build/analysis-venv/bin/python tools/linux_arm64_package.py
```

The result is `build/neo98-linux-arm64.tar.gz`. `NEO98_CROSS=linux-arm64` turns
every build in `tools/native_app.py` into a build for ARM64; its files lie in
folders of their own (`build/native-app-arm64`, `build/unicorn-arm64`,
`build/dosbox-pure-arm64`), beside those for the PC.

With `qemu-user` installed, the PC can run the result:

```sh
NEO98_CROSS=linux-arm64 python3 tools/test_linux_arm64_cpu.py
qemu-aarch64 -cpu cortex-a53 -L build/arm64-sysroot build/native-app-arm64/neo98-cli --help
```

The first line runs the tests of the two engines. This shows whether the
programs compute the right things; it says nothing about their speed.
`tools/test_win16_slices_arm64.py` checks 16-bit code on the board itself.
`tools/test_kms_web_host.py` checks the desktop in the browser, on the PC: every
pixel the browser has must be the one the host shows. `tools/test_kms_web.py`
checks moving and still photos there and needs no Windows.

## Running it on a Raspberry Pi

Use the 64-bit Raspberry Pi OS Lite. Copy the package and your Windows folder to
the Pi and unpack the package:

```sh
tar xf neo98-linux-arm64.tar.gz
sudo apt install --no-install-recommends libsdl2-2.0-0 libinput10 libdrm2 libgbm1 libegl1 libgles2 libwayland-server0 libglib2.0-0 libjpeg62-turbo
sudo usermod -aG video,render,input $USER    # then log in again
```

Windows is expected in `~/win98-c`; `NEO98_WIN98_ROOT` names another folder. Then
start it from the text console:

```sh
NEO98_KMS_MODE=800x600 neo98/neo98 --desktop 800x600
```

`NEO98_KMS_MODE` sets the screen to the size of the Windows desktop, if the
monitor offers that mode. Without it Neo98 scales every picture to the full size
of the monitor, which costs a small processor a lot of time.

Ctrl+Alt+Backspace ends Neo98.

Raspberry Pi OS sets 256 MB aside for graphics (`CmaTotal` in `/proc/meminfo`),
more than half of the memory of a Zero 2 W. Programs can use only part of that,
so the system throws files out of memory during a start although memory is free.
Neo98 needs far less. This line in `/boot/firmware/config.txt`, in place of
`dtoverlay=vc4-kms-v3d`, gives the rest back after a restart:

```
dtoverlay=vc4-kms-v3d,cma-96
```

With it nothing is thrown out any more while the desktop starts. The start itself
gets hardly faster, about half a second; the memory counts once several programs
are open.

### Without a monitor

```sh
neo98/neo98 --web --desktop 800x600
```

prints an address such as `http://raspberrypi:9898/#KEY`. A web browser of the same
network shows Windows there and sends keyboard, mouse and touch. From a Mac the
name is `raspberrypi.local`. The key stays the same from start to start
(`~/.config/neo98/web-key`), `NEO98_KMS_WEB` names another port. Whoever has the
address controls Windows and the connection is not encrypted, so keep it inside
the home network or a VPN.

The browser plays the sound too, from the first key or click on: browsers allow
no sound before that. It arrives as it is (44,100 Hz, stereo, 176 KB a second),
nothing is sent while Windows is silent. Without a sound device on the Pi, or
with `SDL_AUDIODRIVER=dummy`, only the browser plays.

Only the changed parts of the picture are sent, by a thread of its own
(`tools/host_kms/web.h`). Windows never waits for the network: pictures the
browser has no room for are left out. What has few colours arrives as it is.
Moving parts with many colours, such as a game, are sent as JPEG, and pixel for
pixel once they stand still. On a slow network JPEG gets coarser by itself.
`NEO98_KMS_WEB_QUALITY` is the best quality it may have (1 to 100, normally 85);
0 sends every pixel as it is.

A picture of a game with 800 x 600 pixels is 100 KB as JPEG and takes a Pi Zero
2 W 16 ms; exact it is 1 MB and takes 230 ms. Two cores pack a half each, or
the packing would miss every other picture. The GPU copies its picture for the
browser while the game goes on. In the first level of Wonderland, over the
Pi's WLAN, Chrome shows 32 to 36 pictures a second at 2.5 MB a second, and that
is nearly every one the game draws. Without a browser it draws 55 to 60: what
slows it down is not the processor but the memory all cores share, which every
picture for the browser passes four times.
