/* BloodNet Enhanced - the music: which card the game is told it has, and
 * the Amiga version's music in place of the DOS music. GPL-3.0-or-later.
 *
 * BLOODNET.CFG, byte 11: the music card (0 none, 1 Roland SCC-1 (GM/GS),
 * 2 Roland LAPC-1 (MT-32), 3 Wave Blaster, 4 AdLib, 5 Sound Blaster FM,
 * 6 Covox, 7 Pro AudioSpectrum). The profile changes it as the game reads
 * the file (music= in the ini file), so the file itself stays as it is.
 *
 * MUSIC.ML: a word (number of songs), a dword (offset of the directory),
 * the MIDI files, and the directory: per song a dword offset and an 8-byte
 * name ("ROL-GEN2", "SCCDEATH", "ADL-INT0": three versions of 13 songs). The
 * game reads the header, the directory and then one whole song; with
 * music=amiga the Amiga module of that song plays instead, repeated until
 * the game's music driver stops the music. Without the module, a recording
 * of it as MP3 plays (as a soundtrack release has them: "08_Cyberspace.mp3"),
 * repeated at the song's length, so the fade-out at the end is not heard. */
#include <ctype.h>
#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "bn.h"
#include "hle.h"

/* ------------------------------------------------------------------ reads */
static const char *base_name(const char *p) {
    const char *b = p;
    for (; *p; p++) if (*p == '\\' || *p == '/' || *p == ':') b = p + 1;
    return b;
}
static uint32_t rd32(const uint8_t *b) { return b[0] | b[1] << 8 | b[2] << 16 | (uint32_t)b[3] << 24; }

static void song_start(Machine *m, const char *name);

/* After a read (GameInfo.file_event, FILE_READ): the game's registers are
 * still those of the call, so DS:DX is the buffer and BX the handle. */
void bn_file_read(Machine *m, const char *path, unsigned done) {
    const char *b = base_name(path);
    int is_cfg = !strcasecmp(b, "BLOODNET.CFG"), is_ml = !strcasecmp(b, "MUSIC.ML");
    if (!is_cfg && !is_ml) return;
    CPU *c = &m->cpu;
    int h = CPU_W(c, BX);
    if (h < 0 || h >= MAX_FILES || !m->files[h].used) return;
    DosFile *f = &m->files[h];
    uint32_t after = f->iso_entry >= 0 ? f->pos : (uint32_t)ftell(f->f);
    uint32_t pos = after - done;
    uint32_t buf = ((uint32_t)c->s[DS] << 4) + CPU_W(c, DX);
    if (is_cfg) {
        if (S.cfg_music >= 0 && pos <= 11 && pos + done > 11) mem_wb(c, buf + 11 - pos, (uint8_t)S.cfg_music);
        return;
    }
    uint8_t hd[12];
    if (pos == 0 && done >= 6) {
        for (int i = 0; i < 6; i++) hd[i] = mem_rb(c, buf + i);
        S.ml_dir_pos = rd32(hd + 2);
        return;
    }
    if (pos == S.ml_dir_pos && pos) {
        S.ml_n = 0;
        for (uint32_t i = 0; i + 12 <= done && S.ml_n < 64; i += 12) {
            for (int k = 0; k < 12; k++) hd[k] = mem_rb(c, buf + i + k);
            S.ml_off[S.ml_n] = rd32(hd);
            memcpy(S.ml_name[S.ml_n], hd + 4, 8); S.ml_name[S.ml_n][8] = 0;
            S.ml_n++;
        }
        return;
    }
    for (int i = 0; i < S.ml_n; i++) if (S.ml_off[i] == pos) {
        machine_logf(m, 1, "music: song %s\n", S.ml_name[i]);
        if (S.amiga) song_start(m, S.ml_name[i]);
        return;
    }
}

