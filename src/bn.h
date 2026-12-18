/* BloodNet Enhanced - the game profile's state and the functions of its
 * modules. The PC itself is the core's (ZWZ.DOS.Enhanced.Core).
 * GPL-3.0-or-later. */
#ifndef BNE_BN_H
#define BNE_BN_H
#include <stdint.h>
#include <stdio.h>
#include "machine.h"
#include "midi.h"
#include "mod.h"
#include "stream.h"

#define AMIGA_SONGS 13

typedef struct BNState {
    int disk_version;          /* INTRO.DAT and CHARGEN.DAT in the game folder */
    /* the music card the game is told it has: byte 11 of BLOODNET.CFG as
     * the game reads it (-1 = as in the file; see music.c) */
    int cfg_music;
    /* MUSIC.ML: its directory as the game read it (music.c) */
    uint32_t ml_dir_pos, ml_off[64]; char ml_name[64][9]; int ml_n;
    /* music=amiga: the Amiga version's modules (or recordings of them as
     * MP3), played instead of the MIDI music (the MIDI goes nowhere: it only
     * says when the music stops) */
    int amiga;
    char amiga_path[AMIGA_SONGS][1024], amiga_mp3[AMIGA_SONGS][1024];
    ModPlayer *mod;
    StreamPlayer *stream;
    int am_song, am_playing, am_sep, am_volume, am_mp3;
    double am_off_t; int am_off_mask;
    /* the CD version: subtitles for the speech (subtitles.c) */
    struct Subs *subs; int subtitles;
} BNState;
extern BNState S;

/* music.c */
void bn_file_read(Machine *m, const char *path, unsigned done);   /* GAME.file_event FILE_READ */
int bn_midi_filter(Machine *m, uint8_t *msg, int len);
void bn_audio_mix(Machine *m, int32_t *mix, int n);
/* the Amiga music in a folder: modules by content (whatever the files are
 * called), else by name, and MP3 recordings by name; paths and mp3 may be
 * NULL. Returns for how many songs there is music (a module or an MP3). */
int bn_amiga_scan(const char *dir, char (*paths)[1024], char (*mp3)[1024]);
const char *bn_amiga_song_name(int song);
#endif
