/* BloodNet Enhanced - game profile for ZWZ.DOS.Enhanced.Core (see
 * core/game.h). GPL-3.0-or-later.
 *
 * BloodNet (MicroProse, 1993/1994), the diskette and the CD-ROM version.
 * BLOODNET.COM starts SETUP.EXE (a check), INTRO.DAT, CHARGEN.DAT and
 * BLOODNET.DAT; the CD version runs those from the CD. The game asks for
 * EMS, a Sound Blaster and a music card (BLOODNET.CFG). */
#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include "bn.h"
#include "subtitles.h"
#include "hle.h"
#include "iso9660.h"
#include "game.h"
#include "host.h"
#include "version.h"

/* SDL values the profile uses (SDL_Scancode, SDL_Keymod), so that it does not
 * need the SDL headers (the test runner has no SDL) */
enum { SC_F7 = 64 };
#define KMOD_CTRL 0x00C0

BNState S;

#define LOG_NAME "bloodnet-enhanced.log"

/* ------------------------------------------------------------------ settings */
/* music=: the card BLOODNET.CFG says the game has, and where its music goes */
enum { MUSIC_GAME = 0, MUSIC_MT32, MUSIC_GM, MUSIC_ADLIB, MUSIC_NONE, MUSIC_AMIGA, MUSIC_COUNT };
static const char *music_names[] = {"game", "mt32", "gm", "adlib", "none", "amiga"};

static struct {
    char cd_image[1024]; int cd_drive;
    int music, mt32_model, mt32_rev0, music_volume, amiga_sep, sc_filter, subtitles;
    char mt32_device[128], gm_device[128], mt32_roms[1024], sc_roms[1024], sc_model[64], amiga_dir[1024];
} SC;

static void defaults(Config *c) {
    memset(&SC, 0, sizeof SC);
    SC.cd_drive = 3;
    SC.music = MUSIC_ADLIB;   /* Vincent: AdLib is the default music */
    strcpy(SC.mt32_device, "emulated"); strcpy(SC.gm_device, "emulated");
    strcpy(SC.sc_model, "SC-55-v1.21");
    SC.sc_filter = 11000;
    SC.subtitles = 1;
    SC.mt32_rev0 = 1;
    SC.music_volume = 100;
    SC.amiga_sep = 70;
    /* the gamepad: A and B are the mouse buttons, the right stick the pointer */
    strcpy(c->pad[0], "click");    /* A */
    strcpy(c->pad[1], "rclick");   /* B */
    strcpy(c->pad[3], "SPACE");    /* Y */
    strcpy(c->pad[4], "ESC");      /* Back */
    strcpy(c->pad[6], "ENTER");    /* Start */
}

