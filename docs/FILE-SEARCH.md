# Search patterns of FindFirstFile

`FindFirstFileA` and `FindNextFileA` (`src/x86_files.cpp`) compare a search
pattern with each entry of a folder, with its long name and with its 8.3
alias, as the FAT file system of Windows 98 does. The rules below are those
of Windows 98 SE, measured with `tools/file_search_fixture.c` on a folder
holding `DC0` (a folder), `DC1.TXT`, `NOEXT`, `Long Name`, `Long Name.text`,
`a.b.c`, `ABCDEFGH.TXT` and `x`, searched with 90 patterns.

- `*` stands for any number of characters and `?` for exactly one, dots
  included, upper and lower case alike: `*.???` finds `a.b.c` (`*` takes
  `a`, `???` takes `b.c`), `*.??` does not.
- `*.*` is `*`.
- A pattern whose only dot is its last character asks for names without an
  extension: `*.` finds `.`, `..`, `DC0`, `NOEXT`, `Long Name` and `x`.
- For a name without an extension, a pattern ending in `.*` finds it by the
  part before: `DC0.*`, `D?0.*`, `D*.*`, `NOEXT.*`, `?????.*` find `DC0` or
  `NOEXT`, `????.*` does not find `DC0`.
- For a name without an extension, one last `?` may stand for no
  character: `DC0?`, `x?` and `??` find `DC0` and `x`; `DC0??`, `x??`,
  `NOEXT.?` and `DC0.???` do not, and neither does `DC1.TXT?` for a name
  with an extension.
- The alias counts like the long name: `????????.*` finds `Long Name`
  through `LONGNA~1`, `*.te?` finds `Long Name.text` through `LONGNA~1.TEX`.
- Spaces at the end of a pattern do not count; spaces in front do.

Neo98 had compared `*` and `?` only, apart from the rule for the last dot:
`D*.*` did not find `DC0`. SHELL32 checks the records of the Recycle Bin
(`RECYCLED\INFO2`) against what `FindFirstFileA("C:\RECYCLED\D*.*")` finds,
and a folder deleted into the Recycle Bin is kept there as `DC0`, `DC1`...
without an extension: the first time the Recycle Bin was opened, SHELL32
marked the folder's record as purged (0 as the first byte of its path) and
the Recycle Bin's window never showed the folder.

`tools/test_file_search_host.py` runs the fixture in Neo98 and compares
every list, names and order, with Windows 98 SE's.
`tools/test_recycle_folder_host.py` deletes a folder and a file into the
Recycle Bin of D:, lists the Recycle Bin twice through SHELL32's folder
object (`tools/recycle_folder_fixture.c`) and checks that both items are
listed and both records keep their path, as on Windows 98 SE.
