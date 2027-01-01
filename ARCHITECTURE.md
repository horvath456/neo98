# How Neo98 works

A Windows 98 program needs three things: its own code in memory, the Windows
system around it, and a PC underneath. Neo98 provides all three on a Mac,
on a Linux PC and on Windows 11 ARM64, without booting Windows. This page explains the main parts and where they
live in the source.

## Loading a program

Neo98 reads the program file itself. 32-bit programs are PE files
(`src/pe32.*`), 16-bit programs are NE files (`src/ne_loader.*`). The loader
maps the program and its DLLs into a 4 GB address space laid out like
Windows 98's, applies relocations and connects the imports. Resources such as
dialogs, menus and icons are read from the same files.

## Running x86 code

On the Mac and on Windows 11 ARM64, FEX translates the program's x86 code to
ARM64 in blocks and caches the result (`tools/host_fex_cpu.cpp`). Unicorn,
which is based on QEMU, runs 16-bit code and serves as a second backend for
32-bit code.
A 64-bit Raspberry Pi uses the same two
([docs/RASPBERRY-PI.md](docs/RASPBERRY-PI.md)); what they need of the system
below is in `tools/host_fex_platform.h`.
On Linux x64 the code runs directly on the processor, 32-bit and 16-bit
alike (`tools/host_native_cpu.cpp`): Neo98 gives the program the segments
Windows 98 would, and the kernel hands back every system call and fault the
program causes. The processes take their turns at the same 32-bit addresses
there, and a change from one to the next exchanges only the pages and
segments in which the two differ (`tools/host_direct_cpu.inc`). All of them
sit behind one interface, `X86::Cpu` in
`src/x86_cpu.h`, so the rest of Neo98 doesn't care which one runs.

When a program calls a Windows function that Neo98 implements, execution
leaves the translated code and continues in C++. Guest addresses are always
32 bits wide, and no Windows handle ever exposes a pointer of the host.

The guest processor stays x86, which is the instruction set Windows 98
programs run. CPUID vendor, family, model and stepping describe that x86
processor. The vendor and processor name Windows 98 displays in System
Properties are the vendor and name the host reports for its own processor.
The CPUID brand string is that same host name.

## Which parts of Windows are Neo98's own

`src/dll_routes.h` decides this for every DLL. Neo98 has its own
implementation of KERNEL32, USER32, GDI32, ADVAPI32 and WINMM, of the 16-bit
system modules they share their state with (KERNEL, USER and GDI), and of
everything that talks to hardware on a real PC: the display driver, the
DirectDraw and DirectSound drivers, and the OpenGL and Glide drivers.

Every other DLL comes from your Windows installation and runs as ordinary x86
code, just like the program itself: the shell, the common controls and
dialogs, the C runtime, the user-mode parts of DirectX and so on. That's why
Explorer and the file dialogs look and behave exactly like on Windows 98.

Neo98 also ships no Windows data. Messages, icons, cursors, menus, code
pages and similar tables are read from `C:\WINDOWS` when Neo98 starts
(`tools/host_windows_data.h`). If a file is missing, Neo98 stops with a
message that says so.

## Processes and threads

Each Windows process gets its own address space, modules, handles and
threads. Windows threads run as fibers on a single host thread and take turns
at waits and messages (`src/fiber*`, `src/x86_threads.cpp`). This keeps the
order of events as Windows 98 programs expect it. 16-bit programs share one
task, as they did on Windows 98, and use the same windows and classes as
32-bit ones; how their records and window procedures are translated is in
[docs/WIN16-WINDOWS.md](docs/WIN16-WINDOWS.md). What a process costs the host in memory,
and what comes back when it frees something or ends, is in
[docs/HOST-MEMORY.md](docs/HOST-MEMORY.md).

## Graphics, sound and input

Everything a program draws ends up in Neo98's display driver. 2D drawing is
done in software, the way Windows 98's own display drivers did it. Direct3D,
OpenGL and Glide go to the GPU through one interface, `Gpu::Backend` in
`src/gpu_backend.h`: on the Mac through Metal (`tools/host_metal.mm`), with
Direct3D shaders translated to the Metal shading language
(`src/d3d_shader_msl.cpp`), on Linux and on Windows through Vulkan (`tools/host_vulkan.cpp`).

