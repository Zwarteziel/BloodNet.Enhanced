/* BloodNet Enhanced - MIDI synthesizers: Munt (MT-32), Nuked-SC55 (Sound
 * Canvas) and real MIDI ports (Windows, winmm). GPL-3.0-or-later. */
#include "music.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <mt32emu.h>
#include <xmp.h>
#include <dirent.h>
#include <ctype.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <windows.h>
#include <mmsystem.h>
#endif

/* the Nuked-SC55 core (third_party/nuked-sc55, C++ with C linkage) */
int sc55_open(const char *dir, char *err, int errlen);
void sc55_midi(const unsigned char *b, int n);
int sc55_render(short *out, int frames);

#define QUEUE 4096
typedef struct { double t; int len; uint8_t data[512]; } Event;

struct Synth {
    int kind;
    char name[160];
    int rate;
    /* Munt */
    mt32emu_context mt;
    /* SC-55: its own rate, resampled linearly */
    int src_rate; double src_pos; short src_prev[2], src_cur[2];
    int sc55_started;
    /* Amiga modules (libxmp) */
    xmp_context xmp; char (*paths)[1024]; char song[16];
    int loaded, playing;
    double off_t; int off_mask;   /* all-notes-off messages seen close together */
#ifdef _WIN32
    /* real port */
    HMIDIOUT out;
    HANDLE thread; CRITICAL_SECTION lock; volatile int quit;
    Event *q; int q_head, q_tail;
    double emu_ref, wall_ref;     /* emulated us <-> wall ms */
    int rev0; int sysex_delay_ms;
    uint8_t long_buf[1024];
#endif
};

int synth_kind(const Synth *s) { return s ? s->kind : SYNTH_NONE; }
const char *synth_name(const Synth *s) { return s ? s->name : ""; }

#ifdef _WIN32
static double wall_ms(void) {
    static LARGE_INTEGER f; LARGE_INTEGER c;
    if (!f.QuadPart) QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&c);
    return (double)c.QuadPart * 1000.0 / (double)f.QuadPart;
}
static void port_send(Synth *s, const Event *e) {
    if (e->data[0] == 0xF0) {
        MIDIHDR h; memset(&h, 0, sizeof h);
        memcpy(s->long_buf, e->data, (size_t)e->len);
        h.lpData = (LPSTR)s->long_buf; h.dwBufferLength = (DWORD)e->len;
        if (midiOutPrepareHeader(s->out, &h, sizeof h) == MMSYSERR_NOERROR) {
            midiOutLongMsg(s->out, &h, sizeof h);
            for (int i = 0; i < 500 && !(h.dwFlags & MHDR_DONE); i++) Sleep(1);
            midiOutUnprepareHeader(s->out, &h, sizeof h);
        }
        /* a first-generation MT-32 needs time to digest a SysEx message;
         * without it: "Exc. Buffer overflow" and wrong sounds */
        if (s->rev0) Sleep((DWORD)s->sysex_delay_ms);
    } else {
        DWORD m = e->data[0] | (e->len > 1 ? e->data[1] << 8 : 0) | (e->len > 2 ? e->data[2] << 16 : 0);
        midiOutShortMsg(s->out, m);
    }
}
static DWORD WINAPI port_thread(LPVOID arg) {
    Synth *s = arg;
    const double latency = 40.0;   /* ms: smooths out the emulation running in bursts */
    while (!s->quit) {
        EnterCriticalSection(&s->lock);
        if (s->q_head == s->q_tail) { LeaveCriticalSection(&s->lock); Sleep(1); continue; }
        Event e = s->q[s->q_head];
        double due = s->wall_ref + (e.t - s->emu_ref) / 1000.0 + latency;
        double now = wall_ms();
        if (now < due && due - now < 1000.0) { LeaveCriticalSection(&s->lock); Sleep(due - now > 2 ? 2 : 1); continue; }
        s->q_head = (s->q_head + 1) % QUEUE;
        LeaveCriticalSection(&s->lock);
        port_send(s, &e);
    }
    return 0;
}
#endif