/* ------------------------------------------------------------------ Amiga */
/* The 13 songs: the name in MUSIC.ML (without ROL-/SCC-/ADL-), the module's
 * name on the Amiga ("blood net - <name>.mmd1"), other names it may have (the
 * soundtrack's titles too: the third and fourth "In-Game Music" are
 * genmusic4 and genmusic5, "Cyberspace" is genmusic3), its fingerprint as
 * libxmp sees it (order length, patterns, duration in ms; it finds a module
 * whatever the file is called), and the length of one pass of the song in a
 * recording (an Amiga plays about 0.4% slower than libxmp). */
static const struct {
    const char *dos, *amiga, *alias[8];
    int len, pat, ms, rec_ms;
} song[AMIGA_SONGS] = {
    {"INT0",  "intro",     {"title", "theme", "opening"},                                       16, 10, 117120, 117570},
    {"CHAR",  "chargen",   {"character", "charactergen", "creation", "create", "charactergeneration"}, 18, 12, 138240, 138770},
    {"GEN",   "genmusic1", {"gen1", "general1", "generic1", "music1", "game1", "ingamemusic1"},  12,  6, 112640, 113070},
    {"GEN2",  "genmusic2", {"gen2", "general2", "generic2", "music2", "game2", "ingamemusic2"},   5,  5,  38400,  39510},
    {"GEN3",  "genmusic3", {"gen3", "general3", "generic3", "music3", "game3", "cyberspace"},     8,  6,  51200,  51395},
    {"GEN4",  "genmusic4", {"gen4", "general4", "generic4", "music4", "game4", "ingamemusic3"},   3,  3,  27700,  27805},
    {"GEN5",  "genmusic5", {"gen5", "general5", "generic5", "music5", "game5", "ingamemusic4"},   4,  4,  35420,  35540},
    {"COMB",  "combat",    {"fight", "battle"},                                                 14,  8, 107520, 107930},
    {"DEATH", "death",     {"dead", "gameover", "die"},                                          1,  1,  17280,  17370},
    {"DRAC",  "drac",      {"dracula", "transformation"},                                        4,  4,  28720,  28810},
    {"TURN",  "turn",      {NULL},                                                               2,  2,  15440,  15460},
    {"WIN",   "win",       {"victory", "won", "winner"},                                         4,  5,  35407,  35540},
    {"INC",   "inc",       {NULL},                                                               4,  2,  30720,  30840},
};
/* The recordings known (a soundtrack release, "01_Intro.mp3" ...): the
 * length and an FNV-1a hash of their audio, without the tags (ID3v2, ID3v1,
 * APEv2) and the encoder's Info frame, so they are found whatever they are
 * called and however they are tagged. */
static const struct { long len; uint64_t hash; int song; } known_mp3[] = {
    {4191216, 0xcb63939468acbe77ULL, 0},  /* 01_Intro */
    { 825456, 0x472b80a2665714b4ULL, 9},  /* 02_Transformation: drac */
    {4777440, 0xcf6dbca74549915cULL, 1},  /* 03_Character Generation */
    {6448176, 0xb65eafb899911347ULL, 2},  /* 04_In-Game Music #1: genmusic1 */
    {3251952, 0x9bf7c89febe994ccULL, 3},  /* 05_In-Game Music #2: genmusic2 */
    {1670736, 0xbc4d34cbf2a5d097ULL, 5},  /* 06_In-Game Music #3: genmusic4 */
    {1103520, 0xc871fff851150bafULL, 6},  /* 07_In-Game Music #4: genmusic5 */
    {3633192, 0x04a1d7f8ab971460ULL, 4},  /* 08_Cyberspace: genmusic3 */
    {6567840, 0xea6fa9260c319680ULL, 7},  /* 09_Combat */
    {2012112, 0x23e1d05ee04a5ceeULL, 12}, /* 10_Inc */
    { 441168, 0xb736e064ae80610dULL, 10}, /* 11_Turn */
    {1078224, 0xf38a28c488e86698ULL, 11}, /* 12_Win */
    { 474480, 0x32e65a05c1e63ecfULL, 8},  /* 13_Death */
};