static const char *sc_filter_str(void) {
    static char b[16];
    if (SC.sc_filter == 11000) return "on";
    if (SC.sc_filter <= 0) return "off";
    snprintf(b, sizeof b, "%d", SC.sc_filter); return b;
}
static void ini_write(FILE *f, const Config *c) {
    (void)c;
    fprintf(f,
        "; The BloodNet CD as an image file: .iso, .cue/.bin, or GOG's Bloodnet.bdn (with\n"
        "; Bloodnet.gog). Empty = look next to this program, in the game folder, the folder\n"
        "; above it, and a folder CD one or two levels up. The diskette version needs no CD.\n"
        "cd_image=%s\n"
        "; Drive letter of the CD (as chosen when the game was installed).\n"
        "cd_drive=%c\n"
        "; CD version: the spoken lines as text, in boxes like the diskette version's.\n"
        "; 1 = on, 0 = off (Ctrl+F7 switches and saves it here).\n"
        "subtitles=%d\n", SC.cd_image, 'A' + SC.cd_drive, SC.subtitles);
    fprintf(f,
        "; The music the game plays:\n"
        ";   adlib = FM music (Sound Blaster)\n"
        ";   mt32  = for a Roland MT-32 (\"Roland LAPC-1\" in the game's SETUP)\n"
        ";   gm    = General MIDI for a Roland Sound Canvas (\"Roland SCC-1\" in SETUP)\n"
        ";   amiga = the music of the Amiga version (OctaMED modules or MP3s, see amiga_music)\n"
        ";   none  = no music\n"
        ";   game  = as chosen in the game's own SETUP.\n"
        "; mt32 and gm play AdLib music when their ROM files or MIDI port are not found.\n"
        "music=%s\n"
        "; Where the MT-32 music goes: emulated (Munt, needs the MT-32 ROM files) or the name\n"
        "; (or part of it) of a MIDI port, e.g. UM-ONE for a real MT-32. The MIDI ports of\n"
        "; this PC are listed in " LOG_NAME ".\n"
        "mt32_device=%s\n"
        "; Which synth Munt emulates: cm32l (the CM-32L, the same as the Roland LAPC-1 the\n"
        "; game was written for; needs CM32L_CONTROL.ROM and CM32L_PCM.ROM) or mt32 (the\n"
        "; original MT-32). Without CM-32L ROMs the MT-32 ROMs are used.\n"
        "mt32_model=%s\n"
        "; Where the General MIDI music goes: emulated (Nuked-SC55, needs Sound Canvas ROM\n"
        "; files) or the name of a MIDI port, e.g. UM-ONE for a real Sound Canvas.\n"
        "; none (both): the MIDI goes nowhere (for tests).\n"
        "gm_device=%s\n"
        "; Folders with the ROM files, laid out as for DOSBox Staging: mt32-roms with\n"
        "; the MT-32 and/or CM-32L ROM files, soundcanvas-roms with a folder per model.\n"
        "; Empty = look for mt32-roms and soundcanvas-roms next to this program, in the game\n"
        "; folder and the folders above it, and in DOSBox Staging's own folder.\n"
        "mt32_roms=%s\n"
        "soundcanvas_roms=%s\n"
        "; The Sound Canvas model: the name of its folder in soundcanvas-roms.\n"
        "soundcanvas_model=%s\n"
        "; The Sound Canvas's analog output filter (first order low-pass, as in DOSBox\n"
        "; Staging): on (11000 Hz), off, or a cut-off in Hz.\n"
        "soundcanvas_filter=%s\n"
        "; 1 = a pause after each SysEx message, which a real MT-32 of the first generation\n"
        "; needs (\"Exc. Buffer overflow\" otherwise). Only used for a MIDI port.\n"
        "mt32_rev0=%d\n",
        music_names[SC.music], SC.mt32_device, SC.mt32_model ? "mt32" : "cm32l", SC.gm_device,
        SC.mt32_roms, SC.sc_roms, SC.sc_model, sc_filter_str(), SC.mt32_rev0);
    fprintf(f,
        "; The folder with the Amiga version's music (\"blood net - intro.mmd1\" etc.).\n"
        "; Empty = search this program's folder, the game folder, the two folders above it\n"
        "; and the folders inside these. The modules are recognised by their content, so\n"
        "; their file names do not matter. Recordings as MP3 (a soundtrack release:\n"
        "; \"01_Intro.mp3\" ...) play where a song's module is missing; that release's\n"
        "; files are recognised by their audio, other MP3s by their names. Which file\n"
        "; plays which song is in the log.\n"
        "amiga_music=%s\n"
        "; Stereo separation of the Amiga music, 0-100 (100 = fully left/right, as on an Amiga).\n"
        "amiga_separation=%d\n"
        "; Volume of the emulated MT-32 / Sound Canvas / Amiga music, in percent.\n"
        "music_volume=%d\n",
        SC.amiga_dir, SC.amiga_sep, SC.music_volume);
}