void synth_list_ports(char *out, int outsz) {
    out[0] = 0;
#ifdef _WIN32
    UINT n = midiOutGetNumDevs();
    int o = 0;
    for (UINT i = 0; i < n; i++) {
        MIDIOUTCAPSA caps;
        if (midiOutGetDevCapsA(i, &caps, sizeof caps) == MMSYSERR_NOERROR)
            o += snprintf(out + o, (size_t)(outsz - o > 0 ? outsz - o : 0), "%s\"%s\"", o ? ", " : "", caps.szPname);
    }
#endif
}

static int contains_ci(const char *hay, const char *needle) {
    size_t n = strlen(needle);
    for (; *hay; hay++) {
        size_t i = 0;
        while (i < n && hay[i] && ((hay[i] | 32) == (needle[i] | 32))) i++;
        if (i == n) return 1;
    }
    return 0;
}

static int mt32_model_pref;   /* 0 = CM-32L if present, 1 = MT-32 */
void synth_set_mt32_model(int mt32) { mt32_model_pref = mt32 ? 1 : 0; }

Synth *synth_open(int kind, const char *arg, int rate, int rev0, char *err, int errlen) {
    Synth *s = calloc(1, sizeof *s);
    s->kind = kind; s->rate = rate;
    err[0] = 0;
    if (kind == SYNTH_MT32EMU) {
        mt32emu_report_handler_i rh = {0};
        s->mt = mt32emu_create_context(rh, NULL);
        char p[1200];
        int ok = 1;
        /* a matching pair: CM-32L (= LAPC-1, what BloodNet was written for) or MT-32 */
        static const char *sets[2][4] = {
            {"CM32L_CONTROL.ROM", "cm32l_control.rom", "CM32L_PCM.ROM", "cm32l_pcm.rom"},
            {"MT32_CONTROL.ROM", "mt32_control.rom", "MT32_PCM.ROM", "mt32_pcm.rom"}};
        int have_c = 0, have_p = 0;
        for (int k = 0; k < 2 && !(have_c && have_p); k++) {
            const char **set = sets[mt32_model_pref == 1 ? 1 - k : k];
            FILE *f; char c[1200] = "", q[1200] = "";
            for (int i = 0; i < 2 && !c[0]; i++) { snprintf(p, sizeof p, "%s/%s", arg, set[i]); if ((f = fopen(p, "rb"))) { fclose(f); strcpy(c, p); } }
            for (int i = 2; i < 4 && !q[0]; i++) { snprintf(p, sizeof p, "%s/%s", arg, set[i]); if ((f = fopen(p, "rb"))) { fclose(f); strcpy(q, p); } }
            if (!c[0] || !q[0]) continue;
            if (have_c || have_p) { mt32emu_free_context(s->mt); s->mt = mt32emu_create_context(rh, NULL); }
            have_c = mt32emu_add_rom_file(s->mt, c) == MT32EMU_RC_ADDED_CONTROL_ROM;
            have_p = mt32emu_add_rom_file(s->mt, q) == MT32EMU_RC_ADDED_PCM_ROM;
        }
        if (!have_c || !have_p) { snprintf(err, (size_t)errlen, "MT-32 ROMs not found in %s", arg); ok = 0; }
        if (ok) {
            mt32emu_set_stereo_output_samplerate(s->mt, rate);
            mt32emu_set_samplerate_conversion_quality(s->mt, MT32EMU_SRCQ_GOOD);
            if (mt32emu_open_synth(s->mt) != MT32EMU_RC_OK) { snprintf(err, (size_t)errlen, "MT-32 emulation could not start"); ok = 0; }
        }
        if (!ok) { mt32emu_free_context(s->mt); free(s); return NULL; }
        mt32emu_rom_info ri; mt32emu_get_rom_info(s->mt, &ri);
        const char *rd = ri.control_rom_description ? ri.control_rom_description : "MT-32";
        snprintf(s->name, sizeof s->name, "%s emulation (Munt, %s)", ri.control_rom_id && strstr(ri.control_rom_id, "cm32l") ? "CM-32L" : "MT-32", rd);
        return s;
    }
    if (kind == SYNTH_SC55) {
        static int sc55_in_use;
        if (sc55_in_use) { snprintf(err, (size_t)errlen, "Sound Canvas emulation already in use"); free(s); return NULL; }
        s->src_rate = sc55_open(arg, err, errlen);
        if (!s->src_rate) { free(s); return NULL; }
        sc55_in_use = 1;
        const char *b = strrchr(arg, '/'); const char *b2 = strrchr(arg, '\\');
        if (b2 > b) b = b2;
        snprintf(s->name, sizeof s->name, "Sound Canvas emulation (Nuked-SC55, %s)", b ? b + 1 : arg);
        return s;
    }
    if (kind == SYNTH_AMIGA) {
        s->paths = calloc(AMIGA_SONGS, sizeof *s->paths);
        int n = synth_amiga_scan(arg, s->paths);
        if (!n) { snprintf(err, (size_t)errlen, "no BloodNet Amiga modules in %s", arg); free(s->paths); free(s); return NULL; }
        s->xmp = xmp_create_context();
        snprintf(s->name, sizeof s->name, "Amiga music (libxmp, %d of %d modules)", n, AMIGA_SONGS);
        return s;
    }
#ifdef _WIN32
    if (kind == SYNTH_PORT) {
        UINT n = midiOutGetNumDevs(), id = (UINT)-1;
        for (UINT i = 0; i < n; i++) {
            MIDIOUTCAPSA caps;
            if (midiOutGetDevCapsA(i, &caps, sizeof caps) == MMSYSERR_NOERROR && contains_ci(caps.szPname, arg)) {
                id = i; snprintf(s->name, sizeof s->name, "MIDI port \"%s\"", caps.szPname); break;
            }
        }
        if (id == (UINT)-1) { snprintf(err, (size_t)errlen, "MIDI port \"%s\" not found", arg); free(s); return NULL; }
        if (midiOutOpen(&s->out, id, 0, 0, CALLBACK_NULL) != MMSYSERR_NOERROR) { snprintf(err, (size_t)errlen, "MIDI port \"%s\" could not be opened (in use?)", arg); free(s); return NULL; }
        s->rev0 = rev0; s->sysex_delay_ms = 40;
        s->q = calloc(QUEUE, sizeof(Event));
        InitializeCriticalSection(&s->lock);
        s->wall_ref = wall_ms(); s->emu_ref = 0;
        s->thread = CreateThread(NULL, 0, port_thread, s, 0, NULL);
        return s;
    }
#else
    (void)contains_ci; (void)rev0;
    if (kind == SYNTH_PORT) { snprintf(err, (size_t)errlen, "MIDI ports are only available on Windows"); free(s); return NULL; }
#endif
    snprintf(err, (size_t)errlen, "no synthesizer");
    free(s);
    return NULL;
}

