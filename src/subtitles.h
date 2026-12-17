/* BloodNet Enhanced - subtitles for the CD version's speech. GPL-3.0-or-later. */
#ifndef BNE_SUBTITLES_H
#define BNE_SUBTITLES_H
#include <stdint.h>
typedef struct Subs Subs;
struct Machine;
Subs *subs_create(void);
void subs_destroy(Subs *s);
/* the game read n bytes at pos of SOUND\SPEECH.SL / DATA\BN.TFD */
void subs_speech_read(struct Machine *m, uint32_t pos, const uint8_t *buf, uint32_t n, uint32_t file_size);
void subs_tfd_read(struct Machine *m, uint32_t pos, const uint8_t *buf, uint32_t n);
/* draws the current subtitle into a 320x200 frame (0xAABBGGRR pixels) */
void subs_draw(struct Machine *m, uint32_t *px, int w, int h);
void bn_subs_file_read(struct Machine *m, const char *path, unsigned done);
#endif
