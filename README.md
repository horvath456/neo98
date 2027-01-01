<p align="center"><img src="docs/images/icon.png" width="128" alt="Neo98 icon"></p>

<h1 align="center">Neo98</h1>

<p align="center">Windows 98 programs and games on your Mac, on Linux and on Windows 11 ARM64.</p>

<p align="center"><a href="https://github.com/horvath456/neo98/releases/latest"><b>Download</b></a> · <a href="#getting-started">Getting started</a> · <a href="#building-from-source">Building from source</a></p>

![Paint, Explorer, Notepad and the Windows 98 taskbar on a Mac desktop in seamless mode](docs/images/seamless.png)

Neo98 brings the software of the late 90s back to your computer. You install your old Windows 98 CD once. After that, Explorer, Paint and the games you played back then start with a double-click, right next to your other apps.

## Features

- **No virtual PC.** Neo98 brings its own implementation of the core of Windows. On the Mac and on Windows 11 ARM64 it translates each program's x86 code while it runs; on a Linux PC the code runs directly on the processor.
- **The real Windows 98.** Explorer, the Start menu, the dialogs and the system programs come from your own CD and run unchanged, so everything looks and behaves the way you remember it.
- **Seamless mode.** The Windows desktop steps aside and every program gets its own window on your Mac, Linux or Windows desktop. Or keep the whole Windows desktop in one window, or in fullscreen.
- **3D games** that use Direct3D 5 to 9, DirectDraw, OpenGL or 3dfx Glide.
- **DOS games and programs**, through DOSBox Pure, with a modem or a network card to [reach the internet](docs/DOS-NETWORK.md).
- **Save states.** Game machines give a game its own window and its own copy of its files, and let you save the game's state at any moment and continue later.
- **At home on your desktop.** Open `.exe` files and CD images from Finder or your file manager, copy and paste between Windows and your other apps, and use any folder as drive D:.
- **Sound, game controllers, the microphone and the [internet](docs/NETWORK-AND-FILES.md)** for Windows programs.
- **Easy setup.** Choose your CD image and type in your product key; Neo98 installs Windows by itself in a few minutes.

On Linux it looks like this, with the desktop in a window, in seamless mode and in a game:

<table>
<tr>
<td width="33%"><img src="docs/images/linux-desktop-apps.gif" alt="Neo98 on Linux: drawing in Windows 98 Paint next to Notepad on the Windows 98 desktop"></td>
<td width="33%"><img src="docs/images/linux-seamless.gif" alt="Windows 98 Notepad and Calculator as separate windows on a Linux desktop in seamless mode, adding 2 and 3"></td>
<td width="33%"><img src="docs/images/linux-wonderland.gif" alt="Playing the 3D game Wonderland in Neo98 on Linux"></td>
</tr>
</table>