static int ini_read(Config *c, const char *k, const char *v) {
    if (!strcasecmp(k, "cycles")) { double cy = atof(v); if (cy >= 1000) c->mips = cy / 1000.0; }   /* before 0.6.0 */
    else if (!strcasecmp(k, "cd_image")) snprintf(SC.cd_image, sizeof SC.cd_image, "%s", v);
    else if (!strcasecmp(k, "cd_drive")) { if (isalpha((unsigned char)v[0])) SC.cd_drive = toupper((unsigned char)v[0]) - 'A'; }
    else if (!strcasecmp(k, "music")) { for (int i = 0; i < MUSIC_COUNT; i++) if (!strcasecmp(v, music_names[i])) SC.music = i; }
    else if (!strcasecmp(k, "mt32_device")) snprintf(SC.mt32_device, sizeof SC.mt32_device, "%s", v);
    else if (!strcasecmp(k, "gm_device")) snprintf(SC.gm_device, sizeof SC.gm_device, "%s", v);
    else if (!strcasecmp(k, "mt32_model")) SC.mt32_model = !strcasecmp(v, "mt32") || !strcasecmp(v, "mt-32");
    else if (!strcasecmp(k, "mt32_roms")) snprintf(SC.mt32_roms, sizeof SC.mt32_roms, "%s", v);
    else if (!strcasecmp(k, "soundcanvas_roms")) snprintf(SC.sc_roms, sizeof SC.sc_roms, "%s", v);
    else if (!strcasecmp(k, "soundcanvas_filter")) SC.sc_filter = !strcasecmp(v, "on") ? 11000 : !strcasecmp(v, "off") ? 0 : atoi(v);
    else if (!strcasecmp(k, "soundcanvas_model")) snprintf(SC.sc_model, sizeof SC.sc_model, "%s", v);
    else if (!strcasecmp(k, "mt32_rev0")) SC.mt32_rev0 = atoi(v);
    else if (!strcasecmp(k, "music_volume")) SC.music_volume = atoi(v);
    else if (!strcasecmp(k, "amiga_music")) snprintf(SC.amiga_dir, sizeof SC.amiga_dir, "%s", v);
    else if (!strcasecmp(k, "amiga_separation")) SC.amiga_sep = atoi(v);
    else if (!strcasecmp(k, "subtitles")) SC.subtitles = atoi(v) != 0;
    else if (!strcasecmp(k, "mouse")) { /* 0.5.0: always on now */ }
    else return 0;
    if (SC.cd_drive < 3 || SC.cd_drive > 25) SC.cd_drive = 3;
    if (SC.music_volume < 0) SC.music_volume = 0;
    if (SC.amiga_sep < 0) SC.amiga_sep = 0;
    if (SC.amiga_sep > 100) SC.amiga_sep = 100;
    return 1;
}

static void build_args(const Config *c, int joy, char *out, size_t n) {
    (void)joy;
    snprintf(out, n, "%s", c->args);
}

/* ------------------------------------------------------------------ files */
static int file_exists_ci(const char *dir, const char *name, char *out, size_t outsz) {
    DIR *d = opendir(dir);
    if (!d) return 0;
    struct dirent *e; int found = 0;
    while ((e = readdir(d)))
        if (!strcasecmp(e->d_name, name)) { if (out) snprintf(out, outsz, "%s/%s", dir, e->d_name); found = 1; break; }
    closedir(d);
    return found;
}
static int is_dir(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISDIR(st.st_mode); }

/* a ROM folder: the one in the ini file, or "name" (mt32-roms /
 * soundcanvas-roms) next to the program, in the game folder or above it, or
 * in DOSBox Staging's folder. probe says whether a folder is the right one. */
