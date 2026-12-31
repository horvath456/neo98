# Locales

A locale is a language with the customs of a country: how dates, times,
numbers and money are written, which day begins the week. Windows keeps
the values of every locale in `C:\WINDOWS\SYSTEM\LOCALE.NLS`, and the
user's choice under `HKEY_CURRENT_USER\Control Panel\International`.
Neo98 reads both like KERNEL32 does (`src/x86_nls_extended.inc`,
`src/x86_nls.cpp`, `tools/host_windows_locale.h`). What `SetLocaleInfoA`
stores for a value and what Regional Settings keeps of typed text is in
[REGIONAL-SETTINGS.md](REGIONAL-SETTINGS.md).

## Which locales there are

`EnumSystemLocalesA` takes the locales out of the registry, not out of
LOCALE.NLS: the values of
`HKLM\System\CurrentControlSet\Control\Nls\Locale` and then those of
`Nls\AddLocales`, in the order the registry keeps them. A value counts when
its name is eight hexadecimal digits. With `LCID_INSTALLED` only the values
with a name as their data count, with `LCID_SUPPORTED` the empty ones too.
The callback gets the name as the registry spells it (`00000C07`); when it
answers anything but `TRUE`, the values of that key end, and those of the
next key still come.

Setup writes the locales of the installed language group with their names
and the others empty. Windows 95 OSR2 in English names 50 (the Western
European and American ones of code page 1252), Windows 98 SE 74 (also
those of code pages 1250, 1251, 1253, 1254 and 1257). The first page of
Regional Settings lists exactly the installed ones.

`IsValidLocale` asks LOCALE.NLS first: a locale it has a record of is
supported, and installed when the table of its ANSI code page loads
(Hebrew is supported and not installed in Windows 98, Russian in Windows
95). Any other locale is asked of the registry, `Nls\Locale` and then
`Nls\AddLocales`: the key needs a default value, the locale's value must
differ from it, and an installed one has a name as its data. The flags
are `LCID_INSTALLED` or `LCID_SUPPORTED` alone, and the high twelve bits
of the LCID clear (else `ERROR_INVALID_FLAGS`); neutral and default LCIDs
are not resolved and are not valid.

There is no limit of locales per process: one process that asks all 93
locales of Windows 95 or all 99 of Windows 98, one after the other, gets
the answers each of them gets asked first in a new process
(`GetLocaleInfoA`, `IsValidLocale`, `GetDateFormatA`). What looked like
such a limit is memory of KERNEL32 that all processes share, described
under "Sort orders" below.

## Sort orders

Some locales sort by an order of their own: the ANSI code page's file
(`CP_1252.NLS`, the list the 18th DWORD of its header points to) has a
record for each, with characters whose weights differ from the code
page's ("a with ring" after "z" in Swedish) and, for some, compressions
(two letters sorted as one: "aa" in Danish and Norwegian, "ch" and "ll" in
traditional Spanish) or accents compared from the end (French). Windows 95
has 14 such records, Windows 98 34 (all Spanish locales of America among
them, and Swedish of Finland); one of each is the phone book order of
German, no locale of its own. KERNEL32 copies the code page's 256 weights
and puts the record's entries over them (per entry the character, the low
word of its weight and its two high bytes).

KERNEL32 keeps what it loads of a locale in one heap all processes share,
until Windows restarts: the locale's data when it is first asked, and the
table of its order when a locale of an order of its own is first validated
or compared in (`IsValidLocale` with `LCID_INSTALLED`, `CompareStringA`;
not when its texts are asked). Those tables are large, and the heap fills.
In a new session of Windows 98, after 30 of its 33 locales of an order of
their own were validated, the last three were refused, and from then on,
in every new process, `GetLocaleInfoA` answered nothing for most locales
not asked before, German among them, while English (United States), the
system's locale, still answered. In Windows 95 all 13 tables fit, and
locales asked after them were refused from about the fortieth on; in a
session in which some 190 processes had first loaded the data of every
locale, four of the tables did not fit, and Swedish and three Spanish
locales were not installed.

So Windows 95 does not refuse Swedish: asked in a session that has room
left, Swedish is installed and sorts "a with ring" after "z", as Neo98
answers. A program meets the refusal only after it, or programs before it
in the same session, loaded the data of dozens of locales or validated
many of those with an order of their own; one that works in the user's
locale, or lists the names of the installed locales as Regional Settings
does, does not. Neo98 keeps no such heap and does not reproduce the
limit: it answers as Windows does in a session with room left.