The project is young. Plenty of programs already work, some don't yet. If you run into one that doesn't, please [let me know](#when-something-doesnt-work).

## Getting started

You need:

- A Mac with macOS 15 or later, best with Apple Silicon (M1 or newer; [Intel Macs](#on-an-intel-mac) work too, but slower), a 64-bit x86 PC with Linux 5.11 or newer and a desktop with X11 or XWayland (tested on Ubuntu 24.04; 3D games need a Vulkan driver), or a Windows 11 ARM64 PC
- A Windows 98 Second Edition CD image in English, German, Spanish, French or Russian. It has to be the full version, not the upgrade. An `.iso` file works, and so does an `.iso` inside a `.zip` or `.7z` archive.
- The product key that came with your copy of Windows
- About 2 GB of free disk space

Neo98 contains no Microsoft software. Setup takes everything it needs from your CD image. Everything else comes with the download.

### On the Mac

**1. Install Neo98.** Download `Neo98.dmg` (on an Intel Mac `Neo98-Intel.dmg`) from the [latest release](https://github.com/horvath456/neo98/releases/latest), open it and drag Neo98 into your Applications folder.

**2. Open Neo98.** The first time, macOS asks whether you really want to open an app from the internet. Click **Open**.

**3. Install Windows 98.** The setup assistant appears. Choose your CD image, type in your product key and click **Install**.

<p align="center"><img src="docs/images/setup.png" width="560" alt="The setup assistant asks for the Windows 98 CD image, the product key and the install location"></p>

**4. Wait a few minutes.** Neo98 installs Windows by itself, from the files on your CD and with Windows' own Setup engine. There are no questions and no restarts, and the window shows how far it is. It takes about four minutes on a Mac with an M1.

<p align="center"><img src="docs/images/setup-progress.png" width="560" alt="The setup assistant installs Windows 98 and shows 42 percent"></p>

When Setup is done, the Windows 98 desktop appears. From now on, Neo98 starts right there.

If this way of installing fails, Neo98 runs the whole Windows Setup of your CD in a virtual machine instead (not with the Russian CD). It needs no help from you either, but takes about 20 minutes and restarts a few times. Start Neo98 with `--setup-qemu` to choose this way yourself.

**Do you still have the Windows of an old PC?** Copy its whole drive C: into a folder on the Mac and choose that folder with **Use existing installation…** in the setup assistant. Neo98 makes its own copy and starts Windows from it, with your programs, files and desktop. The folder itself stays as it is, and you need no CD image and no product key.

### On an Intel Mac

`Neo98-Intel.dmg` is new in version 0.2.46 and only for Macs with an Intel processor. On a Mac with an M1 or newer take `Neo98.dmg`: the Intel app would start there too, but it is much slower, and macOS 28 will no longer open it. It does the same as the app for Apple Silicon, with these differences:

- Windows programs run slower, because they need another engine (Unicorn) there. Everyday programs and older games are fine; demanding 3D games are not.
- The installation of Windows can take 15 minutes instead of four.
- The state of a Windows game cannot be saved. DOS games can.

### On Linux

Download `Neo98-x86_64.AppImage` from the [latest release](https://github.com/horvath456/neo98/releases/latest), make it executable and start it:

```sh
chmod +x Neo98-x86_64.AppImage
./Neo98-x86_64.AppImage                    # opens the setup the first time
./Neo98-x86_64.AppImage --install-launcher # optional: adds Neo98 to your app menu
```

The same package is there as `Neo98-linux-x64.tar.gz`, for a system without FUSE: unpack it and start `NEO98.AppDir/AppRun`.

Setup is the same as on the Mac: choose your CD image, type in your product key, and Windows installs itself, in about two minutes. `--setup-qemu` installs it in a virtual machine (QEMU) instead. The package runs on Ubuntu 22.04 and anything newer (glibc 2.35 or later).

<p align="center"><img src="docs/images/linux-desktop.png" width="560" alt="Windows 98 Notepad and Paint inside the Neo98 window on Linux, with its GTK menu bar"></p>

### On Windows 11 ARM64

There is no Windows download yet. Build Neo98 from source as [docs/BUILDING.md](docs/BUILDING.md) describes, then install Windows 98 from your CD image:

```bat
C:\msys64\clangarm64\bin\python.exe neo98.py setup --iso "C:\path\to\Windows 98 Second Edition.iso"
C:\msys64\clangarm64\bin\python.exe neo98.py run
```

Setup asks for the product key and installs Windows into `build\win98-c`. After that, `neo98.py run` starts Explorer, and so does opening `build\native-app\neo98-host.exe`. The commands are in the **Machine** menu of the Neo98 window. Drive C: is the folder `build\win98-c`: copy an installer into it, or use **Machine → Mount ISO or CUE as CD-ROM…** while Windows 98 is running. F11 switches fullscreen, and Ctrl+Shift+M pauses the machine. Windows 98 still runs x86 programs, and System Properties shows the processor vendor and name this PC reports for itself.

## Using Neo98

**Starting programs.** Double-click a Windows program in Finder, or choose **File → Open program…** in Neo98. The Start menu works too, just like on a real PC.

**Your files.** Drive C: is an ordinary folder: `Neo98/C` in your home folder on the Mac, and `build\win98-c` in a Windows build from source. Copy programs and files into it with Finder or File Explorer. **Machine → Choose drive D:…** turns any folder into drive D:, and shared folders of other computers are in the Network Neighborhood. [docs/NETWORK-AND-FILES.md](docs/NETWORK-AND-FILES.md) says more about files and about what works over the network.

**CDs.** Many games want their CD in the drive. Choose **Machine → Mount ISO, CUE, NRG or folder as CD-ROM…**, or double-click the CD image in Finder. On Windows the same menu mounts an `.iso` file, a `.cue` sheet, an `.nrg` image, or a folder, and **Eject CD-ROM** takes the disc out. The guest keeps running. A game with SafeDisc copy protection needs a BIN/CUE image of its original disc ([docs/COPY-PROTECTION.md](docs/COPY-PROTECTION.md)). On a Mac, the music tracks of a CD in a real drive play as well.

**Music.** Games and MIDI files play their music with simple built-in tones. For real instruments, choose **Machine → MIDI instruments → Included SoundFont**. It works at once, also for music that is playing. **Choose SoundFont…** takes a file of your own (an `.sf2` file, such as the ones for the Sound Blaster AWE32 and AWE64). [docs/MIDI-SOUNDFONTS.md](docs/MIDI-SOUNDFONTS.md) has the details. A DOS game can also have a SoundFont of its own, or a Roland MT-32 or SC-55 if you have their ROM files: [docs/DOS-MIDI.md](docs/DOS-MIDI.md) shows how.

**Seamless mode.** **View → Seamless** hides the Windows desktop and puts every program in its own window.

**Full screen.** **View → Fullscreen** (Control-Command-F) fills the whole screen, up to the camera housing of a MacBook. The menu bar and the Dock stay hidden there, so the top and the bottom of the Windows desktop can be clicked; Control-Shift-M shows the menu bar and hides it again. If the notch covers something you need, **View → Keep full screen below the notch** leaves the strip beside it black and makes the Windows desktop that much lower. If the text is too small there, choose a smaller screen area with the shape of your screen in Display Properties, on the Settings page: 1152 by 744 instead of 1728 by 1117, for example.

**3D graphics.** Display Properties (right-click the desktop, **Properties**) has the page **3D Tools**: a sharper texture filter for Direct3D and OpenGL, the resolution and smooth edges of 3dfx Glide games, the brightness of the screen and the frame rate in the title of the window. A game that has trouble with shaders can be shown a graphics card without them. The page **3D Info** names the graphics card and what programs find on it.

**Refresh rate.** Windows runs at 60 Hz, as games of the time expect. If your monitor shows more, **View → Refresh rate** lets games use it. Set it back to 60 for a game that then runs too fast.

**Game machines.** When you open a game from Finder, Neo98 asks whether to run it normally or in a game machine. A game machine has its own window and keeps the game's files, settings and saves apart from your other programs. **Machine → Save state** (Shift-Command-S) freezes the game exactly where it is, and you can continue from there later.

**Keyboard layout.** The keys type what they do on your own system. To add a language or choose another layout, open **Keyboard** in the Control Panel of Windows and use the **Language** page; left Alt and Shift then switch between them. If Windows was installed with Neo98 0.2.45 or older and your keyboard types the wrong characters, add its language there once. [docs/KEYBOARD-MAP.md](docs/KEYBOARD-MAP.md) has the details.

**Keys your keyboard lacks.** **Machine → Send key** presses Ctrl+Break, Pause, Insert, Scroll Lock, F11 or F12 for you.

**The mouse.** Some games capture the mouse pointer. Press Control-Option to get it back.

**On Linux** the commands are in the menu bar of the Neo98 window. Drive D: and CDs are in the **Drives** menu, and **Machine → Release mouse** gets the mouse back. Ctrl+Shift+M opens the machine menu, Ctrl+Shift+S switches seamless mode and F11 fullscreen.

**On Windows** the commands are in the **Machine** menu. **Choose drive D…** turns a folder into drive D:. **Mount ISO or CUE as CD-ROM…** and **Mount folder as CD-ROM…** insert a disc while Windows 98 is running, and **Eject CD-ROM** takes it out. F11 switches fullscreen, and Ctrl+Shift+M pauses the machine. A game that captures the mouse keeps looking past the edge of the window. Ctrl+Alt, or **Machine → Release mouse**, gives the pointer back; a click in the window takes it again.

**If Windows no longer starts properly,** for example because of a program that starts with it, choose **Machine → Restart in safe mode**. As in Windows 98 it leaves out the programs that start by themselves and the network, so you can remove the cause; the next restart is a normal one. [docs/SAFE-MODE.md](docs/SAFE-MODE.md) has the details.

**Updates.** Neo98 asks GitHub once a day whether there is a new version, downloads it and installs it the next time you start Neo98. **Check for updates…** in the Neo98 menu (on Linux in the **Help** menu) does it right away, and **Install updates automatically** below it turns it off. Nothing about you or your computer is sent. A new version sometimes cannot load saved states of game machines from the old one; Neo98 asks you first when that would happen to yours. [docs/UPDATES.md](docs/UPDATES.md) has the details.

## Games

Neo98 is tested with a collection of game demos and shareware releases from the late 90s and early 2000s. Here are a few of them:

![Star Wars: Rogue Squadron 3D, Midtown Madness, Max Payne, StarCraft, Age of Empires and Hexen II running in Neo98](docs/images/games.jpg)

## Questions

**How is this different from a virtual machine like 86Box, PCem or UTM?** Those emulate a whole PC and boot Windows on it. Neo98 runs Windows programs directly, as apps on your Mac, Linux or Windows desktop, without a virtual PC in between. That makes it fast and lets Windows programs share your desktop, clipboard and files.

**And from Wine?** Wine reimplements all of Windows from scratch and focuses on newer programs. Neo98 uses your own Windows 98, so everything from Explorer to the dialogs is the real thing from 1999, and it is made for the programs and games of that time.

**Do I need my own Windows?** Yes. Neo98 contains no Microsoft software. You need a Windows 98 SE CD image and the product key that came with it.

**Which games run?** Many, including 3D games through Direct3D, OpenGL and 3dfx Glide, and DOS games. See [Games](#games) for a few examples, and please [tell me](https://github.com/horvath456/neo98/issues) about the ones that don't work.

## When something doesn't work

Not every program runs yet, and some run with glitches. If you find one, please [open an issue](https://github.com/horvath456/neo98/issues). Say which program it is, where it came from and what happened. If Neo98 wrote a crash report, attach it; you'll find them in `~/Library/Logs/Neo98/crash-reports` on the Mac and in `~/.local/state/neo98/crash-reports` on Linux. A Windows build from source writes them to `build\crash-reports`. Please don't attach Windows files or your product key.

Some limits you should know about:

- Only the English, the German, the Spanish, the French and the Russian Windows 98 Second Edition CD can be installed for now. The German, the Spanish, the French and the Russian one are new and have seen little testing.
- Saving a game's state doesn't work in every situation yet.
- The Linux version is newer than the Mac version and has seen fewer programs so far.
- The Windows 11 ARM64 version is newer still. It is built from source, and programs compiled for Windows on ARM stay a Mac feature.
- [docs/KNOWN-GAPS.md](docs/KNOWN-GAPS.md) lists what Windows 98 SE does and Neo98 does not do yet, one line each.

## Building from source

### macOS

You need the Xcode Command Line Tools (`xcode-select --install`) and a few packages from [Homebrew](https://brew.sh):

```sh
brew install llvm lld cmake ninja pkg-config sdl2 cabextract nasm qemu mtools tesseract
git clone https://github.com/horvath456/neo98.git
cd neo98
python3 neo98.py app
```

This builds `build/Neo98.app`. The first build fetches and compiles a few dependencies, so give it some time. The app you build installs Windows with `cabextract` and `nasm`; `qemu`, `mtools` and `tesseract` are for the setup in a virtual machine.

The steps are the same on an Intel Mac. Homebrew has no ready-made packages for Intel Macs any more and compiles them itself, which takes hours the first time. If you have Anaconda, take it out of the path before the build, because its linker cannot read the current macOS SDK:

```sh
export PATH=$(echo "$PATH" | tr ':' '\n' | grep -v anaconda | paste -sd: -)
```

### Linux

On Ubuntu 24.04:

```sh
sudo apt install git make clang-18 llvm-18 lld-18 libsdl2-dev libgtk-3-dev \
    cmake python3-venv pkg-config zlib1g-dev xwayland \
    qemu-system-x86 mtools cabextract tesseract-ocr nasm \
    libvulkan-dev libshaderc-dev glslang-tools mesa-vulkan-drivers
git clone https://github.com/horvath456/neo98.git
cd neo98
export NEO98_LLVM_BIN=/usr/lib/llvm-18/bin
python3 neo98.py app --target linux-x64
build/Neo98.AppDir/AppRun
```

This builds the same package as the release, in `build/Neo98.AppDir`.

### Windows 11 ARM64

Install [MSYS2](https://www.msys2.org/) and, in the CLANGARM64 environment, the native ARM64 tools:

```bat
pacman -S mingw-w64-clang-aarch64-clang mingw-w64-clang-aarch64-cmake mingw-w64-clang-aarch64-ninja mingw-w64-clang-aarch64-python mingw-w64-clang-aarch64-sdl2-compat mingw-w64-clang-aarch64-pkgconf mingw-w64-clang-aarch64-vulkan-headers mingw-w64-clang-aarch64-vulkan-loader mingw-w64-clang-aarch64-qemu mingw-w64-clang-aarch64-cabextract mingw-w64-clang-aarch64-tesseract-ocr mingw-w64-ucrt-x86_64-mtools git
```

Then, from the repository folder, with the CLANGARM64 `python` rather than an emulated x64 one:

```bat
C:\msys64\clangarm64\bin\python.exe neo98.py setup --iso "C:\path\to\Windows 98 Second Edition.iso"
C:\msys64\clangarm64\bin\python.exe neo98.py run
```

### Raspberry Pi

Neo98 also builds on a Raspberry Pi 4 or 5 with the 64-bit Raspberry Pi OS. There is no ready-made package yet: [docs/RASPBERRY-PI.md](docs/RASPBERRY-PI.md) has the steps.

[docs/BUILDING.md](docs/BUILDING.md) has the details, including running Neo98 from the command line. [ARCHITECTURE.md](ARCHITECTURE.md) explains how Neo98 works inside, and [docs/ARM64-APPS.md](docs/ARM64-APPS.md) shows how to write native ARM64 programs for it.

## License

Neo98 is free software under the GNU General Public License, version 2 or (at your option) any later version. See [COPYING](COPYING).

Neo98 builds on the work of other open source projects; [THIRD_PARTY.md](THIRD_PARTY.md) lists them. Every release links to the source code of the GPL components inside the app.

Neo98 is an independent project and isn't affiliated with Microsoft, which owns the Windows trademark.