static int find_rom_dir(const char *gamedir, const char *given, const char *name,
                        int (*probe)(const char *, char *, size_t, const char *), const char *arg, char *out, size_t outsz) {
    char base[1100], cand[6][1300]; int n = 0;
    host_path("", base, sizeof base);
    if (given && given[0]) snprintf(cand[n++], sizeof cand[0], "%s", given);
    else {
        snprintf(cand[n++], sizeof cand[0], "%s%s", base, name);
        snprintf(cand[n++], sizeof cand[0], "%s/%s", gamedir, name);
        snprintf(cand[n++], sizeof cand[0], "%s/../%s", gamedir, name);
        snprintf(cand[n++], sizeof cand[0], "%s/../../%s", gamedir, name);
        const char *la = getenv("LOCALAPPDATA");
        if (la) snprintf(cand[n++], sizeof cand[0], "%s/DOSBox/%s", la, name);
    }
    for (int i = 0; i < n; i++) if (probe(cand[i], out, outsz, arg)) return 1;
    return 0;
}
static int probe_mt32(const char *dir, char *out, size_t outsz, const char *arg) {
    (void)arg;
    if (!file_exists_ci(dir, "MT32_CONTROL.ROM", NULL, 0) && !file_exists_ci(dir, "CM32L_CONTROL.ROM", NULL, 0)) return 0;
    snprintf(out, outsz, "%s", dir);
    return 1;
}
static int sc_set(const char *dir) { return file_exists_ci(dir, "sc55_rom1.bin", NULL, 0) || file_exists_ci(dir, "rom1.bin", NULL, 0); }
/* the soundcanvas-roms folder: the model's subfolder (arg), else the first set found */
static int probe_sc(const char *dir, char *out, size_t outsz, const char *model) {
    char sub[1400];
    if (model && model[0]) { snprintf(sub, sizeof sub, "%s/%s", dir, model); if (sc_set(sub)) { snprintf(out, outsz, "%s", sub); return 1; } }
    if (sc_set(dir)) { snprintf(out, outsz, "%s", dir); return 1; }
    DIR *d = opendir(dir); struct dirent *e; int found = 0;
    if (!d) return 0;
    while (!found && (e = readdir(d))) {
        if (e->d_name[0] == '.') continue;
        snprintf(sub, sizeof sub, "%s/%s", dir, e->d_name);
        if (is_dir(sub) && sc_set(sub)) { snprintf(out, outsz, "%s", sub); found = 1; }
    }
    closedir(d);
    return found;
}
/* The Amiga modules: the folder in the ini file, else the folder (or one of
 * its subfolders) next to the program, the game folder and the two folders
 * above it with the most of the 13 modules. */
static int find_amiga_dir(const char *gamedir, char *out, size_t outsz) {
    char base[1100], roots[5][1300]; int nr = 0, best = 0;
    host_path("", base, sizeof base);
    if (SC.amiga_dir[0]) snprintf(roots[nr++], sizeof roots[0], "%s", SC.amiga_dir);
    else {
        snprintf(roots[nr++], sizeof roots[0], "%s.", base);
        snprintf(roots[nr++], sizeof roots[0], "%s", gamedir);
        snprintf(roots[nr++], sizeof roots[0], "%s/..", gamedir);
        snprintf(roots[nr++], sizeof roots[0], "%s/../..", gamedir);
    }
    for (int r = 0; r < nr && best < AMIGA_SONGS; r++) {
        int n = bn_amiga_scan(roots[r], NULL, NULL);
        if (n > best) { best = n; snprintf(out, outsz, "%s", roots[r]); }
        DIR *d = opendir(roots[r]); struct dirent *e; int dirs = 0;
        if (!d) continue;
        while ((e = readdir(d)) && dirs < 200 && best < AMIGA_SONGS) {
            if (e->d_name[0] == '.') continue;
            char p[1600];
            snprintf(p, sizeof p, "%s/%s", roots[r], e->d_name);
            if (!is_dir(p)) continue;
            dirs++;
            n = bn_amiga_scan(p, NULL, NULL);
            if (n > best) { best = n; snprintf(out, outsz, "%s", p); }
        }
        closedir(d);
    }
    return best;
}
/* a BloodNet CD image in a folder: .iso, a cue sheet (.cue, GOG's .bdn) or a
 * raw image (.bin, GOG's .gog, .img); cue sheets first, as they say how the
 * image is laid out */
