# The keyboard layout

## What the host turns a key into

A key on the host's keyboard reaches Windows as the physical key, the scan
code a PC keyboard sends, and as a virtual key. On a real PC the layout
Windows has loaded makes the virtual key out of the scan code (KBDGR.KBD puts
`VK_Z` on the key right of T, KBDUS.KBD `VK_Y`), and the same layout makes the
character out of the virtual key and the state of SHIFT, CTRL and ALT GR.

Neo98 does both halves with one layout. The host maps the physical key to the
virtual key by it (`src/usb_keys.h`), and USER translates by the tables of the
same layout.

Seven layouts work without a file of the installation, their tables are in
`src/win98_keyboard_layouts.h`: German (`00000407`, KBDGR.KBD), US English
(`00000409`, KBDUS.KBD), Spanish (`0000040A`, KBDSP.KBD), Latin American (`0000080A`,
KBDLA.KBD, the layout Spanish Windows 98 installs by default), Norwegian
(`00000414`, KBDNO.KBD), French (`0000040C`, KBDFR.KBD) and Russian
(`00000419`, KBDRU.KBD). Every other one comes from its own KBD file, as in
Windows (`src/keyboard_files.cpp`): `layout file` of its key in
`HKLM\System\CurrentControlSet\Control\Keyboard Layouts` names it, and it lies
in `C:\WINDOWS\SYSTEM`. A new installation has all of them there. An older one
has the ones Setup or the Keyboard applet has copied: Keyboard > Language > Add
in the Control Panel brings the file of a language out of the cabinets of the
installation.

A KBD file has the virtual key of every scan code, the characters of every
state of SHIFT, CTRL and ALT, the dead keys with their compositions and the
keys Caps Lock shifts (`src/win98_keyboard_file.h`). In the Swiss and Czech
ones Caps Lock is a modifier of its own: with it the key of `u` with two dots
of the Swiss German layout gives the capital letter, with SHIFT `e` with a
grave accent.

The MS-DOS window takes the layout of the session too (`StartDosVm`,
`src/x86_dos_vm.cpp`: German is `gr` for DOSBox, US English `us`,
Spanish `sp`, Swedish `sv` and so on; a layout DOSBox has none for gives `us`).

## Which layout

A key should type what its cap shows, so the map follows the keyboard of the
host. The host decides once, when the machine starts
(`tools/host_keymap_machine.h`, with the parts that need no machine in
`tools/host_keymap.h`), in this order:

1. `NEO98_KEYMAP=DE`, `US`, `ES` (Spain), `LA` (Latin America), `NO` (Norway),
   `FR` (France) or `RU` (Russia), or the eight digits Windows has for a layout
   (`0000041D`, Swedish), when a person sets it. Another value, and a layout
   whose letters this Windows has no characters for, is reported and ignored.
2. The layout of the session the host has its window in, as SDL keeps it: on
   Linux the XKB keymap of the X11 or Wayland session with its active group,
   on macOS the current input source. The host reads what the keys for letters,
   digits and signs give without a modifier and compares them with every layout
   there is (`FromSession`). A layout with another letter somewhere is out; of
   the others the one with the fewest other signs wins. Several can have the
   same caps: then the ones Windows is set to come first (a Polish keyboard has
   the caps of a US one, and a Polish Windows keeps its layout), then the seven,
   then the ones the system's keyboard and the person's countries name. That
   tells Swedish from Finnish.
   The French keyboard of a Mac has some signs of a Belgian PC keyboard; the
   grave accent left of Return tells it, and it is French.
3. The keyboard configured for the system, as `localectl` shows it:
   `XKBLAYOUT` of `/etc/default/keyboard` (Debian, Ubuntu), the `XkbLayout`
   option of `/etc/X11/xorg.conf.d/00-keyboard.conf`, `XKBLAYOUT` or `KEYMAP`
   of `/etc/vconsole.conf`. The first layout of a list counts; `de` and `at`
   are German, `us` is US English, `es` Spanish, `latam` Latin American
   (console `la-latin1`), `no` Norwegian (console `no-latin1`), `fr` French
   (console `fr-latin9`, not `fr-bepo`), `ru` Russian, `se` Swedish and so on
   (`FromXkbName`); a variant that changes only the dead keys (`nodeadkeys`,
   `intl`) keeps the layout, `dvorak` of `us` is Windows' own Dvorak, another
   one (`neo`) is none. This is what the console host (`neo98-kms`) goes by,
   and the window host when SDL has no keyboard of its own (the `dummy` driver
   of the tests).
