# BloodNet Enhanced

Version 1.0.0

Play **BloodNet** (MicroProse, 1994) on modern Windows without installing
DOSBox. You need your own copy of the game: the installed game folder
(`BLOODNET.COM`, `BLOODNET.CFG`, `SAVE`, ...), and for the CD version the CD
as an image file.


## Installation

BloodNet Enhanced works with the original CD-ROM and diskette release, as
well as current GOG / Steam-installations.

1. Unzip `BloodNet-Enhanced-1.0.0.zip` into the folder of the installed game
   (the folder with `BLOODNET.COM` and `BLOODNET.CFG`), such as or GOG's
   installation folder), or into the top folder of the Steam version, e.g.:
   (`steamapps\common\BloodNet`).
   
2. Start `BloodNet-Enhanced.exe`.

3. (optional) If you wish to use a CD image (`.iso`, `.cue`), put thus next
   to it, or set the location with `cd_image=` in `bloodnet-enhanced.ini`.

4. (optional) You can set an alternative directory with `gamedir=`.

On first start the program writes `bloodnet-enhanced.ini` next to the exe,
with a short explanation of every setting. The music card is chosen with
`music=` (see below). A message at the start tells you which version, image, 
music and ROM files were found.


### Music

The `music=`-setting in the `[game]` section of the ini file chooses the
music the game plays. Options are:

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
BloodNet Enhanced looks next to the .exe in the game folder and the two
folders above it, and in DOSBox Staging's folder (`%LOCALAPPDATA%\DOSBox`),
You can use the `mt32_roms=` and `soundcanvas_roms=` string in the .ini to
specify a folder yourself. When the ROM files or the MIDI port are not found,
the game plays its AdLib music.

### Amiga music

The `music=amiga` setting plays the (imho) superior music of the Amiga version.
The game will work with the original OctaMED-tracks by Andy Soar or MP3 
recordings of these files. 

**Where to find it.** The music is not included. The original OctaMED modules
are hosted on the 
[modland mirror](https://ftp.amigascne.org/mirrors/ftp.modland.com/pub/modules/OctaMED%20MMD1/Andy%20Soar/);
MP3 recordings of them are on
[GamesReplay](https://www.gamesreplay.net/gr/download/bloodnet-commodore-amiga-ost/)
and [KHInsider](https://downloads.khinsider.com/game-soundtracks/album/bloodnet-amiga)

## Subtitles

The CD version speaks its dialogue but dropped the diskette version's text
boxes. With `subtitles=1` (`[game]`, default; Ctrl+F7) each spoken line is
shown in a box in the style of the diskette version.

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
