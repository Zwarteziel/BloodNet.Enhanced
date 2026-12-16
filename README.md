# BloodNet Enhanced

Version 0.2.0 (phase 2: MIDI music on an MT-32 or Sound Canvas, emulated or real)

Play **BloodNet** (MicroProse, 1994), the MS-DOS CD version, on modern
Windows without installing DOSBox. You need your own copy of the game: the
installed game folder (`BLOODNET.COM`, `BLOODNET.CFG`, `SAVE`, ...) and the
CD as an image file (`.iso`).

The original programs run unchanged inside a small PC emulation layer made
for this game: an 80386 in real mode, DOS 5 (with EXEC, so the launcher can
start the intro, the character generator and the game), expanded memory
(EMS 4.0), a CD-ROM drive read straight from the image (MSCDEX), VGA, mouse,
Sound Blaster Pro (DSP 3.02 with DMA) and AdLib (Nuked-OPL3). SDL3 handles the
window, scaling and sound. The CRT shaders and the presentation code come
from Blade Warrior Enhanced (DOSBox Staging 0.83 shaders).

## Installation

1. Copy `BloodNet-Enhanced.exe` into the folder of the installed game (the
   folder with `BLOODNET.COM` and `BLOODNET.CFG`, usually `C:\MPS\BNCD`).
2. Put the CD image (`.iso`) next to it, or set `cd_image=` in
   `bloodnet-enhanced.ini`. A folder `CD` two levels up is searched too.
3. Start `BloodNet-Enhanced.exe`.

On first start the program writes `bloodnet-enhanced.ini` next to the exe,
with a short explanation of every setting. The sound and music cards are the
ones chosen with the game's own `SETUP` (`BLOODNET.CFG`); Sound Blaster at
220h, IRQ 7, DMA 1 is emulated.

## Versions

BloodNet Enhanced works with the CD version and the diskette version, as
bought in the 1990s or from GOG:

- **Diskette version** (`INTRO.DAT` and `CHARGEN.DAT` in the game folder):
  needs no CD. The game shows its own text boxes, so subtitles do not apply.
- **CD version**: needs the CD as an image file: an `.iso`, a cue sheet with
  its image (`.cue`/`.bin`), or GOG's `Bloodnet.bdn` with `Bloodnet.gog` (a raw
  2352-byte image). It is found next to the exe, in the game folder, the folder
  above it, or a folder `CD` one or two levels up; or set `cd_image=`.
- **GOG**: when the game folder has a `cloud_saves` folder, it is used the way
  GOG's DOSBox uses it: saves and changed settings go there, and files there
  are read before those of the game folder. Saves are shared with GOG's own
  launcher (and GOG Galaxy's cloud saves).

Put BloodNet-Enhanced.exe in the game folder (or set `gamedir=`); the log
says which version and CD image it found.

## Music

`music=` in the `[music]` section of the ini file chooses the music the game
plays; BloodNet Enhanced tells the game it has that card, so the game's own
SETUP need not be run again:

| `music=` | Music | Played by |
|---|---|---|
| `mt32` (default) | for the Roland MT-32 ("Roland LAPC-1") | `mt32_device=` |
| `gm` | General MIDI / GS ("Roland SCC-1") | `gm_device=` |
| `adlib` | FM synthesis (Sound Blaster) | the emulated OPL |
| `amiga` | the Amiga version's music (OctaMED modules) | libxmp |
| `none` | no music | |
| `game` | as chosen in the game's SETUP | |

`mt32_device=emulated` uses Munt with the MT-32 ROM files (`MT32_CONTROL.ROM`,
`MT32_PCM.ROM`); `gm_device=emulated` uses Nuked-SC55 with Sound Canvas ROM
files. The ROM folders are laid out as for DOSBox Staging: `mt32-roms` and
`soundcanvas-roms` (one folder per model, `soundcanvas_model=`, default
`SC-55-v1.21`). They are found next to the exe, in the game folder and the two
folders above it, and in DOSBox Staging's folder (`%LOCALAPPDATA%\DOSBox`).

`mt32_model=cm32l` (default) makes Munt emulate a CM-32L when `CM32L_CONTROL.ROM`
and `CM32L_PCM.ROM` are in `mt32-roms`: the CM-32L is the same synth as the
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

| MUSIC.ML (ROL-/SCC-/ADL-) | Amiga module |
|---|---|
| INT0 | intro |
| CHAR | chargen |
| GEN, GEN2 ... GEN5 | genmusic1 ... genmusic5 |
| COMB | combat |
| DEATH, DRAC, TURN, WIN, INC | death, drac, turn, win, inc |

`BloodNet-Enhanced.exe --setup` runs the game's own SETUP.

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
| Ctrl+F7 | Subtitles on/off (saved) |
| Ctrl+F11 / Ctrl+F12 | Slower / faster emulated PC (saved) |

The Windows mouse drives the game's own pointer, which stays under the
Windows pointer.

## Building

Cross-compiled on Linux with mingw-w64, a static SDL3 (3.4) and a static
libmt32emu from Munt (https://github.com/munt/munt, `mt32emu`, built with CMake
and `-Dlibmt32emu_SHARED=OFF`) and a static libxmp
(https://github.com/libxmp/libxmp, CMake with `-DBUILD_SHARED=OFF`). The Nuked-SC55 core is in
`third_party/nuked-sc55`, adapted to run without SDL2 (`sc55_api.inc`).

    ./build.sh            # Windows exe in build/win
    make -f headless.mk   # headless test runner in build (Linux)

`tools/headless.c` runs the game without a window from a script of key
presses, mouse moves and screenshots. `tests/difftest.py` compares the CPU
with Unicorn (QEMU) on random instructions.

## Licence

GPL-3.0-or-later. Nuked-OPL3 (LGPL-2.1+), Nuked-SC55 (GPL-2.0-or-later),
Munt (LGPL-2.1+), libxmp (MIT) and the DOSBox Staging shaders keep their own licences, see
`third_party`. BloodNet itself and the ROM files are not included.