Neo98 compares as KERNEL32 does, with the weights of the locale's own code
page and record, measured case by case in Windows 98 SE
(`tools/compare_locale_fixture.c`). A locale with pairs skips no equal
beginning of the two strings ("aa" sorts after "ab" in Danish). At each
letter whose weight carries the mark of a pair in its two high bits (80h;
C0h for triples too), KERNEL32 looks at the next letter, takes the pair's
weight and moves past both; "aA" is no pair, and a count that ends after
the first letter keeps it single. The flags apply to the pair's weight as
to a letter's. In a record whose DWORD 2 is set (Hungarian), a letter
followed by the same letter, with the same weight and accent, takes the
weight of the pair that next letter begins and stays one letter: "ccs"
sorts as "cs" "cs". The triples ("dzs") follow the pairs in the file, but
KERNEL32 looks for them at the record's start plus eight bytes per pair,
among the weights, where no letters stand, so none ever matches and
"dzs" sorts as "dz" and "s"; Neo98 looks where KERNEL32 looks.

The locale of the system can be one with an order of its own too: Spanish
sorts "n with tilde" as a letter after "n". `LCMapStringA` with
`LCMAP_SORTKEY` takes the same record (`src/win98_sort_order.h`) for the
locales of code page 1252, so its keys sort as `CompareStringA` does; the keys
of the pairs follow from that record and were not measured in Windows 98 SE.

`lstrcmpA` and `lstrcmpiA` compare by the same order: KERNEL32 answers what
`CompareStringA` says for the system's locale (`NORM_IGNORECASE` for the
second), less 2. A small letter comes before its capital there, letters go
by the alphabet and a hyphen counts last; the bytes say otherwise in each
case. No string is error 87 and -2, one that cannot be read error 87 and
-1. The `SETUPAPI.DLL` in the DirectX 7 package keeps the names of an INF
sorted with the one and searches them with the other, and copied nothing
while the port compared bytes (`tools/test_lstrcmp_host.py`).

## Code pages

`EnumSystemCodePagesA` takes the code pages out of the registry too: the
values of `HKLM\System\CurrentControlSet\Control\Nls\CodePage` in the
registry's order, each whose name has at most four characters and begins
with a digit (`ACP`, `OEMCP` and the pages of five digits, such as 20866,
stay out). With `CP_INSTALLED` only those with the name of a file as their
data count, with `CP_SUPPORTED` the empty ones too; an answer other than
`TRUE` ends the enumeration. Windows 95 OSR2 in English lists 25 pages and
installs 1252, 437 and 850; Windows 98 SE lists and installs 15.

`IsValidCodePage` takes the ANSI and the OEM code page of the system, and
every page whose table loads from the file its value names in the System
directory: 20866 and the pages of ISO 8859 that have files are valid,
866 in Windows 95 is not (it has a file and no name in the registry).
Windows 98 also takes 65000 and 65001 (UTF-7 and UTF-8), Windows 95 does
not. Neo98 carries the tables of 1252, 437, 850 and 866 and reads every
other one from its file on the drive, so a page `IsValidCodePage` takes can
be converted with.

UTF-7 (65000) converts as KERNEL32 of Windows 98 SE does it
(`src/win98_nls.cpp`; measured under QEMU,
`tools/test_utf7_drive_input_host.py`). `WideCharToMultiByte` writes the
letters, digits, `'(),-./:?`, space, tab, CR, LF and the terminator as
themselves, `+` as `+-`, and every other character in base64, `!` and `~`
too, and ends each run of base64 with `-`, also at the end of the input
and before a `.`. `MultiByteToWideChar` takes a byte outside base64 as a
signed one (80h becomes FF80h), ends base64 at any character that is no
base64 digit and drops the bits that make no character (`+AG` and the
terminator is the terminator alone); a `-` that ends it goes, another
character stays (`+!` is `!`). Both refuse flags (1004), a default
character or its flag (87), and a buffer too short for everything (122).

`GetCPInfoExA` (Windows 98; KERNEL32 of Windows 95 has no such function)
names a page by KERNEL32's resource of the type `CODEPAGE` with the page's
number, "1252  (ANSI - Latin I)", which every page `IsValidCodePage` takes
has; Neo98 reads those names out of the installation's KERNEL32.DLL when it
starts. A page `IsValidCodePage` refuses is error 87, flags with another
page are 1004, and UTF-7 and UTF-8 answer 0 and leave the last error as it
was.

