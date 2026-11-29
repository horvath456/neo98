# The string functions of 16-bit programs

The 16-bit KERNEL and USER are Neo98's own: a 16-bit program reaches them
through gates, and every call is a trip from the guest into the host and
back. For most entries that costs nothing worth naming. The string
functions are different: SETUPX, which runs the INF sections of the first
start (docs/FIRST-START.md), calls `lstrcmpi`, `lstrcpy` and `AnsiUpper`
about 100,000 times for one section, three million times in all.

So `lstrcpy`, `lstrcat`, `lstrlen` and `lstrcpyn` of KERNEL and `lstrcmp`,
`lstrcmpi`, `AnsiUpper`, `AnsiLower`, `AnsiNext` and `AnsiPrev` of USER are
16-bit code of Neo98's own, `tools/win16_string_code.asm`, which runs in
the guest like the program itself. `tools/win16_string_code.py` assembles
it into `src/win16_string_code.h` (the build needs no assembler). Each
process puts the bytes into a page of its own with a code descriptor
(`Application::Win16StringPointer`, `src/ne_loader.cpp`), and the import of
one of these ordinals, or `GetProcAddress` of it, gets the entry in that
page instead of the gate.

## What they answer

As Windows 98 SE and 95 OSR2 do (measured under QEMU with
`tools/strings_win16_fixture.asm`; `tools/test_strings_win16_host.py`):

- KERNEL's functions copy and count with the string instructions and are
  kept from faulting: a pointer they cannot read or write ends the call
  with 0 (`lstrlen`) or 0:0, and the bytes copied before stay.
  `lstrcpyn` with a count of 0 answers 0:0 and writes nothing; otherwise it
  copies at most count - 1 characters and a terminator.
- A null pointer is no fault: the null selector reads and writes from
  linear address 0, the interrupt table of real mode. In Windows
  `lstrlen(NULL)` is 3 there, the length of the first vector's bytes;
  `lstrcpy(buffer, NULL)` copies them, `lstrcpy(NULL, "hello")` writes over
  them and answers 0:0, `lstrcmp(NULL, "a")` is -1. Neo98 does the same with
  its machine's first megabyte, which holds other bytes at 0.
- USER compares and folds with tables of the system locale 409h (USER's
  data says which; the drives of Windows 98 SE and 95 OSR2 here are 409h,
  and both USERs carry the same tables). `AnsiUpper` folds a to z, the
  small letters with grave to o with diaeresis and o with stroke to thorn,
  š, œ and ÿ; sharp s stays. A far pointer whose high word is zero is one
  character: the answer keeps the high byte of the word (`AnsiUpper` of
  0:AB61h is 0:AB41h). A string is folded in place.
- `lstrcmp` and `lstrcmpi` answer 1, -1 or 0. They compare by a weight:
  punctuation and other characters by their code, then the digits, then the
  letters; both cases of a letter have one weight, and an accented capital
  has the weight of its small letter, below the plain letters (`À` is below
  `Z`). `lstrcmpi` stops there. `lstrcmp` then takes the first pair of
  characters of one weight but another case: a small letter is above its
  capital (`lstrcmp("a", "A")` is 1, `lstrcmp("Ab", "aB")` -1). A string
  that ends first is below.
- With another system locale USER compares through `CompareStringA` of the
  locale and answers its result less 2, and folds through `LCMapStringA` of
  `LOCALE_SYSTEM_DEFAULT`; the gates of these ordinals do that, and Neo98
  keeps the gates then. A drive of another system locale was not measured.

Before, the gates folded and compared ASCII alone, answered the difference
of two bytes from `lstrcmp`, and `lstrcpyn` with a count of 0 the
destination. `AnsiUpperBuff` and `AnsiLowerBuff` stay gates and use the
same tables.

## Faults

A general protection fault in the page reaches `Win16StringFault`: with a
null DS or ES it loads the selector of linear 0 (KERNEL's `__0000H`) and
runs the instruction again; otherwise the code's list of ranges says where
the function goes on, and that code takes its frame down and answers zero.
USER's functions check only the first byte the way USER does; a fault
further into a string is a fault, as in Windows.