void synth_msg(Synth *s, const uint8_t *msg, int len, double t_us) {
    if (!s || len <= 0) return;
    switch (s->kind) {
    case SYNTH_MT32EMU:
        if (msg[0] == 0xF0) mt32emu_play_sysex(s->mt, msg, (mt32emu_bit32u)len);
        else mt32emu_play_msg(s->mt, (mt32emu_bit32u)(msg[0] | (len > 1 ? msg[1] << 8 : 0) | (len > 2 ? msg[2] << 16 : 0)));
        break;
    case SYNTH_SC55:
        sc55_midi(msg, len);
        break;
    case SYNTH_AMIGA:
        /* the game's driver silences all 16 channels when the music stops */
        if (len == 3 && (msg[0] & 0xF0) == 0xB0 && msg[1] == 123) {
            if (t_us - s->off_t > 50000) s->off_mask = 0;
            s->off_t = t_us; s->off_mask |= 1 << (msg[0] & 15);
            if (s->off_mask == 0xFFFF && s->playing) { s->playing = 0; s->off_mask = 0; }
        }
        /* notes again after a stop: the music starts again */
        if (len == 3 && (msg[0] & 0xF0) == 0x90 && msg[2] && s->loaded && !s->playing) {
            xmp_restart_module(s->xmp); s->playing = 1;
        }
        break;
#ifdef _WIN32
    case SYNTH_PORT: {
        if (len > 512) return;
        EnterCriticalSection(&s->lock);
        int nt = (s->q_tail + 1) % QUEUE;
        if (nt != s->q_head) {
            Event *e = &s->q[s->q_tail];
            e->t = t_us; e->len = len; memcpy(e->data, msg, (size_t)len);
            s->q_tail = nt;
        }
        LeaveCriticalSection(&s->lock);
        break;
    }
#endif
    default: (void)t_us; break;
    }
}