## The texts of a locale

`GetLocaleInfoA` answers the texts of a locale in that locale's own ANSI
code page: Monday in Russian comes as bytes of code page 1251, the currency
of Greece in 1253. A locale whose code page has no table among the files of
Windows (`CP_1251.NLS` and so on in `C:\WINDOWS\SYSTEM`) has no data at
all: in Windows 95, which installs code page 1252 alone, `GetLocaleInfoA`
answers nothing for Russian or Greek.

Two names come from KERNEL32's own resources, by the language of the
locale, and so for every locale LOCALE.NLS has, also one without the table
of its code page: the language (`LOCALE_SLANGUAGE`) from its string table,
the country (`LOCALE_SCOUNTRY`) from its RCDATA resources. Each Windows has
its own: "English (British)" in Windows 95, "English (United Kingdom)" in
Windows 98. Of the country `GetLocaleInfoA` counts one zero more than the
text has: "United States" answers 15 and writes two zeros. Neo98 reads both
tables out of the installation's KERNEL32.DLL when it starts;
`VerLanguageNameA` reads the same string table.

| `GetLocaleInfoA` | Windows 95 | Windows 98 |
| --- | --- | --- |
| `LOCALE_SLANGUAGE` of 0809 | "English (British)", 18 | "English (United Kingdom)", 25 |
| `LOCALE_SCOUNTRY` of 0409 | "United States", 15 | "United States", 15 |
| Russian, 0419 | the two names, nothing else | everything |
| Hebrew, 040D | | the two names, nothing else |

`LOCALE_FONTSIGNATURE` (58h) is binary: the `LOCALESIGNATURE` of the
locale's record in LOCALE.NLS (lsUsb, lsCsbDefault, lsCsbSupported), 16
UTF-16 units at the offset in word 71 of the record's header, which
`GetLocaleInfoA` hands out as its 32 bytes, for every locale LOCALE.NLS
has, whatever the table of its code page, and also with
`LOCALE_RETURN_NUMBER`. A size of 0 answers 32; a smaller buffer gets one
byte more than it holds and error 122 (measured in Windows 98 SE for the 99
locales of the registry, `tools/windows_entries3_fixture.c`). Neo98 reads
the signatures out of LOCALE.NLS with the other data; the LOCALE.NLS of
Windows 95 has records of an older shape without them, and there the
locales have none. `TranslateCharsetInfo`
with `TCI_SRCLOCALE` reads it: the character set and code page of the bit of
lsCsbDefault[0], fsUsb zero and fsCsb[0] lsCsbSupported[0] (US English 0,
1252, 003F00FFh; Arabic 178, 1256, 40h); before, it answered 0.

## Choosing a locale

On OK, Regional Settings writes the chosen locale as `Locale`
(`00000C07` for German (Austrian)) under
`HKCU\Control Panel\International`, calls `InvalidateNLSCache` and asks
for a restart. It writes nothing else: every value then comes from the new
locale, the first day of the week (`LOCALE_IFIRSTDAYOFWEEK`, 0 for
Monday), the dates, numbers and money. A value the user set before with
`SetLocaleInfoA` (a currency symbol, say) stays under the key and is
answered for the new locale as well, until the user changes it.

`SetLocaleInfoA` writes the registry and is answered at once. A value a
program writes into the registry by itself is not: Windows 95 and 98 go on
answering the old one in that session, also after `InvalidateNLSCache`.
KERNEL32 keeps the values the user set in its shared data; measured in
Windows 98 SE with `tools/locale_cache_fixture.c`: sDecimal and sList
written under `HKCU\Control Panel\International` leave `GetLocaleInfoA`
and `GetNumberFormatA` at the old values in the writer, in a process it
starts afterwards and after broadcasts of `WM_SETTINGCHANGE` ("intl") and
`WM_WININICHANGE`; `SetLocaleInfoA` of the thousands separator is answered
at once in every process. Neo98 read the registry for every answer; it
reads all of these values once in a session, at the first question, and
only `SetLocaleInfoA` changes them (`Application::LoadLocaleOverrides`,
`NoteLocaleOverride`). Test: `tools/test_locale_cache_host.py`.

KERNEL32 keeps the user's locale in its shared data, so
`InvalidateNLSCache` in one process empties it for all of them: a program
that is running asks `GetUserDefaultLCID` and gets the new locale at once.
Neo98 counts the calls of `InvalidateNLSCache` for the whole session, and a
process that sees a count it has not seen reads the locale again.

