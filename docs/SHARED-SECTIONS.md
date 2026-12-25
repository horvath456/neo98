# Shared sections and the modules of a process

## One section for the session

A section with `IMAGE_SCN_MEM_SHARED` exists once in Windows 98, however many
processes have the DLL or run the program. Hook DLLs count their processes
there and keep the handle of the hook, programs find their first instance with
it (`#pragma data_seg`, `/SECTION:name,RWS`).

KERNEL32 looks for a process that already has the same file and gives the image
the address it has there; the pages of the shared sections are attached from
that process. When the address is taken in the new process, KERNEL32 loads the
image a second time at another address. A section that is shared **and
writable** is still attached from the first process, only at the address it has
in the new copy. Three things follow:

- The bytes are as the first process left them. A pointer in the section that
  was relocated points into the first copy.
- A shared section nobody may write is loaded and relocated for the new copy
  like any other.
- A DLL above 80000000h is never moved; its sections are in every process, with
  or without the DLL.

Neo98 keeps the bytes in a block of the session (`Application::ShareImageSections`,
`src/x86_session_arena.cpp`). Above 80000000h the address names the block. Below
it processes have different images at one address, so the name of the module and
the section, the size and the linker's time stamp name it, for a program its
path too, and the block knows for each process where that process sees it. All
sections of an image keep one distance between their guest addresses and the
bytes in the host, because the processor on Apple silicon can share only whole
pages of 16 KB.

Neo98 used to leave the section of a moved DLL private. nView of an NVIDIA
driver comes into every process through a hook and keeps the state of a shared
heap in such a section. In a process where another DLL held its address the copy
took itself for the first one and created the heap anew under the others, and
`rundll32 nView.dll,nViewInitialize` ended with a page fault at every start.
Two DLLs at one address in two processes also got in each other's way: the
second one stayed private. And the shared sections of a program were private in
every instance.

`tools/test_moved_shared_section_host.py` checks all of this.

## The number of modules

Windows 98 keeps the modules of a process in a list without a limit. Neo98 has a
table (`Application::ModuleCapacity`, 512 places; the log says `MODULE TABLE
full` when it runs out). It had 128. Ulead Photo Explorer 7 loads a DLL for every
file format, then the video codecs and the compression drivers of the system,
and with the hooks of a running desktop that was more: the format of the picture
no longer loaded, and the viewer stayed empty and asked again without end.
`tools/test_module_table_host.py` loads 300.
