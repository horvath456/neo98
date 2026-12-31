# The keyboard layout

## What the host turns a key into

A key on the host's keyboard reaches Windows as the physical key, the scan
code a PC keyboard sends, and as a virtual key. On a real PC the layout
Windows has loaded makes the virtual key out of the scan code (KBDGR.KBD puts
`VK_Z` on the key right of T, KBDUS.KBD `VK_Y`), and the same layout makes the
character out of the virtual key and the state of SHIFT, CTRL and ALT GR.

Neo98 does both halves with one layout. The host maps the physical key to the
virtual key by it (`src/usb_keys.h`), and USER translates by the tables of the
same layout (`src/win98_keyboard_layouts.h`, the records of the KBD files).
Neo98 has seven: German (`00000407`, KBDGR.KBD), US English (`00000409`,
KBDUS.KBD), Spanish (`0000040A`, KBDSP.KBD), Latin American (`0000080A`,
KBDLA.KBD, the layout Spanish Windows 98 installs by default), Norwegian
(`00000414`, KBDNO.KBD), French (`0000040C`, KBDFR.KBD) and Russian
(`00000419`, KBDRU.KBD).
The MS-DOS window takes the layout of the session too (`StartDosVm`,
`src/x86_dos_vm.cpp`: German is `gr` for DOSBox, US English `us`,
Spanish `sp`, Latin American `la`, Norwegian `no`, French `fr`, Russian `ru`).

## Which layout

A key should type what its cap shows, so the map follows the keyboard of the
host. The host decides once, when the machine starts
(`tools/host_keymap_machine.h`, with the parts that need no machine in
`tools/host_keymap.h`), in this order:

1. `NEO98_KEYMAP=DE`, `US`, `ES` (Spain), `LA` (Latin America), `NO` (Norway),
   `FR` (France) or `RU` (Russia), when a person sets it. Another value is reported and ignored.
2. The layout of the session the host has its window in, as SDL keeps it: on
   Linux the XKB keymap of the X11 or Wayland session with its active group,
   on macOS the current input source. The host reads what five keys give
   without a modifier, the keys right of T, right of 0, right of L, left of
   Backspace and left of Return:
   z, sharp s and o umlaut is German (also the Austrian layout, which has the
   same keys), `y`, `-` and `;` is US English (also British English), `y`, `'` and
   `ñ` is Latin American with `¿` on the fourth key and Spanish with `¡`.
   Norwegian gives `y`, `+` and `ø`. French gives `y`, `)`, `m` and `=`. The
   French keyboard of a Mac has `-` in place of `=`, as a Belgian PC keyboard
   has, and is told from it by the fifth key, a grave accent instead of `µ`.
   Russian gives `н`, `-` and `ж`.
3. The keyboard configured for the system, as `localectl` shows it:
   `XKBLAYOUT` of `/etc/default/keyboard` (Debian, Ubuntu), the `XkbLayout`
   option of `/etc/X11/xorg.conf.d/00-keyboard.conf`, `XKBLAYOUT` or `KEYMAP`
   of `/etc/vconsole.conf`. The first layout of a list counts; `de` and `at`
   are German, `us` is US English, `es` Spanish, `latam` Latin American
   (console `la-latin1`), `no` Norwegian (console `no-latin1`), `fr` French
   (console `fr-latin9`, not `fr-bepo`) and `ru` Russian; a variant that
   changes only the dead keys (`nodeadkeys`, `intl`) keeps the layout,
   another one (`neo`, `dvorak`) does not. This is what the console host (`neo98-kms`) goes by, and the
   window host when SDL has no keyboard of its own (the `dummy` driver of the
   tests).
4. The layout installed in Windows, `HKCU\Keyboard Layout\Preload\1`.
5. US English.

A source that names a layout no table has (Belgian, Swiss German, Neo,
Dvorak) gives way to the next one. With a Belgian keyboard the result is
usually US English, from Windows' own setting: the keys then type what the
same keys of a US keyboard would, as a real PC does with the US layout on a
Belgian keyboard.

Windows 98 has no layout for the keyboards of a Mac. On a French one the
letters, the digits and the accented letters type what their caps show, but
some signs lie where a PC has them: `-` is on 6, `_` on 8, `=` left of
Backspace, `*` left of Return and `!` left of the right SHIFT.

The Russian layout counts only where Windows has the Cyrillic code page
(1251). With a Russian keyboard and a Windows of another language the next
source decides.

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

A machine of a Latin script runs with the one layout the host decided, so the host writes its
name into `Preload\1` when the registry says another one: a US English
installation on a German host says `00000407` from the first start on, and
`GetKeyboardLayoutName`, `GetKeyboardLayout` and the Language page of the
Keyboard applet agree with what the keys do. The layout files of Windows
(KBDGR.KBD) need not be on the drive; Neo98 has the seven tables built in.
Loading another layout (`LoadKeyboardLayout` with another name) fails with
error 50, as a layout without its file does.

## More than one layout

The Russian layout has no Latin letters, so a Russian Windows has a second one
beside it: `Preload\1` is `00000419` and `Preload\2` the Latin layout of the
host's keyboard, US English when the host has none. No other machine has more
than one layout (`Layouts` in `tools/host_keymap.h`).

Every thread has a layout of its own, as in Windows
(`src/x86_keyboard_layout.cpp`). Left ALT and SHIFT change to the next one, or
CTRL and SHIFT when `HKCU\keyboard layout\toggle` is 2 (the Language page of
the Keyboard applet); 3 turns the keys off. USER posts
`WM_INPUTLANGCHANGEREQUEST` to the window with the focus, DefWindowProc
activates the layout, the window gets `WM_INPUTLANGCHANGE`, and the hooks of
`WH_SHELL` get `HSHELL_LANGUAGE`. The blue letters in the taskbar (`Ru`, `En`)
are INTERNAT.EXE of the installation, which goes by that.

When the person changes the keyboard of the host, the program that has the
focus changes with it (`HostKeymap::Follow`).

A DOS program has the switch keys of KEYB.COM instead: left ALT and right SHIFT
for the Cyrillic letters, left ALT and left SHIFT for the Latin ones. The
letters need code page 866, which the DOS machine takes from `COUNTRY=` of
`CONFIG.SYS`, where the Russian Setup writes it.
