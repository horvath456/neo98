# Neo98 on a Raspberry Pi

Experimental. Neo98 builds from source on a Raspberry Pi 4 or 5 with the
**64-bit** Raspberry Pi OS. The target is called `linux-arm64`; other ARM64
computers with Linux can use it too.

It was tested on a Raspberry Pi 5 with Debian 12, and on Debian 13 for ARM64 in a
virtual machine. What that leaves open is under
[What is not tested](#what-is-not-tested). For a small board such as the
Raspberry Pi Zero 2 W, which a PC builds for, see [LINUX-ARM64.md](LINUX-ARM64.md).

## What you need

- A Raspberry Pi 4 or 5. 4 GB of memory or more is a good idea: the compiler
  needs up to 1 GB for each file it works on.
- The 64-bit Raspberry Pi OS with the desktop. `getconf LONG_BIT` must say `64`:
  a 32-bit system may run on a 64-bit kernel, and `uname -m` does not tell.
- About 10 GB of free space, and a Windows 98 CD image with its product key
  ([README](../README.md#getting-started)).

## Building

```sh
sudo apt install git make patch clang llvm lld libsdl2-dev libgtk-3-dev cmake \
    ninja-build python3-venv pkg-config zlib1g-dev xwayland \
    libdrm-dev libinput-dev libudev-dev libjpeg-dev \
    libvulkan-dev libshaderc-dev glslang-tools mesa-vulkan-drivers \
    qemu-system-x86 mtools cabextract tesseract-ocr curl
git clone https://github.com/horvath456/neo98.git
cd neo98
python3 neo98.py build
```

The first build compiles FEX, Unicorn and DOSBox Pure and takes long on a
Raspberry Pi. With 4 GB of memory or less, let it do less at a time:

```sh
NEO98_FEX_JOBS=2 NEO98_NATIVE_JOBS=2 python3 neo98.py build
```

### Debian 12

The packages of Debian 12 (bookworm) need two more steps. Its clang is too old:
install `clang-19 llvm-19 lld-19 libclang-rt-19-dev` in place of `clang llvm lld`
and name the folder when you build. Its shaderc library does not load, which
leaves Direct3D without pixel and vertex shaders; build one that does:

```sh
export NEO98_LLVM_BIN=/usr/lib/llvm-19/bin
python3 tools/build_shaderc.py
python3 neo98.py build
```

The first build took 13 minutes on a Raspberry Pi 5 with 8 GB.

### Windows

Then install Windows and start it:

```sh
python3 neo98.py setup --iso '/path/to/Windows 98 Second Edition.iso'
python3 neo98.py run
```

Windows Setup runs in QEMU, which has to translate all of it. If two hours are
not enough, give it more with `--setup-timeout SECONDS`, or install Windows on
a faster computer and copy its folder `build/win98-c` to the same place on the
Raspberry Pi.

`--gpu none` leaves out 3D graphics. Everything else in
[BUILDING.md](BUILDING.md) about running from the command line holds here too.

## Without a desktop

`build/native-app/neo98-kms` shows Neo98 on the whole screen from a text console,
with no desktop running; it takes the options of `neo98-host`. Where a television
prefers a mode of less than 50 Hz, such as 3840x2160 at 30 Hz, it takes the one
the system is configured for, or the largest of 50 Hz or more.
`NEO98_KMS_MODE=1280x720` chooses another, the fastest of that size;
`NEO98_KMS_MODE=800x600@60` the one nearest to 60 Hz. `NEO98_KMS_LOOP_STATS=1` prints how
many pictures a game finishes in a second. Ctrl+Alt+Backspace ends it.

## How it works

The Raspberry Pi gets the window, the menus, the sound and the Vulkan graphics
of the Linux version, and the engines of the Mac version: FEX translates 32-bit
programs to ARM64, Unicorn runs 16-bit ones. `tools/native_app.py` keeps the two
questions apart: `linux_host()` is about the system around Neo98, `native_x64()`
about a processor that runs x86 code itself.

Direct3D, OpenGL and Glide draw on the Pi's GPU through Mesa's V3DV driver. It
has no 32-bit depth buffer with a stencil, so `tools/host_vulkan.cpp` takes a
24-bit one there. `NEO98_VULKAN_DEPTH=24` does the same on another computer.

What the FEX provider (`tools/host_fex_cpu.cpp`) needs of the system is in
`tools/host_fex_platform.h`:

- **Guest memory at two addresses.** Translated code sees a page with the
  rights of the guest, Neo98 sees it writable. macOS maps pages a second time
  with `mach_vm_remap`. Linux does that only for pages of a file, so the pages
  of a process are a file in memory, and pages shared with the host become one
  when a process first maps them.
- **The size of a page.** 4 KiB on a Raspberry Pi 4, 16 KiB with the standard
  kernel of a Raspberry Pi 5, as on a Mac. Nothing in the build depends on it.
- **What the processor can do.** The build is plain ARMv8.0. What more there is,
  such as the atomic instructions of the Raspberry Pi 5, is found when a program
  starts. `NEO98_FEX_HOST=cortex-a72` (Raspberry Pi 4) or `cortex-a76`
  (Raspberry Pi 5) makes a larger processor translate for the smaller one.

FEX itself is built as a library, without its own programs
(`fex/patches/0019-linux-host.patch`).

## There is no package

`python3 neo98.py app` refuses on ARM64. The Linux package carries shaderc,
whose Apache 2.0 license does not go with version 2 of the GPL, and Unicorn is
limited to that version. On x64 there is no Unicorn in the package
([THIRD_PARTY.md](../THIRD_PARTY.md)). Building for yourself is not affected.

## Saved states

Windows and DOS programs can be saved and loaded. A saved state holds the frames
of Neo98's own functions; the calls in them where that can happen were reviewed
for ARM64 with LLVM 18 and 19 (`arm64=` in `src/state_rules/frames.linux.calls`).
Neo98 is built with a signed `char` there (`-fsigned-char`), as on the other
platforms: a state tells text from bytes by it.

Tested with pages of 4 KiB, and on a Raspberry Pi 5 with its 16 KiB ones. Keep a
copy of drive C: and of saves you care about all the same.

## Memory

A small Windows program costs about 5 MB. Where Linux gives programs transparent
huge pages without being asked (`always` in
`/sys/kernel/mm/transparent_hugepage/enabled`) it takes up to 19 MB. If memory is
short, `echo madvise | sudo tee /sys/kernel/mm/transparent_hugepage/enabled`
changes that until the next start.

## ARM64 programs

Windows programs built for ARM64, which the Mac version runs, do not run here;
Neo98 on Linux runs x86 programs only.

## Wayland

Neo98 opens an X11 window, on a Wayland desktop through Xwayland. Its own Wayland
window (`SDL_VIDEODRIVER=wayland`) needs an SDL with Wayland. RetroPie puts an SDL
without it in place of Debian's: there it ends with "wayland not available".

## What is tested

On a Raspberry Pi 5 (8 GB, Debian 12, kernel 6.12 with pages of 16 KiB, Mesa
24.2) and on Debian 13 for ARM64 in a virtual machine with pages of 4 KiB, both
with Windows 98 SE installed: Windows and DOS programs, sound, printing, saved
states, Direct3D, the 3dfx card of DOS programs, and the X11, Wayland and console
hosts. OpenGL and Glide have no test of their own. The graphics ran on the GPU of the Raspberry Pi and on Mesa's software driver in the
virtual machine. The console host ran on a television.

The tests of what only macOS or an x64 processor has skip themselves, and so do
those that need games, discs or tools that are not there. A few hold only under
conditions of their own:

- `tools/test_media_center_host.py` wants 57 pictures a second and so a screen of
  60 Hz. A television at 3840x2160 and 30 Hz shows 30.
- `tools/test_linux_wayland.py` and its companions need an SDL with Wayland (above).
- `tools/test_d3d_demo_guest.py` passes on the GPU of the Raspberry Pi 5 and not with
  Mesa's software driver in the virtual machine: about 200 pixels of the floor
  differ between the two Direct3D devices, where it allows 33.

The tests of the engines (`tools/test_cpu_*.py`, `tools/test_fex_*.py`,
`tools/test_x87_precision.py`) also ran under QEMU's Cortex-A72 with a 4 KiB
kernel and its Cortex-A76 with a 16 KiB one.

## What is not tested

- A real Raspberry Pi 4.
- The Raspberry Pi OS itself: the Raspberry Pi 5 ran RetroPie on Debian 12.
- `setup` without QEMU, which is minutes on the other platforms: it is off here,
  and Windows Setup runs in QEMU.