/* where an MP3's audio is: without its tags and the Info/Xing/VBRI frame */
static int mp3_audio(FILE *f, long *a, long *b) {
    unsigned char h[32];
    fseek(f, 0, SEEK_END); *b = ftell(f); *a = 0;
    fseek(f, 0, SEEK_SET);
    while (fread(h, 1, 10, f) == 10 && !memcmp(h, "ID3", 3)) {
        long n = (long)(h[6] & 127) << 21 | (h[7] & 127) << 14 | (h[8] & 127) << 7 | (h[9] & 127);
        *a += 10 + n + ((h[5] & 0x10) ? 10 : 0);
        fseek(f, *a, SEEK_SET);
    }
    for (int again = 1; again && *b - *a > 128; ) {
        again = 0;
        fseek(f, *b - 128, SEEK_SET);
        if (fread(h, 1, 3, f) == 3 && !memcmp(h, "TAG", 3)) { *b -= 128; again = 1; continue; }
        fseek(f, *b - 32, SEEK_SET);
        if (fread(h, 1, 32, f) == 32 && !memcmp(h, "APETAGEX", 8)) {
            long n = h[12] | h[13] << 8 | h[14] << 16 | (long)h[15] << 24;
            *b -= n + ((h[23] & 0x80) ? 32 : 0); again = 1;
        }
    }
    unsigned char fh[4];
    fseek(f, *a, SEEK_SET);
    if (fread(fh, 1, 4, f) == 4 && fh[0] == 0xFF && (fh[1] & 0xE0) == 0xE0) {
        static const int br1[16] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0};
        static const int br2[16] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0};
        static const int sr[4] = {44100, 48000, 32000, 0};
        int ver = (fh[1] >> 3) & 3, layer = (fh[1] >> 1) & 3, bri = fh[2] >> 4, sri = (fh[2] >> 2) & 3, pad = (fh[2] >> 1) & 1;
        if (layer == 1 && bri && bri < 15 && sri < 3) {   /* layer III */
            int rate = sr[sri] >> (ver == 3 ? 0 : ver == 2 ? 1 : 2), kbps = ver == 3 ? br1[bri] : br2[bri];
            long len = (ver == 3 ? 144000L : 72000L) * kbps / rate + pad;
            unsigned char fr[200]; size_t k = fread(fr, 1, sizeof fr, f);
            for (size_t i = 0; i + 4 <= k; i++)
                if (!memcmp(fr + i, "Xing", 4) || !memcmp(fr + i, "Info", 4) || !memcmp(fr + i, "VBRI", 4)) { *a += len; break; }
        }
    }
    return *b > *a ? 0 : -1;
}
/* the song of a known recording, else -1 (only hashed when the length fits) */
static int song_by_hash(const char *path) {
    FILE *f = fopen(path, "rb");
    long a, b; int s = -1;
    if (!f) return -1;
    if (!mp3_audio(f, &a, &b)) {
        int cand = 0;
        for (size_t i = 0; i < sizeof known_mp3 / sizeof known_mp3[0]; i++) cand |= known_mp3[i].len == b - a;
        if (cand) {
            uint64_t h = 1469598103934665603ULL;
            static unsigned char buf[65536];
            long left = b - a;
            fseek(f, a, SEEK_SET);
            while (left > 0) {
                size_t k = fread(buf, 1, left > (long)sizeof buf ? sizeof buf : (size_t)left, f);
                if (!k) break;
                for (size_t j = 0; j < k; j++) { h ^= buf[j]; h *= 1099511628211ULL; }
                left -= (long)k;
            }
            for (size_t i = 0; i < sizeof known_mp3 / sizeof known_mp3[0]; i++)
                if (known_mp3[i].len == b - a && known_mp3[i].hash == h) s = known_mp3[i].song;
        }
    }
    fclose(f);
    return s;
}

const char *bn_amiga_song_name(int i) { return i >= 0 && i < AMIGA_SONGS ? song[i].amiga : ""; }

