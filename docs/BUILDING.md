# Building Neo98

Everything goes through one script, `neo98.py`, in the top folder of the
repository. It fetches the dependencies, builds the app and runs it.

## macOS

You need a Mac with Apple Silicon, the Xcode Command Line Tools
(`xcode-select --install`) and a few packages from [Homebrew](https://brew.sh):

```sh
brew install llvm lld cmake ninja pkg-config sdl2
```

Then, from the repository folder:

```sh
python3 neo98.py app    # build/Neo98.app
python3 neo98.py dmg    # build/Neo98.dmg, the disk image for the releases
```

The first build downloads FEX, Unicorn, DOSBox Pure and a few smaller
libraries at pinned versions, checks their hashes and compiles them. That
takes a while. Later builds only recompile what changed.

Release builds leave Media Center out. Set `NEO98_WITH_HOST_MEDIA=1` to add
it to your own builds. Media Center plays music and videos through Kodi if
Kodi is installed on the Mac.

## Installing Windows without the app

The app has its setup assistant. When you work from the command line, the
same installation runs with:

```sh
brew install qemu mtools cabextract tesseract
python3 neo98.py setup --iso '/path/to/Windows 98 Second Edition.iso'
```

Setup asks for the product key without showing it, installs Windows in the
background and puts drive C: in `build/win98-c`. To use a Windows folder
somewhere else, set `NEO98_WIN98_ROOT` to it.

### Simplified Chinese Windows 98 SE (experimental)

The Simplified Chinese Full CD with `LANG=CN`, `ProductType=9` and version
`4,10,0,2222` can start Explorer from an imported drive C: on Apple Silicon.
Use a host built from this checkout. An older installed app still has its
original language checks and runtime.

If you already used `--disk-only`, give setup the same ISO again without the
flag. It reuses the completed installation and keeps the raw disk. On a Mac
with Neo98 installed, you can use its bundled setup tools.

```sh
NEO98_TOOLKIT=/Applications/Neo98.app/Contents/Resources/toolkit \
  python3 neo98.py setup --iso '/path/to/Windows 98 SE Simplified Chinese.iso'
NEO98_CPU=unicorn python3 neo98.py run --desktop 800x600
```

Omit the first line if the setup tools are already on your PATH. For a new
installation, enter the product key at the hidden prompt. Setup uses locale
0804, a US keyboard and China time. Detection of the four wizard pages and the
invalid-key message was tested at 640x480 on the bundled Cirrus display.

The Mac stores Chinese file names in Unicode. The volume index preserves
CP936 names and FAT aliases. Setup also extracts CP_866.NLS from the same CD
for the host. Explorer runs its per-user setup on the first launch, so the
taskbar can take a minute to appear.

On macOS, select a Simplified Chinese input source such as Pinyin in the Mac
input menu, then click in Notepad or WordPad. The Mac handles composition
and candidate selection. Neo98 delivers committed text to Windows EDIT
and RichEdit controls. The Windows keyboard layout stays US and setup
disables the `internat.exe` Run entry in its journal. The Chinese IMM32
provider reports no guest input context, so programs that require a Windows
IME or draw their own input fields may not accept this input. Use characters
that CP936 can represent when saving ANSI text. Clipboard text converts
between that code page and the Mac's Unicode pasteboard.

The desktop uses the installed SIMSUN.TTF bitmap strikes at their native
sizes. At other sizes the macOS host rasterizes outlines from the same file
in cells of 8 to 96 pixels. Custom font engines, character sorting and
advanced formatting still need testing.

Use `--disk-only` to stop after installation in QEMU. Keep the raw disk under
`build/setup-win98/<id>/disk.raw`, drive C: and its snapshot private. They
contain the Windows registry. The ID is the first 16 hex digits of the ISO's
SHA-256. Use `--reset` only to discard an unfinished installation for this ISO.
Run `python3 tools/test_cp936.py` to check the setup snapshot's code page,
Chinese names, string conversions, editing and font rendering. With a built
macOS host, run `python3 tools/test_cp936_host.py` for the end-to-end
Notepad and WordPad tests. They use a temporary copy of the setup snapshot,
a private pasteboard and synthetic SDL composition and commit events. The
onscreen candidate window and physical keyboard need a manual check.

#### Simplified Chinese limitations

- The tested medium is a Simplified Chinese Windows 98 SE Full CD with
  `ProductType=9`. The validator requires matching critical files. Other
  SKUs, Traditional Chinese and other Windows releases are outside this profile.
  The setup wizard uses exact bitmap labels at 640 × 480. A different
  display configuration or changed labels may stall unattended setup.
- **System Properties fails to open.** Right-click My Computer and choose
  Properties, or run `RUNDLL32.EXE shell32.dll,Control_RunDLL SYSDM.CPL`.
  Explorer launches the command. The Chinese `SYSDM.CPL` imports the 16-bit
  `IMM.DLL`, which requests a private heap through KERNEL ordinal 208.
  Neo98 returns allocation failure. The loader logs `handle=0000 error=20`
  and closes the applet before it can show a dialog.
- Host input covers standard text controls. Windows IMEs such as Intelligent
  ABC and programs that require a guest IME context remain unsupported.
  Characters outside CP936 can be lost in ANSI programs. The tests inject
  composition events and cannot verify the physical Mac input source.
- The tested path used Apple Silicon, Unicorn and an 800 × 600 desktop.
  Linux, FEX, save states and third-party programs need separate testing.
  Tests ran offline. The Chinese profile leaves the network setting alone.
  A host started with `--offline` starts disconnected. To reconnect during
  that session on a Mac, select **Network → Internet connected**.

## Running from the command line

```sh
python3 neo98.py run                                # the Windows desktop
python3 neo98.py run --app mspaint                  # Paint
python3 neo98.py run --exe 'C:\WINDOWS\NOTEPAD.EXE' # any program by its Windows path
python3 neo98.py run --seamless                     # every program in its own Mac window
python3 neo98.py run --drive 'D=/path/to/folder' --cdrom /path/to/game.iso
```

`run` builds first when something changed; add `--no-build` to skip that.
Windows programs run on FEX by default. `NEO98_CPU=unicorn` switches to the
Unicorn backend, which is slower but handy for comparing behavior. 16-bit
programs always use Unicorn.

The keys type what the layout of your keyboard says: Neo98 takes German, US
English, Spanish or Latin American from your desktop session, or from the
system's keyboard settings, and `NEO98_KEYMAP=DE`, `US`, `ES` or `LA` chooses
one yourself. [KEYBOARD-MAP.md](KEYBOARD-MAP.md) explains the details.

The menu bar and the setup assistant on the Mac are in Spanish when Spanish is the first language of
the Mac, else in English. `NEO98_LANGUAGE=en` or `es` chooses one yourself.
The texts are in `tools/host_text_mac.h`.

Programs that write to drive C: really change it. When you experiment, point
`--drive-c` at a copy.

Windows starts with the date and time of your computer. When you set the
clock in Windows, Neo98 remembers how far it is from your computer's clock, in
the file `win98-c.clock` next to drive C:, and Windows has that date again at
the next start. To go back to your computer's time, delete that file or start
once with `--host-clock`.

## Tests

The tests live in `tools/` as `test_*.py` files, and each one can run on its
own:

```sh
python3 tools/test_release_smoke.py --source build/win98-c --program NOTEPAD.EXE
```

`python3 tools/test_public.py` runs every test that needs no Windows
installation, a few at a time, and prints one table. This is what CI runs on
Linux x64 and macOS. Tests that need drive C: are listed as NEEDS-WIN98
instead of failing. `tools/public_tests.json` lists the tests known to fail on
each platform; the run fails only on other failures.

Tests that start Windows programs need an installed Windows in
`build/win98-c` (or the folder in `NEO98_WIN98_ROOT`). They work on a private
copy of it and keep the sound off.

The copy comes from a snapshot of the state setup left, `win98-c.setup`
beside the folder, with a manifest of every file that tells when a test
wrote into it (`tools/win98_c.py`). A drive C: that setup did not make on
this machine, such as a copy of another installation, gets its snapshot
with `python3 tools/win98_c.py --snapshot FOLDER`, and `NEO98_WIN98_ROOT=FOLDER`
then runs the tests against it. A folder whose name ends in `.setup`, given
with `NEO98_WIN98_PRISTINE=1`, is taken as the snapshot itself; its manifest
is written when a test first uses it.

The tests also run over a drive of Windows 95 OSR2, which shares most of
its programs and DLLs with Windows 98. Where the two differ, a test reads
the version of the drive's KERNEL32.DLL (`win98_c.kernel_version`) and
expects that version's content, as measured in it or read from its files:
Windows 95's Start menu is a popup menu of USER (`win98_c.start_menu_class`),
its desktop has other icons, its SYSTEM.INI the cells of Courier New for
MS-DOS windows, its Explorer starts the Welcome box at every logon unless
the user turned it off (`test_support.welcome_off`). A test whose subject
Windows 95 does not have (System Information, Lucida Console,
DirectSoundCapture, the upgrade step of MSPRINT.DLL) skips and says why.

The native tests compile the sources of `src/` into a runner of their own,
or link the sanitized runtime objects of `tools/native_app.py`, as the
hosts are built (`NEO98_RUNTIME_CONTENT`): the runner reads the tables of
KERNEL32, USER and GDI out of drive C: when it starts and takes Fixedsys
out of its VGAFIX.FON (`tools/runner_windows.py`,
`tools/runner_windows_data.h`), so a public checkout builds and runs them
with only `NEO98_WIN98_ROOT`. A runner whose guest reads the registry also
reads the drive's hives, as the hosts do. `runner_windows.build` links a
test's own sources against those objects; a source the test changes or
includes itself takes the place of its object. Built this way, GDI gives a
new DC and USER its system font out of the catalogue of installed fonts,
which an application fills when it starts: a runner that makes a DC or
starts USER before any program reads the fonts first
(`tools/runner_windows_fonts.h`). The headless probe that tests of programs
start (`tools/probe_application.cpp`, `native_app.build_fast`) is built the
same way: it mounts drive C:, reads the tables out of it and starts the
registry from its hives, as the hosts do.

A few tests build their Windows or DOS fixtures with the MinGW cross compiler
(`i686-w64-mingw32-gcc`) or with `nasm`, and skip without them. On macOS:
`brew install mingw-w64 nasm`; on Ubuntu: `sudo apt install gcc-mingw-w64-i686 nasm`.

## Checks before every commit

`tools/check_release.py` checks that every tracked file may be published:
no product keys, issue numbers, addresses or other provenance notes about
Windows binaries, private tools or evidence files, broken document links or
untranslated prose. CI runs it on every push and pull request. Run it before
each commit with the hook in `.githooks`, once per checkout:

```sh
git config core.hooksPath .githooks
```

The hook checks only the staged changes; `python3 tools/check_release.py`
checks the whole tree. A finding names the file and the rule, never the
matched text.

## Linux

The Linux version is experimental. It runs the x86 code of Windows programs
directly on the processor, so it needs a 64-bit x86 PC and a kernel with
Syscall User Dispatch (Linux 5.11 or newer). It has been tested on Ubuntu
24.04.

On Ubuntu:

```sh
sudo apt install git make clang-18 llvm-18 lld-18 libsdl2-dev libgtk-3-dev \
    cmake python3-venv pkg-config zlib1g-dev xwayland \
    qemu-system-x86 mtools cabextract tesseract-ocr
export NEO98_LLVM_BIN=/usr/lib/llvm-18/bin
python3 neo98.py setup --iso '/path/to/Windows 98 Second Edition.iso'
python3 neo98.py run --gpu none
```

The window uses GTK and SDL 2 under X11 or XWayland.

Native Wayland output (`SDL_VIDEODRIVER=wayland`) remains a deprecated
choice. Its tests, `tools/test_linux_wayland.py` and
`tools/test_linux_wayland_trails.py`, need a Wayland session;
`tools/weston_session.py` gives them one without a desktop: Weston, drawing
into the X server of `DISPLAY`, whose pointer (moved with XTEST) and
keyboard are Weston's. With `--fetch`, a Debian or Ubuntu system without
Weston gets it and the libraries it lacks unpacked into `build/weston`,
without root:

```sh
xvfb-run -a -s "-screen 0 1280x1024x24" python3 tools/weston_session.py --fetch -- \
    build/analysis-venv/bin/python tools/test_linux_wayland_trails.py
```

`--gpu none` leaves out 3D graphics. For 3D, install the Vulkan packages as
well and drop `--gpu none`; Vulkan is the default on Linux:

```sh
sudo apt install libvulkan-dev libshaderc-dev glslang-tools mesa-vulkan-drivers
python3 neo98.py run
```

`python3 neo98.py app --target linux-x64` packs everything into
`build/Neo98.AppDir`, including shaderc, which the Vulkan renderer uses to
compile shaders while a game runs. Start it with `build/Neo98.AppDir/AppRun`,
or run `AppRun --install-launcher` once to add Neo98 to your desktop's app
list. The package needs the same or a newer glibc than the machine that
built it.

The release is built on Ubuntu 22.04, so that it starts there and on
everything newer. That Ubuntu has no shaderc package and an SDL older than
the hosts need: `python3 tools/build_shaderc.py` and
`python3 tools/build_sdl2.py` build both from their pinned sources into
`build/toolchain/usr`, and the build uses that SDL when
`build/toolchain/usr/bin` is first on `PATH`
(`.github/workflows/release.yml` has the packages to install).

shaderc is licensed under Apache 2.0, which works with the GPL version 3 but
not with version 2. The Linux version contains no Unicorn, the only part of
Neo98 that is limited to the GPL version 2, so a Linux package with shaderc
is distributed under the GPL version 3. The Mac app contains Unicorn and
stays under version 2. Neo98's own license, GPL-2.0-or-later, allows both.

## Making a release

`python3 tools/export_release.py DESTINATION` copies the public source tree
into an empty folder and refuses to finish if it finds private paths,
product keys or files that don't belong in the repository.

`python3 tools/make_release_assets.py` builds everything that goes on a
GitHub release: `Neo98.dmg`, the Neo98 source archive, the source archives
of the GPL components in the app (Unicorn, DOSBox Pure and the FreeDOS boot
sector) and `SHA256SUMS`. The GitHub workflow in `.github/workflows` does
the same when a `v*` tag is pushed.

The Mac app names the oldest macOS it starts on by its own files
(`tools/mac_app.py`, `app_minimum`): the libraries of Homebrew are made for
the macOS of the machine that builds it, so an app you build yourself needs
your macOS or a newer one. A release is only built if that is the version in
`README.md` (`tools/test_mac_app_minimum_host.py`).

The workflow sets `NEO98_RELEASE_VERSION` to the tag. With it the packages
know their version and update themselves ([UPDATES.md](UPDATES.md)), and the
release gets a `latest.json`, by which installed copies find it. They do so
from the moment the draft is published. Without the variable a package never
looks for updates. To try an update before a release, start the workflow by
hand twice, with the versions 0.0.1 and 0.0.2: it signs and notarizes both
and publishes nothing.

Releases carry a setup toolkit, built by `python3 tools/setup_toolkit.py`:
QEMU (only `qemu-system-i386`), mtools, cabextract, Tesseract and Python,
with every library they need. With it a downloaded release installs Windows
from an ISO without Homebrew, apt or the Xcode tools. Building the toolkit
needs `ninja`, `pkg-config`, GLib, pixman and Tesseract (macOS: `brew install
ninja pkg-config glib pixman tesseract`; Ubuntu: `sudo apt install ninja-build
pkg-config libglib2.0-dev libpixman-1-dev tesseract-ocr patchelf`).

For a Linux release, run `python3 tools/make_release_assets.py --no-sources`,
or `python3 tools/linux_app.py --release` for the package alone. Both release
scripts leave Media Center out, even when `NEO98_WITH_HOST_MEDIA=1` is set.

Without further settings the app is signed ad hoc, which is enough on your
own Mac. A release for other people is signed with a Developer ID
certificate and notarized by Apple:

```sh
xcrun notarytool store-credentials neo98-notary   # once, with an App Store Connect API key
NEO98_SIGN_IDENTITY='Developer ID Application: Your Name (TEAMID)' \
    python3 tools/make_release_assets.py --notarize neo98-notary
```

The script signs the app with the hardened runtime and the entitlements in
`tools/arm64_hypervisor.entitlements` (Hypervisor.framework, the camera and
the microphone), has Apple notarize it, and does the same for the disk image.
