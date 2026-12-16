/* BloodNet Enhanced - where the game's MIDI music goes: an emulated MT-32
 * (Munt), an emulated Sound Canvas (Nuked-SC55) or a real MIDI port
 * (Windows), e.g. a Roland UM-ONE to a real MT-32 or Sound Canvas.
 * GPL-3.0-or-later. */
#ifndef BNE_MUSIC_H
#define BNE_MUSIC_H
#include <stdint.h>

enum { SYNTH_NONE = 0, SYNTH_MT32EMU, SYNTH_SC55, SYNTH_PORT, SYNTH_AMIGA };

typedef struct Synth Synth;

/* Opens a synthesizer. kind SYNTH_*; for SYNTH_MT32EMU and SYNTH_SC55 'arg'
 * is the ROM folder, for SYNTH_PORT (part of) the MIDI port's name, for
 * SYNTH_AMIGA the folder with the Amiga version's OctaMED modules.
 * rev0: wait after SysEx messages, for a real MT-32 of the first generation.
 * NULL on failure, with the reason in err. */
/* emulated MT-32: 0 = CM-32L ROMs when present (the LAPC-1 BloodNet was written for), 1 = MT-32 */
void synth_set_mt32_model(int mt32);
Synth *synth_open(int kind, const char *arg, int rate, int rev0, char *err, int errlen);
void synth_close(Synth *s);
int synth_kind(const Synth *s);
const char *synth_name(const Synth *s);
/* a complete MIDI message (short message or SysEx F0..F7), at emulated time t_us */
void synth_msg(Synth *s, const uint8_t *msg, int len, double t_us);
/* emulated synths: add n stereo frames at the output rate to mix */
void synth_render(Synth *s, int32_t *mix, int n, int volume_percent);
/* real ports: the emulated clock now corresponds to the wall clock now */
void synth_sync_clock(Synth *s, double t_us);
/* all notes off (when the program ends) */
void synth_silence(Synth *s, double t_us);

/* SYNTH_AMIGA: the game loaded song 'name' from MUSIC.ML (e.g. "ROL-GEN2"):
 * play the Amiga module that belongs to it. The MIDI messages themselves are
 * only used to see when the game stops and restarts the music. */
void synth_song(Synth *s, const char *name);
/* The Amiga modules: 13 songs. synth_amiga_scan looks in one folder for them,
 * by content (whatever the files are called) and else by name, fills paths
 * (may be NULL) and returns how many it found. */
#define AMIGA_SONGS 13
int synth_amiga_scan(const char *dir, char (*paths)[1024]);
const char *synth_amiga_file(const Synth *s, int song);    /* "" = not found */
const char *synth_amiga_song_name(int song);
/* Amiga modules: stereo separation 0-100 (100 = hard left/right, as on an Amiga) */
void synth_set_amiga(int separation);

/* MIDI output ports of the system, for the log ("" if none) */
void synth_list_ports(char *out, int outsz);

#endif