/* a file name reduced to lower-case letters and digits, without the
 * extension (.mmd1, .med ...), an Amiga-style prefix (med.intro) and the
 * game's name: "Blood Net - GenMusic1.MMD1" -> "genmusic1" */
static void norm_name(const char *in, char *out, int outsz) {
    char t[512]; int n = 0;
    for (const char *p = in; *p && n < (int)sizeof t - 1; p++) t[n++] = (char)tolower((unsigned char)*p);
    t[n] = 0;
    char *dot = strrchr(t, '.');
    if (dot && (!strncmp(dot, ".mmd", 4) || !strncmp(dot, ".med", 4) || !strncmp(dot, ".omed", 5) || !strcmp(dot, ".mod") || !strcmp(dot, ".mp3"))) *dot = 0;
    if (!strncmp(t, "med.", 4) || !strncmp(t, "mmd.", 4) || !strncmp(t, "mod.", 4)) memmove(t, t + 4, strlen(t + 4) + 1);
    int k = 0;
    for (char *p = t; *p && k < outsz - 1; p++) if (isalnum((unsigned char)*p)) out[k++] = *p;
    out[k] = 0;
    char *b;
    while ((b = strstr(out, "bloodnet"))) memmove(b, b + 8, strlen(b + 8) + 1);
}
static int ends_with(const char *s, const char *e) {
    size_t a = strlen(s), b = strlen(e);
    return a >= b && !strcmp(s + a - b, e);
}
/* the song whose name (or other name) the file name ends with; the longest
 * wins ("ingamemusic3" is genmusic4, though it ends with genmusic3's "music3") */
static int song_by_name(const char *file) {
    char n[512]; norm_name(file, n, sizeof n);
    if (!n[0]) return -1;
    int best = -1; size_t bl = 0;
    for (int i = 0; i < AMIGA_SONGS; i++) {
        if (ends_with(n, song[i].amiga) && strlen(song[i].amiga) > bl) { best = i; bl = strlen(song[i].amiga); }
        for (int j = 0; j < 8 && song[i].alias[j]; j++)
            if (ends_with(n, song[i].alias[j]) && strlen(song[i].alias[j]) > bl) { best = i; bl = strlen(song[i].alias[j]); }
    }
    return best;
}
/* -2 = not a module, -1 = a module that is none of the 13 */
static int song_by_content(const char *path) {
    int len, pat, ms;
    if (mod_info(path, &len, &pat, &ms)) return -2;
    for (int i = 0; i < AMIGA_SONGS; i++) {
        int d = ms - song[i].ms; if (d < 0) d = -d;
        if (len == song[i].len && pat == song[i].pat && d * 50 <= song[i].ms) return i;
    }
    return -1;
}

int bn_amiga_scan(const char *dir, char (*paths)[1024], char (*mp3)[1024]) {
    static char tmp[AMIGA_SONGS][1024], tmp3[AMIGA_SONGS][1024];
    int by_content[AMIGA_SONGS] = {0}, mp3_by_hash[AMIGA_SONGS] = {0};
    if (!paths) paths = tmp;
    if (!mp3) mp3 = tmp3;
    for (int i = 0; i < AMIGA_SONGS; i++) paths[i][0] = mp3[i][0] = 0;
    DIR *d = opendir(dir); struct dirent *e; int files = 0;
    if (!d) return 0;
    while ((e = readdir(d)) && files < 2000) {
        if (e->d_name[0] == '.') continue;
        char p[1100]; struct stat st;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (stat(p, &st) || !S_ISREG(st.st_mode)) continue;
        files++;
        const char *x = strrchr(e->d_name, '.');
        if (x && !strcasecmp(x, ".mp3")) {   /* a recording: a known one by its audio, else by its name */
            int byhash = song_by_hash(p);
            int s = byhash >= 0 ? byhash : song_by_name(e->d_name);
            if (s < 0 || (mp3[s][0] && (mp3_by_hash[s] || byhash < 0)) || stream_test(p)) continue;
            snprintf(mp3[s], 1024, "%s", p);
            mp3_by_hash[s] = byhash >= 0;
            continue;
        }
        if (st.st_size < 256 || st.st_size > 2 * 1024 * 1024) continue;   /* the modules are 25-75 KB */
        int byname = song_by_name(e->d_name);
        int bycont = song_by_content(p);
        if (bycont == -2) continue;
        int s = bycont >= 0 ? bycont : byname;
        if (s < 0) continue;
        /* a module recognised by its content wins over one with the right name */
        if (paths[s][0] && (by_content[s] || bycont < 0)) continue;
        snprintf(paths[s], 1024, "%s", p);
        by_content[s] = bycont >= 0;
    }
    closedir(d);
    int n = 0;
    for (int i = 0; i < AMIGA_SONGS; i++) n += paths[i][0] || mp3[i][0];
    return n;
}

