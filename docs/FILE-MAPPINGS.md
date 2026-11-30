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

## How many, and when a view's block goes

Windows 98 keeps no count of mapping objects or of the blocks of the shared
arena: `tools/program_walk_fixture.c` makes 150 named mappings at once and
maps each (Windows 98 SE under QEMU and Neo98 alike now). Neo98 had room for
64 mapping objects in a process and 96 blocks in the session, and kept the
name of a block in 80 bytes; a name as long as those of Outlook Express's
stores (`...\Outlook Express\Inbox.dbx_DirectDBFileMap`, 129 characters)
never found its block again in another process. Now a process has 512
objects (`MappingSystem::Capacity`, `src/x86_mapping.cpp`) and the session
512 blocks with whole names (`Win98SessionArena::BlockCapacity` and
`NameBytes`).

The block of a named mapping went only when every process of the session
let go of it, and every process holds every block (the arena is mapped in
all of them). With Explorer running, a name whose object was gone kept a
block of the old size, and the next object of that name found it too
small: `MapViewOfFile` answered NULL. Outlook Express maps a store under the
same name again after the store has grown (DIRECTDB.DLL: the header, 25C4h
bytes, then 125C4h); at its first start in a session that had run a few
programs it read through the null view and ended with an invalid page
fault in DIRECTDB.DLL. Now the block goes with the last object record of
any process on it, as Windows frees an object's pages with the object; a
process that holds a handle without a view yet keeps it by the name.

Measured in Windows 98 SE (the same fixture): a second `CreateFileMappingA`
of the name with a larger size while the first object lives answers that
object and `ERROR_ALREADY_EXISTS`; a view of the old size works, one of the
new size fails with error 8; once every handle and view is gone the name
maps the new size. Test: `tools/test_program_walk_host.py` (`map.` lines;
`map.regrow` runs the program a second time beside, as Explorer is).