static int find_iso(const char *dir, char *out, size_t outsz) {
    static const char *ext[] = {".cue", ".bdn", ".iso", ".gog", ".bin", ".img"};
    for (size_t k = 0; k < sizeof ext / sizeof ext[0]; k++) {
        DIR *d = opendir(dir); struct dirent *e; int found = 0;
        if (!d) return 0;
        while (!found && (e = readdir(d))) {
            const char *x = strrchr(e->d_name, '.');
            if (!x || strcasecmp(x, ext[k])) continue;
            snprintf(out, outsz, "%s/%s", dir, e->d_name);
            Iso iso;
            if (!iso_open(&iso, out)) {
                found = iso_find(&iso, "BLOODNET\\BLOODNET.DAT") >= 0;
                iso_close(&iso);
            }
        }
        closedir(d);
        if (found) return 1;
    }
    return 0;
}

/* ------------------------------------------------------------------ DOS */
static void dos_setup(Machine *m) {
    machine_enable_opl3(m);
    machine_enable_mpu(m);
    machine_enable_sb(m, 0x220, 7, 1);
    machine_enable_ems(m);
    /* the diskette version has INTRO.DAT and CHARGEN.DAT in the game folder;
     * the CD version runs them from the CD */
    S.disk_version = file_exists_ci(m->gamedir, "INTRO.DAT", NULL, 0) && file_exists_ci(m->gamedir, "CHARGEN.DAT", NULL, 0);
    char iso[1400] = "";
    if (SC.cd_image[0]) snprintf(iso, sizeof iso, "%s", SC.cd_image);
    else if (!S.disk_version) {
        char base[1100]; host_path("", base, sizeof base);
        static const char *rel[] = {"", "/..", "/../CD", "/../../CD"};
        int found = find_iso(base[0] ? base : ".", iso, sizeof iso);
        for (size_t i = 0; !found && i < sizeof rel / sizeof rel[0]; i++) {
            char d[1400]; snprintf(d, sizeof d, "%s%s", m->gamedir, rel[i]);
            found = find_iso(d, iso, sizeof iso);
        }
        /* a folder inside the game folder (e.g. CD or _CD) */
        DIR *d = found ? NULL : opendir(m->gamedir); struct dirent *e;
        while (d && !found && (e = readdir(d))) {
            char sub[1400];
            if (e->d_name[0] == '.' || !strcasecmp(e->d_name, "cloud_saves")) continue;
            snprintf(sub, sizeof sub, "%s/%s", m->gamedir, e->d_name);
            if (is_dir(sub)) found = find_iso(sub, iso, sizeof iso);
        }
        if (d) closedir(d);
        if (!found) iso[0] = 0;
    }
    if (iso[0]) machine_mount_cd(m, iso, SC.cd_drive);
    /* GOG's versions put a cloud_saves folder over drive C: (saves, settings) */
    char overlay[1400];
    if (file_exists_ci(m->gamedir, "cloud_saves", overlay, sizeof overlay) && is_dir(overlay)) machine_set_overlay(m, overlay);
}

