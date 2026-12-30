# SoundFonts, MT-32 and SC-55 in DOS programs

Many DOS games can send their music as MIDI notes to a sound module. Neo98 has
such a module at port 330, and by itself it plays the notes with simple tones.
With a SoundFont, or with the ROM files of a Roland MT-32 or SC-55, the same
music sounds as it did on the real thing.

One SoundFont for everything, Windows programs as well, is chosen with
**Machine > MIDI instruments** ([MIDI-SOUNDFONTS.md](MIDI-SOUNDFONTS.md)), where
Neo98 also has a free one ready. This page is about a file for one DOS program, which goes before that choice, and
the only way to an MT-32 or SC-55.

You need the files yourself. The ROM files belong to Roland, so Neo98 cannot
bring them along: take them from a module you own.

## Set it up

1. **Copy the files** into `C:\WINDOWS\SYSTEM`. Drive C: is an ordinary folder:
   - Mac: `Neo98/C/WINDOWS/SYSTEM` in your home folder
   - Linux: `~/.local/share/neo98/Machines/Windows98/WINDOWS/SYSTEM`

   If you chose another place in the setup assistant, it is the same folder
   there.
2. **Choose one for the program.** In Windows, right-click the DOS program and
   choose **Properties**. On the **Sound** page, pick the file from the list
   **MIDI** and click **OK**. While the program runs, **File > DOS program
   settings…** opens the same pages. The program uses the choice from its next
   start on.
3. **Tell the game.** In its setup program, choose the music device that fits
   the file, with port 330:

   | File | Music device of the game |
   | --- | --- |
   | SoundFont | General MIDI |
   | SC-55 | Sound Canvas or General MIDI |
   | MT-32 | Roland MT-32 or LAPC-1 |

Every DOS program has a choice of its own. If a game is started by a batch
file, set it in the properties of the batch file. The volume is on the same
page, under **MIDI**.

## The files

The list shows a file by its name, so the names have to be right. All files of
one module start the same way, for example `SC55_`, or have no beginning at all.

| Module | Shown in the list | Also needed beside it |
| --- | --- | --- |
| SoundFont 2 | any `.SF2` file | |
| MT-32, CM-32L | `MT32_CONTROL.ROM` | `MT32_PCM.ROM` |
| SC-55 | `SC55_ROM1.BIN` | `SC55_ROM2.BIN`, `SC55_WAVEROM1.BIN`, `SC55_WAVEROM2.BIN`, `SC55_WAVEROM3.BIN` |
| SC-55mkII | `SC55_ROM1.BIN` | `SC55_ROM2.BIN`, `SC55_ROM_SM.BIN`, `SC55_WAVEROM1.BIN`, `SC55_WAVEROM2.BIN` |

## When it stays silent or sounds wrong

- **The file is not in the list:** check its name and folder, then open the
  properties again.
- **No music at all:** choose port 330 in the game. With an MT-32 or SC-55, a
  file is missing, has the wrong name or comes from another model.
- **The wrong instruments:** the game is set to another device than the file.
  A game made for the MT-32 sounds wrong on General MIDI, and the other way
  round.
- **Simple tones although a file is chosen:** the file is no longer in its
  folder. Neo98 then plays General MIDI with its own tones, or with the
  SoundFont of the Machine menu.

SoundFonts are tested with Doom. The MT-32 and the SC-55 come from DOSBox Pure
(munt and Nuked-SC55). Neo98 finds and starts them, but nobody has listened to
them with real ROM files yet. If you have them, please
[tell me](https://github.com/horvath456/neo98/issues) whether they work.

## How it works

The page writes `midi=C:\WINDOWS\SYSTEM\NAME.SF2` into the PIF's MACHINE OPTIONS
section (`PifOptionMidiFiles`, `src/x86_pif_options.cpp`). At the start of the
program, `ResolveMidi` (`tools/host_dos_vm.cpp`) finds the file on this computer
and gives it to DOSBox Pure, which plays it: a SoundFont with TinySoundFont, an
MT-32 with munt, an SC-55 with Nuked-SC55. Without a choice, the notes go to
`src/sound_synth.cpp`. The log names the file and the player:

    DOSVM midi .../C/WINDOWS/SYSTEM/TIMGM.SF2
    MIDI: Opened device:tsf

`tsf` is the SoundFont, `mt32` the MT-32, `sc55` the SC-55, `retro` the tones of
Neo98, and `none` means that a file of the set is missing or has the wrong size.