void synth_render(Synth *s, int32_t *mix, int n, int vol) {
    if (!s || n <= 0) return;
    static short buf[8192 * 2];
    if (s->kind == SYNTH_MT32EMU) {
        while (n > 0) {
            int k = n > 8192 ? 8192 : n;
            mt32emu_render_bit16s(s->mt, buf, (mt32emu_bit32u)k);
            for (int i = 0; i < k * 2; i++) mix[i] += buf[i] * vol / 100;
            mix += k * 2; n -= k;
        }
    } else if (s->kind == SYNTH_AMIGA) {
        if (!s->playing) return;
        while (n > 0) {
            int k = n > 8192 ? 8192 : n;
            if (xmp_play_buffer(s->xmp, buf, k * 4, 0) != 0) { s->playing = 0; return; }
            /* the modules are mastered much louder than the MIDI synths: about -10 dB */
            for (int i = 0; i < k * 2; i++) mix[i] += buf[i] * vol * 32 / 10000;
            mix += k * 2; n -= k;
        }
    } else if (s->kind == SYNTH_SC55) {
        double step = (double)s->src_rate / s->rate;
        for (int i = 0; i < n; i++) {
            s->src_pos += step;
            while (s->src_pos >= 1.0) {
                s->src_pos -= 1.0;
                s->src_prev[0] = s->src_cur[0]; s->src_prev[1] = s->src_cur[1];
                sc55_render(s->src_cur, 1);
            }
            double f = s->src_pos;
            int l = (int)(s->src_prev[0] + (s->src_cur[0] - s->src_prev[0]) * f);
            int r = (int)(s->src_prev[1] + (s->src_cur[1] - s->src_prev[1]) * f);
            mix[i * 2] += l * vol / 100; mix[i * 2 + 1] += r * vol / 100;
        }
    }
}

void synth_sync_clock(Synth *s, double t_us) {
#ifdef _WIN32
    if (s && s->kind == SYNTH_PORT) {
        EnterCriticalSection(&s->lock);
        s->emu_ref = t_us; s->wall_ref = wall_ms();
        LeaveCriticalSection(&s->lock);
    }
#else
    (void)s; (void)t_us;
#endif
}

void synth_silence(Synth *s, double t_us) {
    if (!s) return;
    for (int ch = 0; ch < 16; ch++) {
        uint8_t m1[3] = {(uint8_t)(0xB0 | ch), 123, 0}, m2[3] = {(uint8_t)(0xB0 | ch), 120, 0};
        synth_msg(s, m1, 3, t_us); synth_msg(s, m2, 3, t_us);
    }
}

