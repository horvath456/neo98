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
Neo98 has four: German (`00000407`, KBDGR.KBD), US English (`00000409`,
KBDUS.KBD), Spanish (`0000040A`, KBDSP.KBD) and Latin American (`0000080A`,
KBDLA.KBD, the layout Spanish Windows 98 installs by default).
The MS-DOS window takes the layout of the session too (`StartDosVm`,
`src/x86_dos_vm.cpp`: German is `gr` for DOSBox, US English `us`,
Spanish `sp`, Latin American `la`).

## Which of the four

A key should type what its cap shows, so the map follows the keyboard of the
host. The host decides once, when the machine starts
(`tools/host_keymap_machine.h`, with the parts that need no machine in
`tools/host_keymap.h`), in this order:

1. `NEO98_KEYMAP=DE`, `US`, `ES` (Spain) or `LA` (Latin America), when a person sets it. Another
   value is reported and ignored.
2. The layout of the session the host has its window in, as SDL keeps it: on
   Linux the XKB keymap of the X11 or Wayland session with its active group,
   on macOS the current input source. The host reads what four keys give
   without a modifier, the keys right of T, right of 0, right of L and left of
   Backspace:
   z, sharp s and o umlaut is German (also the Austrian layout, which has the
   same keys), `y`, `-` and `;` is US English (also British English), `y`, `'` and
   `ñ` is Latin American with `¿` on the fourth key and Spanish with `¡`.
3. The keyboard configured for the system, as `localectl` shows it:
   `XKBLAYOUT` of `/etc/default/keyboard` (Debian, Ubuntu), the `XkbLayout`
   option of `/etc/X11/xorg.conf.d/00-keyboard.conf`, `XKBLAYOUT` or `KEYMAP`
   of `/etc/vconsole.conf`. The first layout of a list counts; `de` and `at`
   are German, `us` is US English, `es` Spanish and `latam` Latin American (a
   console keymap `la-latin1`); a variant that changes only the dead keys
   (`nodeadkeys`, `intl`) keeps the layout, another one (`neo`, `dvorak`)
   does not. This is what the console host (`neo98-kms`) goes by, and the
   window host when SDL has no keyboard of its own (the `dummy` driver of the
   tests).
4. The layout installed in Windows, `HKCU\Keyboard Layout\Preload\1`.
5. US English.

A source that names a layout no table has (French, Swiss German, Neo,
Dvorak) gives way to the next one. With a French keyboard the result is
usually US English, from Windows' own setting: the keys then type what the
same keys of a US keyboard would, as a real PC does with the US layout on a
French keyboard.

The host writes what it decided into its log:

    NEO98 HOST keyboard map DE from session: x11 keys 7a df f6 b4
    NEO98 HOST keyboard map DE from system: /etc/default/keyboard at

## What Windows says

Windows 98 keeps the layout it starts a session with in
`HKCU\Keyboard Layout\Preload\1` (Setup writes it from the language of the CD,
the Keyboard applet when a person chooses another one; `MULTILNG.INF`,
`KeyReg_GR`, `KeyReg_US`), and the file of each layout under
`HKLM\System\CurrentControlSet\Control\Keyboard Layouts`. `keyboard.dll=` of
`[keyboard]` in `SYSTEM.INI` stays empty on Windows 98 for every layout;
only `SYSTEM.CB`, the `SYSTEM.INI` of a clean start, names `layout=kbdgr.kbd`.

The machine runs with the one layout the host decided, so the host writes its
name into `Preload\1` when the registry says another one: a US English
installation on a German host says `00000407` from the first start on, and
`GetKeyboardLayoutName`, `GetKeyboardLayout` and the Language page of the
Keyboard applet agree with what the keys do. The layout files of Windows
(KBDGR.KBD) need not be on the drive; Neo98 has the four tables built in.
Loading another layout (`LoadKeyboardLayout` with another name) fails with
error 50, as a layout without its file does.