static void am_restart(void) {
    if (S.am_mp3) stream_restart(S.stream); else mod_restart(S.mod);
    S.am_playing = 1;
}
static void song_start(Machine *m, const char *name) {
    const char *b = name;
    if (strlen(b) > 3) b += 3;           /* ROL-, SCC-, ADL- or ROL, SCC, ADL */
    if (*b == '-') b++;
    int s = -1;
    for (int i = 0; i < AMIGA_SONGS; i++) if (!strcmp(b, song[i].dos)) s = i;
    machine_audio_sync(m);   /* the sound up to now with the music before */
    if (s >= 0 && s == S.am_song && S.am_playing >= 0) { am_restart(); return; }
    mod_stop(S.mod); stream_stop(S.stream);
    S.am_song = -1; S.am_playing = 0;
    if (s < 0) return;
    if (S.amiga_path[s][0] && !mod_play(S.mod, S.amiga_path[s], S.am_sep)) S.am_mp3 = 0;   /* the module if there is one */
    else if (S.amiga_mp3[s][0] && !stream_play(S.stream, S.amiga_mp3[s], song[s].rec_ms)) S.am_mp3 = 1;
    else return;
    S.am_song = s; S.am_playing = 1;
}

/* The game's music driver silences all 16 channels when the music stops,
 * and plays notes again when it starts. The MIDI itself goes nowhere. */
int bn_midi_filter(Machine *m, uint8_t *msg, int len) {
    static FILE *lf; static int li;   /* BNE_MIDILOG=<file>: every MIDI message, for tests */
    if (!li) { li = 1; if (getenv("BNE_MIDILOG")) lf = fopen(getenv("BNE_MIDILOG"), "w"); }
    if (lf) { fprintf(lf, "%10.3f", m->time_us / 1e6); for (int i = 0; i < len; i++) fprintf(lf, " %02X", msg[i]); fputc('\n', lf); fflush(lf); }
    if (!S.amiga) return 1;
    double t = m->time_us;
    if (len == 3 && (msg[0] & 0xF0) == 0xB0 && msg[1] == 123) {
        if (t - S.am_off_t > 50000) S.am_off_mask = 0;
        S.am_off_t = t; S.am_off_mask |= 1 << (msg[0] & 15);
        if (S.am_off_mask == 0xFFFF && S.am_playing) { machine_audio_sync(m); S.am_playing = 0; S.am_off_mask = 0; }
    }
    if (len == 3 && (msg[0] & 0xF0) == 0x90 && msg[2] && S.am_song >= 0 && !S.am_playing) {
        machine_audio_sync(m);
        am_restart();
    }
    return 0;
}

/* the modules (and their recordings) are mastered much louder than the MIDI
 * synths: about -10 dB */
void bn_audio_mix(Machine *m, int32_t *mix, int n) {
    if (!S.amiga || !S.am_playing) return;
    if (S.am_mp3) stream_render(S.stream, mix, n, m->music_volume * 25 / 100);   /* the recordings: 2 dB louder still */
    else mod_render(S.mod, mix, n, m->music_volume * 32 / 100);
}