void synth_close(Synth *s) {
    if (!s) return;
    if (s->kind == SYNTH_MT32EMU) { mt32emu_close_synth(s->mt); mt32emu_free_context(s->mt); }
    if (s->kind == SYNTH_AMIGA) {
        if (s->loaded) { xmp_end_player(s->xmp); xmp_release_module(s->xmp); }
        xmp_free_context(s->xmp);
        free(s->paths);
    }
#ifdef _WIN32
    if (s->kind == SYNTH_PORT) {
        for (int i = 0; i < 300 && s->q_head != s->q_tail; i++) Sleep(1);   /* let the last messages go out */
        s->quit = 1;
        WaitForSingleObject(s->thread, 1000);
        midiOutReset(s->out);
        midiOutClose(s->out);
        DeleteCriticalSection(&s->lock);
        free(s->q);
    }
#endif
    free(s);
}

/* ------------------------------------------------------------------ Amiga */
static int amiga_sep = 70;
void synth_set_amiga(int separation) { amiga_sep = separation < 0 ? 0 : separation > 100 ? 100 : separation; }

/* The 13 songs: the name in MUSIC.ML (without ROL-/SCC-/ADL-), the module's
 * name on the Amiga ("blood net - <name>.mmd1"), other names it may have, and
 * its fingerprint as libxmp sees it: order length, patterns, duration in ms.
 * The fingerprint finds a module whatever the file is called. */
static const struct {
    const char *dos, *amiga, *alias[5];
    int len, pat, ms;
} amiga_song[AMIGA_SONGS] = {
    {"INT0",  "intro",     {"title", "theme", "opening"},            16, 10, 117120},
    {"CHAR",  "chargen",   {"character", "charactergen", "creation", "create"}, 18, 12, 138240},
    {"GEN",   "genmusic1", {"gen1", "general1", "generic1", "music1", "game1"}, 12,  6, 112640},
    {"GEN2",  "genmusic2", {"gen2", "general2", "generic2", "music2", "game2"},  5,  5,  38400},
    {"GEN3",  "genmusic3", {"gen3", "general3", "generic3", "music3", "game3"},  8,  6,  51200},
    {"GEN4",  "genmusic4", {"gen4", "general4", "generic4", "music4", "game4"},  3,  3,  27700},
    {"GEN5",  "genmusic5", {"gen5", "general5", "generic5", "music5", "game5"},  4,  4,  35420},
    {"COMB",  "combat",    {"fight", "battle"},                      14,  8, 107520},
    {"DEATH", "death",     {"dead", "gameover", "die"},               1,  1,  17280},
    {"DRAC",  "drac",      {"dracula"},                               4,  4,  28720},
    {"TURN",  "turn",      {NULL},                                    2,  2,  15440},
    {"WIN",   "win",       {"victory", "won", "winner"},              4,  5,  35407},
    {"INC",   "inc",       {NULL},                                    4,  2,  30720},
};

/* a file name reduced to lower-case letters and digits, without the
 * extension (.mmd1, .med ...), an Amiga-style prefix (med.intro) and the
 * game's name: "Blood Net - GenMusic1.MMD1" -> "genmusic1" */
