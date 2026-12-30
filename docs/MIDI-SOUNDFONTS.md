# SoundFonts for MIDI music

Windows 98 programs hand MIDI music to the sound card as notes, and the card
supplies the instruments. Neo98 has no samples of its own: `src/sound_synth.cpp`
plays square, triangle and noise tones. With a SoundFont 2 file (`.sf2`) the
same notes sound with the instruments of that file.

- **Included:** Machine > MIDI instruments > Included SoundFont (TimGM6mb). It is
  a small one for all General MIDI instruments, by Tim Brechbill
  ([license](../LICENSES/TimGM6mb.txt)). The built-in tones stay the default.
- **Choose another one:** Machine > MIDI instruments > Choose SoundFont…; Built-in
  tones goes back. The change also applies to music that is playing.
- **Setting:** `audio.soundfont = /path/to/file.sf2` in `settings.ini`, or
  `--soundfont FILE.SF2` on the command line; `included` in place of the path
  is the included one. A game machine takes the choice
  of the machine it is made from. If the file is missing at the start, the
  built-in tones play and the setting stays.
- **Extra sounds for a song:** some music brings a small SoundFont of its own, such as the
  demo songs on the CD of the Sound Blaster AWE64. Machine > MIDI instruments >
  Choose extra SoundFont… adds it to the chosen SoundFont, which stays the
  normal set of instruments; None takes it out. Creative's instructions call
  this User Bank 1: the normal set is bank 0. The setting
  is `audio.soundfont.extra`, the option `--soundfont-extra`. It needs a chosen
  SoundFont: the built-in tones have no banks.
- **What uses it:** `midiOut` and `midiStream`, MIDI files through MCI (Media
  Player), and the MIDI port of MS-DOS programs, unless the settings of such a
  program name instruments of their own ([DOS-MIDI.md](DOS-MIDI.md)).

Only SoundFont 2 is supported: the older `.sbk` (SoundFont 1)
and the compressed `.sf3` are refused with a message, and so is a damaged file.
The samples are held in memory as 32-bit numbers, twice the size of the file;
the limit is 1 GB. Instruments that point to the ROM of an AWE32 are silent or
wrong, because that ROM is not in the file. Reverb and chorus are not played.

An instrument that the SoundFont does not have is played by the closest one: a
variation by the instrument it varies, a drum kit by the standard kit, anything
else by the nearest program of the same General MIDI family, or by the nearest
of all if the family is empty.

## How it works

`Sound::Synth` keeps the state of its 16 channels and passes notes on to a
`Sound::Instruments`, if the host has installed one with `SetInstruments`. When
the choice changes, each synthesizer takes the new player with its next MIDI
message and tells it the state of every channel; notes that sound at that
moment end. The player is `tools/host_soundfont.cpp`, on TinySoundFont (MIT),
which is part of the DOSBox Pure source. TinySoundFont trusts the tables of a
file, so `Check` tests them first.

The included file is not in the source code. `tools/included_soundfont.py`
downloads it with a fixed checksum when a package is built; for the host of a
checkout run that script once. A build without it has no such menu item.

The extra file is a second TinySoundFont beside the first. Both hear the
controllers of a channel; its notes go to the extra one if that has the
instrument. Its bank 0 is bank 1 of the music, its bank 1 is bank 2, and its
drum kits belong to a channel 10 in bank 1. The bank is that of controller 0,
or of controller 32 while 0 is zero. It counts from the next program change on,
except for an instrument of the extra file, which plays at once: HINDI.MID of
the AWE64 CD names the bank after the program.

A saved state has the channels of a synthesizer but not its player, which
belongs to the host (`src/state_rules/state.rules`). After the load the next
message makes a new one, with the SoundFont chosen then, or the built-in tones
play on.

Tests: `tools/test_included_soundfont.py` (the download),
`tools/test_soundfont.py` (the player, damaged files, two threads),
`tools/test_soundfont_host.py` (menu, settings and sound of the Mac app) and
`tools/test_linux_soundfont.py` (the same under Linux, saved states and MS-DOS
programs). All use the small generated file of `tools/soundfont_fixture.py`.