For German (Austrian), with a currency symbol `US$` set before:

| Asked | Windows 95 and 98 answer |
| --- | --- |
| `GetUserDefaultLCID` | `0C07` |
| short date | `dd.MM.yy` |
| long date | `dddd, dd. MMMM yyyy`: "Samstag, 28. November 2026" |
| first day of the week | 0, Monday |
| currency, decimal, thousands | `US$` (the user's), `,`, `.`: "-US$ 1.234.567,89" |
| time format | `HH:mm:ss` |

## The language of a resource

A program can carry its texts, menus and dialogs in several languages. Which
of them it gets was measured in a Spanish Windows 98 SE (Latin America,
080Ah) with files of twenty sets of languages; the rules are in
`src/win98_resource_language.h`.

`FindResource` takes, in this order: a neutral entry, the language of the
system, its primary language, the user's language and its primary language,
English (0409h), the first entry of the file. Strings, version resources,
message tables and the pages of property sheets go this way.
`FindResourceEx` with a language takes that one, its primary language or a
neutral entry, and finds nothing otherwise.

Menus and dialogs that USER loads itself take a neutral entry, the language
of the system, the last entry with its primary language, English, the last
entry of the file. A program in English and in the Spanish of Spain shows
its menus in Spanish and its strings in English on a Latin American Windows.

`SetThreadLocale` changes nothing here; Windows 98 does not have it (error
120).

## Not the same in Neo98

- A value written into the registry by a program is answered at once (see
  above).
- The tables of the sort orders have no limit (see "Sort orders").

## Tests

`tools/test_nls_lists_host.py` runs `tools/nls_lists_fixture.c`, the
program measured in Windows 95 OSR2 and Windows 98 SE: the code page lists
and `IsValidCodePage`, `IsValidLocale` of locales asked first in a new
process, and the names of locales of both kinds, each against what the
installed version answers.

`tools/test_nls_limits_host.py` runs `tools/nls_limits_fixture.c`, measured
in Windows 95 OSR2 and Windows 98 SE as the first program after the start
of Windows: each way of asking over all locales in one process and in a new
process per locale, the locales of a sort order of their own validated in
both orders and compared in, Swedish and its neighbours, another process
holding locales, and `GetCPInfoExA` for a set of code pages.

`tools/test_sort_order_native.py` compares strings in Spanish, French and
Danish with the CP_1252.NLS of drive C: and checks that their sort keys give
the same order.

`tools/test_resource_language_native.py` compares the choice of a
resource's language with the answers of that Spanish Windows 98 SE.

`tools/test_compare_locale_host.py` runs `tools/compare_locale_fixture.c`,
84 comparisons in locales of an order of their own and of code pages 1250,
1251, 1253, 1254 and 1257, against the answers of Windows 95 OSR2 and
Windows 98 SE.

`tools/test_regional_locale_host.py` runs `tools/regional_locale_fixture.c`
in three sessions: the enumeration against the registry, the texts of
other code pages; then the real Regional Settings with German (Austrian)
chosen on its first page; then the answers in a new session. The same
program was run in Windows 95 OSR2 and Windows 98 SE.

## The code pages of the machine

Windows 98 has one ANSI and one OEM code page, those of the language of its
CD: 1252 and 850 for the Western ones, 1251 and 866 for Russian. Windows'
own conversions read `ACP` and `OEMCP` of the registry and the `CP_*.NLS` files.
What runs before the registry is there or beside it goes by
`Win98CodePages::session` (`src/win98_code_pages.h`): the names of the files on
the host, the 8.3 aliases, capitals in names of files and registry keys, the
clipboard, the character set of the system's fonts.

A drive C: with other pages than 1252 and 850 says so in the file
`.neo98-codepage` at its root, one line, `1251 866`. Setup writes it, and
taking over the Windows of an old PC writes it after a look into its registry.
Without the file nothing changes. On such a drive the names of the files on
the host are the letters Windows shows, `Мои документы` and not the bytes of
the code page read as Western ones.

DOS has its own country: `COUNTRY=` of `CONFIG.SYS` names it and its code
page, and `COUNTRY.SYS` has the form of dates, times and numbers, the capitals
and the order of the characters (`src/win98_dos_country.h`). `INT 21h` functions
38h, 65h and 6601h answer by it, in DOS programs and in 16-bit Windows programs.
Without the line DOS has country 001 with page 437, as Microsoft's.
