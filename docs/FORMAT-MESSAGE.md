# FormatMessage

KERNEL32's `FormatMessageA` of Neo98 (`src/x86_format.cpp`,
`src/win98_format_message.h`) takes the text from a string, a module's
message table or the system's, puts the inserts in and writes the result.
What follows was measured in Windows 98 SE under QEMU with
`tools/hook_types_fixture.c` (`tools/test_hook_types_host.py`).

## The line width

The low byte of the flags is the width of a line:

- **0**: the line breaks of the text stay. CR LF, a lone CR and a lone LF
  each become CR LF.
- **1 to 254**: a line ends at the first space written at or past the
  width, counted from the start of the line, a tab as one column: that space
  becomes CR LF. A line therefore ends after the word that reaches the
  width ("The quick brown" at width 10), a word longer than the width stays
  whole, and of a run of spaces the one at the width goes and the others
  stay at the ends of the lines.
- **255** (`FORMAT_MESSAGE_MAX_WIDTH_MASK`): no line is broken.

With any width other than 0, CR LF and a lone CR of the text become a
space each and a lone LF stays a line break (CR LF); two breaks give two
spaces. `%n` is always CR LF, `%r` a CR, `%t` a tab, `%0` ends the text.
The system's message 2 at width 12 is "The system cannot", "find the file",
"specified. ", the last with the space its CR LF became.

Neo98 stopped the run for a width from 1 to 254.

## Flags

Bits outside the documented ones (4000h, 8000h, 10000h, 40000h tried)
change nothing; Neo98 stopped the run for them.
