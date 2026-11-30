# Views of file mappings

Windows 95 and 98 put every view of a file mapping in the shared arena
above 80000000h: a view of a named or an unnamed mapping, of the paging file
or of a file, lies at the same address in every process that maps the
object, and every process can read and write it there, whether or not it
mapped the object itself. A second view of the same object in one process
lies at the first one's address. A program may therefore hand another
process a pointer into its view: a buffer for a message to a window of that
process, a structure the other side keeps pointers into.

Neo98 keeps the bytes of such a view in a block of the session
(`src/x86_session_arena.cpp`): one set of host bytes at one guest address in
every process. A named object gets its block from its name; an object
without a name gets one of its own (`MappingSystem::AnonymousSession`,
`src/x86_mapping.cpp`), found again through a handle that is inherited or
duplicated into another process, and the block leaves every process with the
last process that has the object. Neo98 kept the view of an unnamed mapping
in its own process, where another process could not read it: a pointer into
it handed to Explorer's tab control (`TCM_GETITEM`) crashed Explorer. A view
too large for a block of the arena (64 MB) still stays in its process.

Measured in Windows 98 SE and 95 OSR2 under QEMU with
`tools/shared_view_fixture.c`: a named and an unnamed mapping of the paging
file, a named mapping of a file and 4 KB at 64 KB into a mapping of 128 KB,
read by a second process first through the addresses alone and then through
views of its own. Test: `tools/test_shared_view_host.py`.

A DIB section on a mapping (`CreateDIBSection` with `hSection`) has its bits
in a view of the mapping that GDI maps, and so in the same block of the
session; [DIRECTSHOW.md](DIRECTSHOW.md) says more.
