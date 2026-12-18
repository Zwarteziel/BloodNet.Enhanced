# BloodNet Enhanced

Version 1.0.0

Play **BloodNet** (MicroProse, 1994) on modern Windows without installing
DOSBox. You need your own copy of the game: the installed game folder
(`BLOODNET.COM`, `BLOODNET.CFG`, `SAVE`, ...), and for the CD version the CD
as an image file.

The original programs run unchanged on
[ZWZ.DOS.Enhanced.Core](https://github.com/Zwarteziel/ZWZ.DOS.Enhanced.Core),
the PC emulation shared by the Enhanced versions of Battlehawks 1942, Their
Finest Hour, Secret Weapons of the Luftwaffe, Blade Warrior and Shadow
Sorcerer: an 80386 in real mode, DOS 5 (with EXEC, so the launcher can start
the intro, the character generator and the game), expanded memory (EMS 4.0),
a CD-ROM drive read straight from the image (MSCDEX), VGA, mouse, Sound
Blaster Pro (DSP 3.02 with DMA), AdLib (Nuked-OPL3) and an MPU-401 for the
MIDI music. SDL3 handles the window, scaling and sound, with the CRT shaders
of DOSBox Staging 0.83.

## Installation

1. Unzip `BloodNet-Enhanced-1.0.0.zip` into the folder of the installed game,
   the diskette or the CD version (the folder with `BLOODNET.COM` and
   `BLOODNET.CFG`, such as `C:\MPS\BNCD` or GOG's installation folder), or
   into the top folder of the Steam version (`steamapps\common\BloodNet`):
   the game in `MPS\BNCD` below it and the image in `CD` are found.
2. CD version: put the CD image (`.iso`, `.cue`) next to it, or set
   `cd_image=` in `bloodnet-enhanced.ini`. GOG's image (`Bloodnet.bdn` with
   `Bloodnet.gog`) is already there; a folder inside the game folder and a
   folder `CD` two levels up are searched too.
3. Start `BloodNet-Enhanced.exe`.

On first start the program writes `bloodnet-enhanced.ini` next to the exe,
with a short explanation of every setting; an ini file of an older version is
brought up to date (your values are kept; `cycles=` becomes `mips=`). The
game's sound effects use the emulated Sound Blaster Pro at 220h, IRQ 7, DMA 1;
the music card is chosen with `music=` (below), so the game's own `SETUP`
need not be run. `sound=off` switches all sound off (the speech and the music
too; an old ini file's `sound=0` stays off, and a message at the start says
so); `sound=on` switches it on. `bloodnet-enhanced.log` next to the exe says
which version, CD image, music and ROM files were found.

## Versions

BloodNet Enhanced works with the CD version and the diskette version, as
bought in the 1990s or from GOG:

- **Diskette version** (`INTRO.DAT` and `CHARGEN.DAT` in the game folder):
  needs no CD. The game shows its own text boxes, so subtitles do not apply.
- **CD version**: needs the CD as an image file: an `.iso`, a cue sheet with
  its image (`.cue`/`.bin`), or GOG's `Bloodnet.bdn` with `Bloodnet.gog` (a raw
  2352-byte image). It is found next to the exe, in the game folder or a folder
  inside it, the folder above it, or a folder `CD` one or two levels up; or set
  `cd_image=`.