A picture the GPU drew stays there as long as no program reads its bytes. For
a full-screen program on Linux it then goes to the screen without a copy
through memory (`tools/vulkan_present.h`): into the X11 window, or, in
`neo98-kms`, as a buffer the display shows as it is. On Windows the same
path presents into the host window (`HostVulkan::AttachWin32`). Where the pointer, a gamma
ramp or an overlay lies over it, and where the display does not take the
buffer, the picture is read back and drawn by the CPU.
`NEO98_VULKAN_PRESENT=copy` always does that.

Sound from all programs is mixed in `src/sound*` and played through SDL. SDL
also provides the window and input. The menu bar is native: AppKit on
the Mac (`tools/host_menu.mm`), GTK on Linux (`tools/host_gtk_linux.h`),
Win32 on Windows (`tools/windows_host_ui.cpp`).

## Drives, registry and machines

Drive C: and any other hard disk is a normal folder on the host. A CD-ROM
is an ISO image, a CUE sheet with its track files, or a folder. On Windows,
Linux and the Mac the host can insert or eject that disc while Windows 98
is running. The registry
starts from the hives in `C:\WINDOWS`, and Neo98 writes changes into a
journal file next to the drive instead of rewriting the hives. Programs of
the host may write into a drive's folder while Windows runs;
[docs/HOST-DRIVES.md](docs/HOST-DRIVES.md) says how Windows sees that. A date and
time set in Windows is kept the same way, as the distance to the host's clock
in a small file next to the drive (`tools/clock_file.h`); the host's own
clock is never set.

A game machine (`tools/host_game_machine.h`) puts a private write layer over
drive C:. The game sees the normal drive, but everything it writes stays in
the game machine. Save states store a machine's memory and execution state
so a game can continue exactly where it stopped.

DOS programs run in DOSBox Pure, which Neo98 drives through its libretro
interface (`tools/host_dos_vm.cpp`). Their settings live in the usual PIF
property pages.

On the Mac, programs compiled for Windows on ARM run directly on the
processor, right next to x86 programs on the same desktop. [docs/ARM64-APPS.md](docs/ARM64-APPS.md)
explains how that works and how to build such programs. The Windows and
Linux hosts run the x86 and 16-bit programs of Windows 98.

## Finding your way around

| Folder or file | What's in it |
| --- | --- |
| `src/pe32.*`, `src/ne_loader.*` | Loading programs and DLLs |
| `src/x86_app.*`, `src/x86_modules.cpp` | Processes, modules and the dispatch of API calls |
| `src/x86_cpu*`, `tools/host_fex_cpu.cpp`, `tools/host_native_cpu.cpp` | CPU backends |
| `src/user*`, `src/gdi*`, `src/dib*` | Windows, controls, painting and text |
| `src/win98_*` | Windows 98 behavior that doesn't depend on the host |
| `src/virtual_memory.*`, `src/x86_memory.cpp` | Memory reservations and page protection |
| `src/files.*`, `src/registry*` | Drives, files and the registry |
| `tools/neo98_host.cpp`, `tools/host_*` | The Mac side and what the hosts share: window, menus, input, sound, graphics, devices |
| `tools/neo98_linux.cpp`, `tools/linux_*`, `tools/host_*_linux.h` | The Linux side |
| `tools/neo98_windows.cpp`, `tools/windows_*`, `src/win32/` | The Windows ARM64 side |
| `tools/mac_app.py`, `tools/linux_app.py`, `tools/native_app.py` | Building the host and the app |
| `sdk/` | The SDK for native ARM64 Windows programs |
| `tools/test_*.py` | Tests |

## Tests

Most tests start a real Windows program on a private copy of drive C: and
check what it does: which windows appear, what they draw, what ends up in
files and in the registry. Others test single parts of Neo98 directly in C++.
[docs/BUILDING.md](docs/BUILDING.md) shows how to run them.
