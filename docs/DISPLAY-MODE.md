# Changing the display mode

Programs change the mode with `ChangeDisplaySettings`; Display Properties
does it on its Settings page. Neo98 has one display adapter of its own
(`src/neo98_hardware.h`): the registry the host starts from names it, with
`framebuf.drv` as its driver (`Class\Display\0000\DEFAULT`, "drv"), and its
modes are those of `src/win98_display_modes.h`.

## The flags of ChangeDisplaySettings

USER takes the flags of `ChangeDisplaySettingsA` (USER.620) and of
`ChangeDisplaySettingsExA` alike: one in `0FFFFFC0h` is
`DISP_CHANGE_BADFLAGS`, `CDS_VIDEOPARAMETERS` (20h) without the parameter of
the Ex entry `DISP_CHANGE_BADPARAM`, and `CDS_TEST` drops
`CDS_UPDATEREGISTRY`. `CDS_RESET` (40000000h), `CDS_NORESET`, 20000000h
and 80000000h are taken. Windows 95 refuses more: any flag in `3FFFFFF8h`,
`CDS_NORESET` and `CDS_GLOBAL` among them, and `CDS_TEST` together with
`CDS_UPDATEREGISTRY`. Neo98's `ChangeDisplaySettingsA` refused every flag
outside `1000001Fh`, `CDS_RESET` with them.
`tools/display_change_flags_fixture.c` asks with `CDS_TEST` and each flag;
`tools/test_display_change_host.py` compares with what Windows 98 SE and 95
OSR2 answered under QEMU.

## The mode of the registry

`ChangeDisplaySettings` with no DEVMODE, or with one that names no size,
asks for the mode of `HKEY_CURRENT_CONFIG\Display\Settings` ("Resolution",
"BitsPerPixel"). While the host gives the desktop its own size (the
seamless view, `neo98-kms --desktop`), that size stands in for the
registry's. A size the program wrote into that key itself
(`RegSetValueEx`) since the host gave its size is the program's choice, and
the host's size gives way to it, as to one written by
`ChangeDisplaySettings` with `CDS_UPDATEREGISTRY`; the host's size written
back gives the desktop back to the host (`AskedRegistryDisplayMode`,
`src/x86_user_session.cpp`).

## Display Properties of Windows 95

Its Settings page (`DESKCP16.DLL`) changes a mode at once only when nothing
asks for a restart. `Display_SetMode` of SETUPX writes the new mode into
the registry and asks for one when the driver the registry names for the
adapter is not the file of the loaded DISPLAY module (it compares the names
without the path). The page then asks `ChangeDisplaySettings` with
`CDS_TEST | CDS_RESET`, offers the change without restarting ("Windows will
now adjust your display settings"; for other colours first the
Compatibility Warning of OSR2), changes the mode with `CDS_RESET` and a
DEVMODE that names only `dmDisplayFlags`, and asks whether to keep it.

Neo98 answered `C:\WINDOWS\SYSTEM\DISPLAY.DRV` for the DISPLAY module, a file
no Windows has, refused `CDS_RESET`, and took the host's size for the mode
of the registry, so the page asked for a restart for every new desktop area
or colour palette. The DISPLAY module is now the file of the adapter's
driver, `FRAMEBUF.DRV` (`Win16SystemModulePath`, `src/ne_loader.cpp`), and
the change happens as in Windows.

The page offers the modes listed under `MODES` of the adapter's driver key
(`MODES\<bits>\<width>,<height>`, each with an empty default value, as a
display INF writes them). The registry the host starts from had those of
the card the folder was installed on (for the installation under QEMU a
Cirrus Logic: 4, 8, 16 and 24 bits, 24 only up to 800 by 600), so from 32
bits at 1024 by 768 a smaller desktop area also went to 24 bits and the
Compatibility Warning came. The import of the hives now writes the port's
own modes there (`Neo98Hardware::DisplayModes`, the fixed modes of
`src/win98_display_modes.h`: 640 by 480, 800 by 600 and 1024 by 768 at 8,
16, 24 and 32 bits, 320 by 240 at 16 and 640 by 400 at 8) and takes away
those of the old card the port does not offer (`HardwareRemovals`,
`tools/hardware_setup.py`). A smaller desktop area keeps the colours, and
the page goes the way Windows 95 OSR2 goes for a change of the desktop area
alone (measured under QEMU, 640 by 480 to 800 by 600 at 8 bits): no
Compatibility Warning, "Windows will now adjust your display settings", the
new mode, "Do you want to keep this setting?", and `Resolution` in
`HKCC\Display\Settings` with the colours kept. Windows 98's page asks the
driver through `EnumDisplaySettings` and does not read `MODES`.

The monitor Setup found on its machine (`Enum\MONITOR\Default_Monitor\0001`,
"(Unknown Monitor)" on a card without DDC) gives way to the port's monitor
on the same driver key `Monitor\0000`, without the old INF and its modes, so
the Device Manager has one monitor.