- **GOG**: when the game folder has a `cloud_saves` folder, it is used the way
  GOG's DOSBox uses it: saves and changed settings go there, and files there
  are read before those of the game folder. Saves are shared with GOG's own
  launcher (and GOG Galaxy's cloud saves).

Put BloodNet-Enhanced.exe in the game folder (or set `gamedir=`); the log
says which version and CD image it found.

## Music

`music=` in the `[game]` section of the ini file chooses the music the game
plays; BloodNet Enhanced tells the game it has that card (in memory only:
`BLOODNET.CFG` is not changed), so the game's own SETUP need not be run again:

| `music=` | Music | Played by |
|---|---|---|
| `adlib` (default) | FM synthesis (Sound Blaster) | the emulated OPL |
| `mt32` | for the Roland MT-32 ("Roland LAPC-1") | `mt32_device=` |
| `gm` | General MIDI / GS ("Roland SCC-1") | `gm_device=` |
| `amiga` | the Amiga version's music (OctaMED modules or MP3s) | libxmp / dr_mp3 |
| `none` | no music | |
| `game` | as chosen in the game's SETUP | |

`mt32_device=emulated` uses Munt with the ROM files of an MT-32 or CM-32L;
`gm_device=emulated` uses Nuked-SC55 with the ROM files of a Sound Canvas
(SC-55 v1.00, v1.10, v1.20, v1.21, v2.00 or SC-55mk2 v1.01). The ROMs are
recognised by their content, so their file names and folders do not matter:
BloodNet Enhanced looks next to the exe, in the game folder and the two
folders above it, and in DOSBox Staging's folder (`%LOCALAPPDATA%\DOSBox`),
first in folders called `mt32-roms`, `soundcanvas-roms`, `MT-32`, `SC-55`,
`roms` and the like (DOSBox Staging's layout works as it is), then in any
folder up to two levels deep. `mt32_roms=` and `soundcanvas_roms=` name a
folder to search instead; with ROMs of several Sound Canvas models,
`soundcanvas_model=` (default `SC-55-v1.21`) chooses. The log says which ROMs
were found where. When the ROM files or the MIDI port
are not found, the game plays its AdLib music (the log says why).

Each kind of music goes to the synth it was written for: the LAPC-1 music to
the MT-32/CM-32L, the SCC-1 music to the Sound Canvas, as with the real cards.
(The two differ in more than sound: the game picks other instruments for
each.) The emulated Sound Canvas is limited to 16 kHz like the real unit and
has its analog output filter, a first-order low-pass at 11 kHz as in DOSBox
Staging; `soundcanvas_filter=off` (or a cut-off in Hz) changes that.
`music_volume=` (percent) sets the volume of the emulated MT-32, Sound Canvas
and Amiga music.

`mt32_model=cm32l` (default) makes Munt emulate a CM-32L when CM-32L ROMs are
found: the CM-32L is the same synth as the
Roland LAPC-1 the game was written for. `mt32_model=mt32` uses the MT-32 ROMs.
The game sends no SysEx: its MT-32 music uses the built-in sounds only.

Any other value is (part of) the name of a Windows MIDI port, for a real
module, e.g. `mt32_device=UM-ONE`. The ports are listed in
`bloodnet-enhanced.log`. SysEx messages are passed on; with `mt32_rev0=1` each
SysEx is followed by a 40 ms pause, which a first-generation MT-32 needs.

### Amiga music

`music=amiga` plays the music of the Amiga version instead: the 13 OctaMED
modules (`blood net - <name>.mmd1` in the original release). Without
`amiga_music=` BloodNet Enhanced searches the exe's folder, the game folder,
the two folders above it and the folders directly inside each of these, and
takes the folder with most of the 13 modules. A module is recognised by its
content (order length, number of patterns and playing time), so its file name
does not matter; a module that is not recognised that way is matched by name
(`intro`, `title`, `chargen`, `character`, `genmusic1`, `gen1`, `combat`,
`fight`, `death`, `dracula`, `victory` ..., with or without `blood net`,
extension or an Amiga `MED.` prefix). The log lists which file plays which
song. The game still plays its MT-32 music, but into a player that only notes
which song it loaded from MUSIC.ML and when it stops; that song's module plays
and repeats instead. `amiga_separation=` (0-100, default 70) sets the stereo
width; 100 is hard left/right as on an Amiga.

Recordings of the songs as MP3 work too, such as a soundtrack release
(`01_Intro.mp3` ... `13_Death.mp3`): a song plays its module when there is
one and else its MP3, so a folder may hold both. The recordings of the
soundtrack release (`01_Intro.mp3` ... `13_Death.mp3`) are recognised by their
audio (a hash without the tags), whatever they are called and however they
are tagged; other MP3s by their names (`Intro`, `Character Generation`,
`In-Game Music #1` ... `#4`, `Cyberspace`, `Transformation`, `Combat`, `Inc`,
`Turn`, `Win`, `Death`, or the module names). A recording holds a song once or twice and then fades out;
BloodNet Enhanced repeats it at the song's length instead, at the sample where
the recording matches its own start, so the repeat is seamless and the
fade-out is not heard.

**Where to find it.** The music is not included. The original OctaMED modules
by Andy Soar are on the
[modland mirror](https://ftp.amigascne.org/mirrors/ftp.modland.com/pub/modules/OctaMED%20MMD1/Andy%20Soar/);
MP3 recordings of them are on
[GamesReplay](https://www.gamesreplay.net/gr/download/bloodnet-commodore-amiga-ost/)
and [KHInsider](https://downloads.khinsider.com/game-soundtracks/album/bloodnet-amiga)
(the same files; they are recognised whatever they are called).

| MUSIC.ML (ROL-/SCC-/ADL-) | Amiga module |
|---|---|
| INT0 | intro |
| CHAR | chargen |
| GEN, GEN2 ... GEN5 | genmusic1 ... genmusic5 |
| COMB | combat |
| DEATH, DRAC, TURN, WIN, INC | death, drac, turn, win, inc |

## Subtitles


The CD version speaks its dialogue but dropped the diskette version's text
boxes. With `subtitles=1` (`[game]`, default; Ctrl+F7) each spoken line is
shown in a box in the style of the diskette version: Ransom Stark's lines at
the bottom left, the other character's at the top right, with the speaker's
name. Long lines are shown in pages while they are spoken. The text comes from
the CD (`DATA\LAURA.TF` and `JOHN.TF`, by the number of the speech file);
lines that are empty there (the poem in the Voltaire cafe) come from the
diskette version's text in `DATA\BN.EL`, with its dotted verse breaks turned
into line breaks. The speaker comes from the dialogue records (`BN.TFD`) and the characters
(`BN.CFD`), and the font is the game's own `DEFAULT.FNT`.

### Grey streaks with the CRT shader

On some LCD panels the CRT shader's phosphor mask makes faint grey streaks
appear beside long light horizontal edges, such as the borders of the
subtitle boxes. They are made by the panel itself and do not show on
screenshots or recordings. If you see them, try another mask: `shader=crt-4k`
(or `crt-1080p`) in `[display]`. On a 1440p screen `crt-4k` usually helps.

## Keys

All keys of the original work. Added:

| Key | Action |
|---|---|
| Alt+Enter or F11 | Full screen on/off |
| F12 | Screenshot (`bloodnetNNNN.bmp`) |
| Ctrl+F6 | CRT shader on/off (saved) |
| Ctrl+F7 | Subtitles on/off (CD version, saved) |
| Ctrl+F11 / Ctrl+F12 | Slower / faster emulated PC (saved) |
| Ctrl+F9 | Speed, frame rate and CPU speed in the picture (they are always in the title bar) |

The Windows mouse drives the game's own pointer, which stays under the
Windows pointer. A gamepad works too: the left stick as the arrow keys, the
right stick moves the pointer, A and B are the mouse buttons, Y is Space,
Start is Enter and Back is Esc (`[gamepad]` in the ini file).

## Changes

- **1.0.0**: the first public release. Runs on ZWZ.DOS.Enhanced.Core instead
  of its own emulation layer, with gamepad support and `mips=` instead of
  `cycles=`. AdLib is now the default music. The emulated Sound Canvas is
  band-limited and filtered like the real unit (`soundcanvas_filter=`) and has
  started before the game, so its first notes are on time. The MT-32 and Sound
  Canvas ROMs are recognised by their content, wherever they are and whatever
  they are called. The Amiga music can also be MP3 recordings. The CD image is
  also found in a folder inside the game folder. `sound=on` / `sound=off`.
- **0.5.0 and earlier**: MIDI music on an MT-32 or Sound Canvas (emulated or
  real), the Amiga version's music, subtitles for the CD version's speech, the
  diskette and CD versions with GOG's images and cloud saves.

## Building

The PC emulation (processor, BIOS and DOS, VGA, sound cards, the MIDI synths,
the frontend and the CRT shaders) is
[ZWZ.DOS.Enhanced.Core](https://github.com/Zwarteziel/ZWZ.DOS.Enhanced.Core),
in `core/` (a git subtree). This repository holds the game profile
(`src/game.c`: settings, version and CD detection, the music choice) and the
music modules (`src/music.c`: the music card in BLOODNET.CFG, MUSIC.ML and the
Amiga music).

Cross-compiled on Linux with mingw-w64, a static SDL3 and static libraries of
Munt (https://github.com/munt/munt, `mt32emu`, CMake with
`-Dlibmt32emu_SHARED=OFF`) and libxmp (https://github.com/libxmp/libxmp, CMake
with `-DBUILD_SHARED=OFF`); the core holds Nuked-OPL3 and Nuked-SC55. See
`build.sh`, which also builds the headless test runner:

    ./build.sh            # Windows exe in build/win, test runner build/headless

`build/headless <gamedir> <ms> <script>` runs the game without a window from a
script with key presses, mouse moves and screenshots (see
`core/tools/headless.c`); `LWAC_SET="music=mt32;mt32_roms=/path"` sets the
game's settings as in the ini file. The core's regression tests
(`core/tests/regress`) include BloodNet. To update the core:
`git subtree pull --prefix=core https://github.com/Zwarteziel/ZWZ.DOS.Enhanced.Core main --squash`.

## Licence

GPL-3.0-or-later. Nuked-OPL3 (LGPL-2.1+), Nuked-SC55 (GPL-2.0-or-later),
Munt (LGPL-2.1+), libxmp (MIT) and the DOSBox Staging shaders keep their own licences, see
`core/third_party`. BloodNet itself and the ROM files are not included.