4. The layout Windows is set to, `HKCU\Keyboard Layout\Preload\1`.
5. US English.

A source that names a layout there are no tables for (Neo, Colemak, or a
Belgian keyboard with an older installation, before its language is added in
the Control Panel) gives way to the next one. The result is then usually US
English, from Windows' own setting: the keys type what the same keys of a US
keyboard would.

Windows 98 has no layout for the keyboards of a Mac. On a French one the
letters, the digits and the accented letters type what their caps show, but
some signs lie where a PC has them: `-` is on 6, `_` on 8, `=` left of
Backspace, `*` left of Return and `!` left of the right SHIFT.

A layout without Latin letters (Russian, Greek) counts only where Windows has
its code page. With a Russian keyboard and a Western Windows the next source
decides. A Latin layout from a file may have up to three letters Windows has
no characters for, as a Hungarian one has two in a Western Windows; a Czech one
has more, and there the next source decides too.

Caps Lock of the French layout holds SHIFT for every key, digits included, and
SHIFT does not take it back (flag 40h of KBDFR.KBD, as in the German one).

The host writes what it decided into its log:

    NEO98 HOST keyboard map DE from session: x11 keys 7a df f6 b4 23
    NEO98 HOST keyboard map DE from system: /etc/default/keyboard at

## What Windows says

Windows 98 keeps the layout it starts a session with in
`HKCU\Keyboard Layout\Preload\1` (Setup writes it from the language of the CD,
the Keyboard applet when a person chooses another one; `MULTILNG.INF`,
`KeyReg_GR`, `KeyReg_US`), and the file of each layout under
`HKLM\System\CurrentControlSet\Control\Keyboard Layouts`. `keyboard.dll=` of
`[keyboard]` in `SYSTEM.INI` stays empty on Windows 98 for every layout;
only `SYSTEM.CB`, the `SYSTEM.INI` of a clean start, names `layout=kbdgr.kbd`.

The host writes the layout it decided into `Preload\1` when the registry says
another one: a US English installation on a German host says `00000407` from the
first start on, and `GetKeyboardLayoutName`, `GetKeyboardLayout` and the
Language page of the Keyboard applet agree with what the keys do. A second
layout of a language is in `Substitutes`, as in Windows: `Preload\1` =
`00000409` and `Substitutes\00000409` = `00020409` is Dvorak. Both are keys
with the number as their default value. The Setup of the Dutch CD writes
`Substitutes\00000413` = `00010409`, US International (`KeyReg_NE`).

What a person sets on the Language page holds. `Neo98` in `HKCU\Keyboard Layout`
has the map of the host and the list of Windows from the last start; a list
that is another one now is the person's, and the host leaves it alone for as
long as it has the same keyboard itself.

## More than one layout

The Language page of the Keyboard applet adds layouts and takes them away,
and all in `Preload` are there at the next start. The one of the host's
keyboard is among them: when Windows does not have it, it takes the place of
the first Latin one. The Russian and the Greek layout have no Latin letters, so
a machine with one of them always has a second one beside it, US English when
nothing says otherwise (`Layouts` in `tools/host_keymap.h`).

`LoadKeyboardLayout` and `UnloadKeyboardLayout` work for programs too, for the
whole session as in Windows 98: one layout for each language, another one of
the same language takes its place. A layout without its file gives error 50.

Every thread has a layout of its own, as in Windows
(`src/x86_keyboard_layout.cpp`). Left ALT and SHIFT change to the next one, or
CTRL and SHIFT when `HKCU\keyboard layout\toggle` is 2 (the Language page of
the Keyboard applet); 3 turns the keys off. USER posts
`WM_INPUTLANGCHANGEREQUEST` to the window with the focus, DefWindowProc
activates the layout, the window gets `WM_INPUTLANGCHANGE`, and the hooks of
`WH_SHELL` get `HSHELL_LANGUAGE`. The blue letters in the taskbar (`Sv`, `En`)
are INTERNAT.EXE of the installation, which goes by that.

When the person changes the keyboard of the host, the program that has the
focus changes with it (`HostKeymap::Follow`).

A DOS program has the switch keys of KEYB.COM instead: left ALT and right SHIFT
for the Cyrillic letters, left ALT and left SHIFT for the Latin ones. The
letters need code page 866, which the DOS machine takes from `COUNTRY=` of
`CONFIG.SYS`, where the Russian Setup writes it.