static void norm_name(const char *in, char *out, int outsz) {
    char t[512]; int n = 0;
    for (const char *p = in; *p && n < (int)sizeof t - 1; p++) t[n++] = (char)tolower((unsigned char)*p);
    t[n] = 0;
    char *dot = strrchr(t, '.');
    if (dot && (!strncmp(dot, ".mmd", 4) || !strncmp(dot, ".med", 4) || !strncmp(dot, ".omed", 5) || !strcmp(dot, ".mod"))) *dot = 0;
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
/* which song a file name stands for, or -1 */
static int song_by_name(const char *file) {
    char n[512]; norm_name(file, n, sizeof n);
    if (!n[0]) return -1;
    for (int i = 0; i < AMIGA_SONGS; i++) if (ends_with(n, amiga_song[i].amiga)) return i;
    for (int i = 0; i < AMIGA_SONGS; i++)
        for (int j = 0; j < 5 && amiga_song[i].alias[j]; j++) if (ends_with(n, amiga_song[i].alias[j])) return i;
    return -1;
}
/* which song a module is, by its fingerprint, or -1 */
static int song_by_content(xmp_context x, const char *path) {
    if (xmp_test_module(path, NULL) != 0) return -2;          /* not a module */
    if (xmp_load_module(x, path) != 0) return -2;
    struct xmp_module_info mi; xmp_get_module_info(x, &mi);
    int r = -1;
    for (int i = 0; i < AMIGA_SONGS; i++) {
        int d = mi.seq_data[0].duration - amiga_song[i].ms; if (d < 0) d = -d;
        if (mi.mod->len == amiga_song[i].len && mi.mod->pat == amiga_song[i].pat && d * 50 <= amiga_song[i].ms) { r = i; break; }
    }
    xmp_release_module(x);
    return r;
}

int synth_amiga_scan(const char *dir, char (*paths)[1024]) {
    char tmp[AMIGA_SONGS][1024]; int by_content[AMIGA_SONGS] = {0};
    if (!paths) paths = tmp;
    for (int i = 0; i < AMIGA_SONGS; i++) paths[i][0] = 0;
    DIR *d = opendir(dir); struct dirent *e; int files = 0;
    if (!d) return 0;
    xmp_context x = xmp_create_context();
    while ((e = readdir(d)) && files < 2000) {
        if (e->d_name[0] == '.') continue;
        char p[1100]; struct stat st;
        snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        if (stat(p, &st) || !S_ISREG(st.st_mode)) continue;
        files++;
        if (st.st_size < 256 || st.st_size > 2 * 1024 * 1024) continue;   /* the modules are 25-75 KB */
        int byname = song_by_name(e->d_name);
        int bycont = song_by_content(x, p);
        if (bycont == -2) continue;                                       /* not a module at all */
        int song = bycont >= 0 ? bycont : byname;
        if (song < 0) continue;
        /* a module recognised by its content wins over one with the right name */
        if (paths[song][0] && (by_content[song] || bycont < 0)) continue;
        snprintf(paths[song], 1024, "%s", p);
        by_content[song] = bycont >= 0;
    }
    closedir(d);
    xmp_free_context(x);
    int n = 0;
    for (int i = 0; i < AMIGA_SONGS; i++) n += paths[i][0] != 0;
    return n;
}

void synth_song(Synth *s, const char *name) {
    if (!s || s->kind != SYNTH_AMIGA) return;
    const char *b = name;
    if (strlen(b) > 3) b += 3;           /* ROL-, SCC-, ADL- or ROL, SCC, ADL */
    if (*b == '-') b++;
    int song = -1;
    for (int i = 0; i < AMIGA_SONGS; i++) if (!strcmp(b, amiga_song[i].dos)) song = i;
    const char *key = song >= 0 ? amiga_song[song].amiga : NULL;
    if (s->loaded && key && !strcmp(s->song, key)) { xmp_restart_module(s->xmp); s->playing = 1; return; }
    if (s->loaded) { xmp_end_player(s->xmp); xmp_release_module(s->xmp); s->loaded = 0; }
    s->playing = 0; s->song[0] = 0;
    if (song < 0 || !s->paths[song][0]) return;
    if (xmp_load_module(s->xmp, s->paths[song]) != 0) return;
    if (xmp_start_player(s->xmp, s->rate, 0) != 0) { xmp_release_module(s->xmp); return; }
    xmp_set_player(s->xmp, XMP_PLAYER_INTERP, XMP_INTERP_SPLINE);
    xmp_set_player(s->xmp, XMP_PLAYER_MIX, amiga_sep);
    snprintf(s->song, sizeof s->song, "%s", key);
    s->loaded = 1; s->playing = 1;
}

const char *synth_amiga_file(const Synth *s, int song) {
    return s && s->kind == SYNTH_AMIGA && song >= 0 && song < AMIGA_SONGS ? s->paths[song] : "";
}
const char *synth_amiga_song_name(int song) { return song >= 0 && song < AMIGA_SONGS ? amiga_song[song].amiga : ""; }