/* ------------------------------------------------------------------ start */
static void start(Machine *m, const Config *c) {
    (void)c;
    {   /* a log next to the program, for problem reports */
        char lp[1300]; host_path(LOG_NAME, lp, sizeof lp);
        FILE *lf = fopen(lp, "w");
        if (lf) { m->log = lf; m->log_level = getenv("BNE_LOG") ? atoi(getenv("BNE_LOG")) : 0; }
    }
    machine_logf(m, 0, "BloodNet Enhanced v" APP_VERSION ", %s version in %s\n", S.disk_version ? "diskette" : "CD", m->gamedir);
    if (m->overlay[0]) machine_logf(m, 0, "Saves and settings go to %s (as with GOG's DOSBox)\n", m->overlay);
    if (!S.disk_version && !m->have_iso)
        host_status("The BloodNet CD image was not found: put it next to the program or set cd_image=");
    if (!S.disk_version && m->have_iso) { S.subs = subs_create(); S.subtitles = SC.subtitles; }
    char ports[1024]; synth_list_ports(ports, sizeof ports);
    machine_logf(m, 0, "MIDI ports: %s\n", ports[0] ? ports : "(none)");

    /* the music: which card the game is told it has, and where its MIDI goes */
    int music = SC.music, game_card = -1;
    if (music == MUSIC_GAME) {   /* as in BLOODNET.CFG: a MIDI card needs a synth too */
        char cfgp[1400];
        if ((m->overlay[0] && file_exists_ci(m->overlay, "BLOODNET.CFG", cfgp, sizeof cfgp)) ||
            file_exists_ci(m->gamedir, "BLOODNET.CFG", cfgp, sizeof cfgp)) {
            FILE *f = fopen(cfgp, "rb"); uint8_t b[16] = {0};
            if (f) { if (fread(b, 1, sizeof b, f) >= 12) game_card = b[11]; fclose(f); }
        }
    }
    int want_mt32 = music == MUSIC_MT32 || (music == MUSIC_GAME && game_card == 2);
    int want_gm = music == MUSIC_GM || (music == MUSIC_GAME && (game_card == 1 || game_card == 3));
    S.cfg_music = music == MUSIC_MT32 || music == MUSIC_AMIGA ? 2 : music == MUSIC_GM ? 1 : music == MUSIC_ADLIB ? 5 : music == MUSIC_NONE ? 0 : -1;
    S.am_song = -1;
    char err[512] = "", dir[1400], msg[600] = "";
    Synth *synth = NULL;
    if (music == MUSIC_AMIGA) {
        /* the game plays its MT-32 music, which only says which song plays
         * and when it stops; the Amiga module plays */
        int n = find_amiga_dir(m->gamedir, dir, sizeof dir);
        if (n) {
            bn_amiga_scan(dir, S.amiga_path, S.amiga_mp3);
            S.mod = mod_open(44100);
            S.stream = stream_open(44100);
            S.am_sep = SC.amiga_sep;
            S.amiga = S.mod != NULL || S.stream != NULL;
            machine_logf(m, 0, "Amiga music folder: %s\n", dir);
            for (int i = 0; i < AMIGA_SONGS; i++)
                machine_logf(m, 0, "  %-9s %s\n", bn_amiga_song_name(i), S.amiga_path[i][0] ? S.amiga_path[i] : S.amiga_mp3[i][0] ? S.amiga_mp3[i] : "(not found: no music for this song)");
        }
        int nmod = 0, nmp3 = 0;
        for (int i = 0; i < AMIGA_SONGS; i++) { if (S.amiga_path[i][0]) nmod++; else if (S.amiga_mp3[i][0]) nmp3++; }
        if (S.amiga && nmp3 && nmod) snprintf(msg, sizeof msg, "Music: Amiga music (%d modules and %d MP3s, of %d songs)", nmod, nmp3, AMIGA_SONGS);
        else if (S.amiga && nmp3) snprintf(msg, sizeof msg, "Music: Amiga music (MP3, %d of %d songs)", nmp3, AMIGA_SONGS);
        else if (S.amiga) snprintf(msg, sizeof msg, "Music: Amiga music (libxmp, %d of %d modules)", n, AMIGA_SONGS);
        else { snprintf(msg, sizeof msg, "Music: no Amiga music found - AdLib music instead"); S.cfg_music = 5; }
    } else if (want_mt32 || want_gm) {
        const char *dev = want_mt32 ? SC.mt32_device : SC.gm_device;
        if (!strcasecmp(dev, "none")) snprintf(msg, sizeof msg, "Music: the MIDI goes nowhere (%s_device=none)", want_mt32 ? "mt32" : "gm");   /* tests */
        else if (!strcasecmp(dev, "emulated") || !dev[0]) {
            if (want_mt32 && find_rom_dir(m->gamedir, SC.mt32_roms, "mt32-roms", probe_mt32, NULL, dir, sizeof dir))
                { synth_set_mt32_model(SC.mt32_model); synth = synth_open(SYNTH_MT32EMU, dir, 44100, 0, err, sizeof err); }
            else if (want_gm && find_rom_dir(m->gamedir, SC.sc_roms, "soundcanvas-roms", probe_sc, SC.sc_model, dir, sizeof dir))
                { synth_set_sc55_filter(SC.sc_filter); synth = synth_open(SYNTH_SC55, dir, 44100, 0, err, sizeof err); }
            else snprintf(err, sizeof err, "no %s ROM files found (folder %s)", want_mt32 ? "MT-32" : "Sound Canvas", want_mt32 ? "mt32-roms" : "soundcanvas-roms");
        } else synth = synth_open(SYNTH_PORT, dev, 44100, want_mt32 && SC.mt32_rev0, err, sizeof err);
        if (synth) snprintf(msg, sizeof msg, "Music: %s", synth_name(synth));
        else if (strcasecmp(dev, "none")) { snprintf(msg, sizeof msg, "Music: %s - AdLib music instead", err); S.cfg_music = 5; }
    } else snprintf(msg, sizeof msg, "Music: %s", music == MUSIC_ADLIB ? "AdLib (FM)" : music == MUSIC_NONE ? "none" : "as in the game's SETUP");
    if (synth) machine_set_synth(m, synth);
    m->music_volume = SC.music_volume;
    machine_logf(m, 0, "%s\n", msg);
    host_status(c->sound ? msg : "Sound is off (sound= in the ini file)");
}

/* ------------------------------------------------------------------ hooks */
static void file_event(Machine *m, int kind, const char *path, unsigned requested, unsigned done) {
    (void)requested;
    if (kind == FILE_READ) { bn_file_read(m, path, done); bn_subs_file_read(m, path, done); }
}
static void render_over(Machine *m, uint32_t *rgba, int w, int h) { subs_draw(m, rgba, w, h); }
/* Ctrl+F7: subtitles on/off (CD version), saved in the ini file */
static int key(Machine *m, int sdl, int down, int repeat, int mods) {
    (void)m;
    if (sdl != SC_F7 || !(mods & KMOD_CTRL)) return 0;
    if (down && !repeat) {
        if (!S.subs) host_status("Subtitles are for the CD version's speech");
        else {
            S.subtitles = SC.subtitles = !SC.subtitles;
            host_ini_set("game", "subtitles", SC.subtitles ? "1" : "0");
            host_status(SC.subtitles ? "Subtitles on (saved)" : "Subtitles off (saved)");
        }
    }
    return 1;
}
static int midi_filter(Machine *m, uint8_t *msg, int len) { return bn_midi_filter(m, msg, len); }
static void audio_mix(Machine *m, int32_t *mix, int n) { bn_audio_mix(m, mix, n); }

/* ------------------------------------------------------------------ profile */
const GameInfo GAME = {
    .name = "BloodNet Enhanced",
    .short_name = "bloodnet",
    .original = "BloodNet (1993)",
    .exe = {"BLOODNET.COM", NULL},
    .files_hint = "BLOODNET.COM and BLOODNET.CFG (usually C:\\MPS\\BN or C:\\MPS\\BNCD)",
    .sound_help = "; Sound: on (the Sound Blaster Pro, the AdLib and the music: see music= above) or off\n",
    .sound_on_off = 1,
    .mips_help = "; Emulated CPU speed in million instructions per second (25 = a fast 486;\n"
                 "; Ctrl+F11 / Ctrl+F12 change it while playing and save it here).\n",
    .default_mips = 25,
    .pad_style = PAD_ACTION,
    .mouse_absolute = 1,
    .mouse_screen = 1,
    .io_read_us = 1.0, .io_write_us = 0.5,
    .defaults = defaults,
    .start = start,
    .ini_write = ini_write,
    .ini_read = ini_read,
    .build_args = build_args,
    .file_event = file_event,
    .dos_setup = dos_setup,
    .mcb_first = 0x00C0,
    .env_paras = -1,
    .blaster = "A220 I7 D1 T4",
    .audio_mix = audio_mix,
    .midi_filter = midi_filter,
    .render_over = render_over,
    .key = key,
};
