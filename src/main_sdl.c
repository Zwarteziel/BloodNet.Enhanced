/* BloodNet Enhanced - SDL3 frontend.
 * Runs the original BloodNet (MicroProse, 1994) for MS-DOS, CD version, in
 * a purpose-built PC emulation layer, with modern display scaling and the
 * CRT shaders of DOSBox Staging. GPL-3.0-or-later. */
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <dirent.h>
#include <sys/stat.h>
#include "machine.h"
#include "hle.h"
#include "crt_gl.h"
#include "version.h"

#define APP_NAME "BloodNet Enhanced"
#define INI_NAME "bloodnet-enhanced.ini"
#define GAME_PROGRAM "BLOODNET.COM"

/* ------------------------------------------------------------------ config */
typedef struct {
    char gamedir[1024];   /* the installed game (BLOODNET.COM, BLOODNET.CFG, SAVE) */
    char cd_image[1024];  /* the CD image (.iso) */
    int cd_drive;         /* 3 = D */
    double cycles;        /* emulated instructions per millisecond */
    int subtitles;        /* text with the speech */
    int fullscreen;
    int width, height;
    int scale_mode;       /* 0 nearest, 1 linear, 2 sharp */
    int aspect;           /* 1 = 4:3 */
    int integer_only;
    int shader;           /* SHADER_* */
    int white_point;
    int renderer_sdl;
    int sound;
    int volume;
    int mouse;
    int music;            /* MUSIC_* */
    char mt32_device[128], gm_device[128];
    char mt32_roms[1024], sc_roms[1024], sc_model[64], amiga_dir[1024];
    int amiga_sep;
    int mt32_rev0, mt32_model;   /* 0 cm32l, 1 mt32 */
    int music_volume;
    int setup;            /* --setup: run the game's SETUP.EXE */
} Config;
enum { MUSIC_GAME = 0, MUSIC_MT32, MUSIC_GM, MUSIC_ADLIB, MUSIC_NONE, MUSIC_AMIGA };
static const char *music_names[] = {"game", "mt32", "gm", "adlib", "none", "amiga"};

static void config_defaults(Config *c) {
    memset(c, 0, sizeof *c);
    c->cd_drive = 3;
    c->cycles = 25000;
    c->subtitles = 1;
    c->width = 1280; c->height = 960;
    c->scale_mode = 2;
    c->aspect = 1;
    c->shader = SHADER_CRT_AUTO;
    c->sound = 1;
    c->volume = 80;
    c->mouse = 1;
    c->music = MUSIC_MT32;
    strcpy(c->mt32_device, "emulated"); strcpy(c->gm_device, "emulated");
    strcpy(c->sc_model, "SC-55-v1.21");
    c->mt32_rev0 = 1;
    c->music_volume = 100;
    c->amiga_sep = 70;
}

static char *trim(char *s) {
    while (isspace((unsigned char)*s)) s++;
    char *e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) *--e = 0;
    return s;
}
static int shader_from_str(const char *v) {
    if (!SDL_strcasecmp(v, "none") || !SDL_strcasecmp(v, "off")) return SHADER_NONE;
    if (!SDL_strcasecmp(v, "crt-1080p")) return SHADER_CRT_1080P;
    if (!SDL_strcasecmp(v, "crt-1440p")) return SHADER_CRT_1440P;
    if (!SDL_strcasecmp(v, "crt-4k")) return SHADER_CRT_4K;
    return SHADER_CRT_AUTO;
}
static const char *shader_to_str(int s) {
    switch (s) { case SHADER_NONE: return "none"; case SHADER_CRT_1080P: return "crt-1080p"; case SHADER_CRT_1440P: return "crt-1440p"; case SHADER_CRT_4K: return "crt-4k"; default: return "crt-auto"; }
}
static const char *scale_to_str(int s) { return s == 0 ? "nearest" : s == 1 ? "linear" : "sharp"; }

static void config_write(const char *path, const Config *c) {
    FILE *f = fopen(path, "w");
    if (!f) return;
    fprintf(f, "; " APP_NAME " v" APP_VERSION " settings\n");
    fprintf(f, "; Lines starting with ; are comments. Delete this file to get the defaults back.\n\n");
    fprintf(f, "[game]\n");
    fprintf(f, "; Folder of the installed game (BLOODNET.COM, BLOODNET.CFG, SAVE). Empty = the folder of this program.\n");
    fprintf(f, "gamedir=%s\n", c->gamedir);
    fprintf(f, "; The BloodNet CD as an image file: .iso, .cue/.bin, or GOG's Bloodnet.bdn (with\n");
    fprintf(f, "; Bloodnet.gog). Empty = look next to this program, in the game folder, the folder\n");
    fprintf(f, "; above it, and a folder CD one or two levels up. The diskette version needs no CD.\n");
    fprintf(f, "cd_image=%s\n", c->cd_image);
    fprintf(f, "; Drive letter of the CD (as chosen when the game was installed).\n");
    fprintf(f, "cd_drive=%c\n", 'A' + c->cd_drive);
    fprintf(f, "; Speed of the emulated PC in instructions per millisecond (25000 = a fast 486).\n");
    fprintf(f, "; Ctrl+F11 / Ctrl+F12 change it while playing.\n");
    fprintf(f, "cycles=%.0f\n", c->cycles);
    fprintf(f, "; 1 = show the spoken lines as text, in boxes like the diskette version's.\n");
    fprintf(f, "; Ctrl+F7 switches them on and off.\n");
    fprintf(f, "subtitles=%d\n\n", c->subtitles);
    fprintf(f, "[display]\n");
    fprintf(f, "; Start in full screen (Alt+Enter or F11 switches).\n");
    fprintf(f, "fullscreen=%d\n", c->fullscreen);
    fprintf(f, "; Window size at start.\n");
    fprintf(f, "width=%d\nheight=%d\n", c->width, c->height);
    fprintf(f, "; CRT shader of DOSBox Staging: crt-auto (chooses by window size), crt-1080p,\n");
    fprintf(f, "; crt-1440p, crt-4k or none. Ctrl+F6 switches it on and off.\n");
    fprintf(f, "shader=%s\n", shader_to_str(c->shader));
    fprintf(f, "; Scaling without CRT shader: sharp (crisp pixels, smooth edges), nearest or linear.\n");
    fprintf(f, "scale=%s\n", scale_to_str(c->scale_mode));
    fprintf(f, "; 1 = 4:3 picture as on a monitor of 1994, 0 = square pixels.\n");
    fprintf(f, "aspect=%d\n", c->aspect);
    fprintf(f, "; 1 = only whole-number scaling.\n");
    fprintf(f, "integer_scaling=%d\n", c->integer_only);
    fprintf(f, "; White point of the CRT colours in kelvin (6500 = neutral), 0 = as a VGA monitor.\n");
    fprintf(f, "white_point=%d\n", c->white_point);
    fprintf(f, "; renderer=opengl (CRT shaders) or sdl (no shaders, for PCs without OpenGL 3.3).\n");
    fprintf(f, "renderer=%s\n\n", c->renderer_sdl ? "sdl" : "opengl");
    fprintf(f, "[sound]\n");
    fprintf(f, "; 1 = sound on (Sound Blaster Pro and AdLib), 0 = off.\n");
    fprintf(f, "sound=%d\n", c->sound);
    fprintf(f, "; Volume 0-100.\n");
    fprintf(f, "volume=%d\n\n", c->volume);
    fprintf(f, "[music]\n");
    fprintf(f, "; The music the game plays:\n");
    fprintf(f, ";   mt32  = for a Roland MT-32 (\"Roland LAPC-1\" in the game's SETUP)\n");
    fprintf(f, ";   gm    = General MIDI for a Roland Sound Canvas (\"Roland SCC-1\" in SETUP)\n");
    fprintf(f, ";   adlib = FM music (Sound Blaster), none = no music,\n");
    fprintf(f, ";   amiga = the music of the Amiga version (OctaMED modules, see amiga_music)\n");
    fprintf(f, ";   game  = as chosen in the game's own SETUP (BloodNet-Enhanced.exe --setup).\n");
    fprintf(f, "music=%s\n", music_names[c->music]);
    fprintf(f, "; Where the MT-32 music goes: emulated (Munt, needs the MT-32 ROM files) or the name\n");
    fprintf(f, "; (or part of it) of a MIDI port, e.g. UM-ONE for a real MT-32. The MIDI ports of\n");
    fprintf(f, "; this PC are listed in bloodnet-enhanced.log.\n");
    fprintf(f, "mt32_device=%s\n", c->mt32_device);
    fprintf(f, "; Which synth Munt emulates: cm32l (the CM-32L, the same as the Roland LAPC-1 the\n");
    fprintf(f, "; game was written for; needs CM32L_CONTROL.ROM and CM32L_PCM.ROM) or mt32 (the\n");
    fprintf(f, "; original MT-32). Without CM-32L ROMs the MT-32 ROMs are used.\n");
    fprintf(f, "mt32_model=%s\n", c->mt32_model ? "mt32" : "cm32l");
    fprintf(f, "; Where the General MIDI music goes: emulated (Nuked-SC55, needs Sound Canvas ROM\n");
    fprintf(f, "; files) or the name of a MIDI port, e.g. UM-ONE for a real Sound Canvas.\n");
    fprintf(f, "gm_device=%s\n", c->gm_device);
    fprintf(f, "; Folders with the ROM files, laid out as for DOSBox Staging: mt32-roms with\n");
    fprintf(f, "; the MT-32 and/or CM-32L ROM files, soundcanvas-roms with a folder per model.\n");
    fprintf(f, "; Empty = look for mt32-roms and soundcanvas-roms next to this program, in the game\n");
    fprintf(f, "; folder and the folders above it, and in DOSBox Staging's own folder.\n");
    fprintf(f, "mt32_roms=%s\n", c->mt32_roms);
    fprintf(f, "soundcanvas_roms=%s\n", c->sc_roms);
    fprintf(f, "; The Sound Canvas model: the name of its folder in soundcanvas-roms.\n");
    fprintf(f, "soundcanvas_model=%s\n", c->sc_model);
    fprintf(f, "; 1 = a pause after each SysEx message, which a real MT-32 of the first generation\n");
    fprintf(f, "; needs (\"Exc. Buffer overflow\" otherwise). Only used for a MIDI port.\n");
    fprintf(f, "mt32_rev0=%d\n", c->mt32_rev0);
    fprintf(f, "; The folder with the Amiga version's music (\"blood net - intro.mmd1\" etc.).\n");
    fprintf(f, "; Empty = search this program's folder, the game folder, the two folders above it\n");
    fprintf(f, "; and the folders inside these. The modules are recognised by their content, so\n");
    fprintf(f, "; their file names do not matter. Which file plays which song is in the log.\n");
    fprintf(f, "amiga_music=%s\n", c->amiga_dir);
    fprintf(f, "; Stereo separation of the Amiga music, 0-100 (100 = fully left/right, as on an Amiga).\n");
    fprintf(f, "amiga_separation=%d\n", c->amiga_sep);
    fprintf(f, "; Volume of the emulated MT-32 / Sound Canvas / Amiga music, in percent.\n");
    fprintf(f, "music_volume=%d\n\n", c->music_volume);
    fprintf(f, "[input]\n");
    fprintf(f, "; 1 = the Windows mouse moves the game's pointer.\n");
    fprintf(f, "mouse=%d\n", c->mouse);
    fclose(f);
}

static void config_load(Config *c, const char *path) {
    FILE *f = fopen(path, "r");
    if (!f) return;
    char line[1200];
    while (fgets(line, sizeof line, f)) {
        char *t = trim(line);
        if (!*t || *t == ';' || *t == '[') continue;
        char *eq = strchr(t, '=');
        if (!eq) continue;
        *eq = 0;
        char *k = trim(t), *v = trim(eq + 1);
        if (!SDL_strcasecmp(k, "gamedir")) snprintf(c->gamedir, sizeof c->gamedir, "%s", v);
        else if (!SDL_strcasecmp(k, "cd_image")) snprintf(c->cd_image, sizeof c->cd_image, "%s", v);
        else if (!SDL_strcasecmp(k, "cd_drive") && isalpha((unsigned char)v[0])) c->cd_drive = toupper((unsigned char)v[0]) - 'A';
        else if (!SDL_strcasecmp(k, "cycles")) c->cycles = atof(v);
        else if (!SDL_strcasecmp(k, "subtitles")) c->subtitles = atoi(v);
        else if (!SDL_strcasecmp(k, "fullscreen")) c->fullscreen = atoi(v);
        else if (!SDL_strcasecmp(k, "width")) c->width = atoi(v);
        else if (!SDL_strcasecmp(k, "height")) c->height = atoi(v);
        else if (!SDL_strcasecmp(k, "shader")) c->shader = shader_from_str(v);
        else if (!SDL_strcasecmp(k, "scale")) c->scale_mode = !SDL_strcasecmp(v, "nearest") ? 0 : !SDL_strcasecmp(v, "linear") ? 1 : 2;
        else if (!SDL_strcasecmp(k, "aspect")) c->aspect = atoi(v);
        else if (!SDL_strcasecmp(k, "integer_scaling")) c->integer_only = atoi(v);
        else if (!SDL_strcasecmp(k, "white_point")) c->white_point = atoi(v);
        else if (!SDL_strcasecmp(k, "renderer")) c->renderer_sdl = !SDL_strcasecmp(v, "sdl");
        else if (!SDL_strcasecmp(k, "sound")) c->sound = atoi(v);
        else if (!SDL_strcasecmp(k, "volume")) c->volume = atoi(v);
        else if (!SDL_strcasecmp(k, "mouse")) c->mouse = atoi(v);
        else if (!SDL_strcasecmp(k, "music")) { for (int i = 0; i < 6; i++) if (!SDL_strcasecmp(v, music_names[i])) c->music = i; }
        else if (!SDL_strcasecmp(k, "mt32_device")) snprintf(c->mt32_device, sizeof c->mt32_device, "%s", v);
        else if (!SDL_strcasecmp(k, "gm_device")) snprintf(c->gm_device, sizeof c->gm_device, "%s", v);
        else if (!SDL_strcasecmp(k, "mt32_roms")) snprintf(c->mt32_roms, sizeof c->mt32_roms, "%s", v);
        else if (!SDL_strcasecmp(k, "soundcanvas_roms")) snprintf(c->sc_roms, sizeof c->sc_roms, "%s", v);
        else if (!SDL_strcasecmp(k, "soundcanvas_model")) snprintf(c->sc_model, sizeof c->sc_model, "%s", v);
        else if (!SDL_strcasecmp(k, "mt32_rev0")) c->mt32_rev0 = atoi(v);
        else if (!SDL_strcasecmp(k, "mt32_model")) c->mt32_model = !SDL_strcasecmp(v, "mt32") || !SDL_strcasecmp(v, "mt-32");
        else if (!SDL_strcasecmp(k, "music_volume")) c->music_volume = atoi(v);
        else if (!SDL_strcasecmp(k, "amiga_music")) snprintf(c->amiga_dir, sizeof c->amiga_dir, "%s", v);
        else if (!SDL_strcasecmp(k, "amiga_separation")) c->amiga_sep = atoi(v);
    }
    fclose(f);
    if (c->cycles < 1000) c->cycles = 1000;
    if (c->cycles > 200000) c->cycles = 200000;
    if (c->width < 320) c->width = 320;
    if (c->height < 200) c->height = 200;
    if (c->volume < 0) c->volume = 0;
    if (c->volume > 100) c->volume = 100;
    if (c->cd_drive < 3 || c->cd_drive > 25) c->cd_drive = 3;
}

/* change one key in the ini file, keeping everything else */
static void ini_set(const char *path, const char *section, const char *key, const char *value) {
    FILE *f = fopen(path, "r");
    static char buf[65536]; size_t n = 0;
    if (f) { n = fread(buf, 1, sizeof buf - 1, f); fclose(f); }
    buf[n] = 0;
    static char out[70000]; size_t o = 0;
    char cur[64] = ""; int done = 0, in_sec = 0;
    char *line = buf;
    while (*line) {
        char *nl = strchr(line, '\n');
        size_t len = nl ? (size_t)(nl - line + 1) : strlen(line);
        char tmp[512]; size_t tl = len < sizeof tmp - 1 ? len : sizeof tmp - 1;
        memcpy(tmp, line, tl); tmp[tl] = 0;
        char *t = trim(tmp);
        if (*t == '[') {
            if (in_sec && !done) { o += (size_t)snprintf(out + o, sizeof out - o, "%s=%s\n", key, value); done = 1; }
            snprintf(cur, sizeof cur, "%s", t + 1); char *e = strchr(cur, ']'); if (e) *e = 0;
            in_sec = !SDL_strcasecmp(cur, section);
        } else if (in_sec && !done) {
            char *eq = strchr(t, '=');
            if (eq && *t != ';') {
                *eq = 0;
                if (!SDL_strcasecmp(trim(t), key)) {
                    o += (size_t)snprintf(out + o, sizeof out - o, "%s=%s\n", key, value); done = 1;
                    line += len; continue;
                }
            }
        }
        if (o + len < sizeof out) { memcpy(out + o, line, len); o += len; }
        line += len;
    }
    if (!done) {
        if (!in_sec) o += (size_t)snprintf(out + o, sizeof out - o, "%s[%s]\n", (o && out[o - 1] != '\n') ? "\n" : "", section);
        o += (size_t)snprintf(out + o, sizeof out - o, "%s=%s\n", key, value);
    }
    f = fopen(path, "w");
    if (f) { fwrite(out, 1, o, f); fclose(f); }
}

/* ------------------------------------------------------------------ files */
static int file_exists_ci(const char *dir, const char *name, char *out, size_t outsz) {
    int n = 0;
    char **list = SDL_GlobDirectory(dir, NULL, SDL_GLOB_CASEINSENSITIVE, &n);
    int found = 0;
    for (int i = 0; list && i < n; i++)
        if (!SDL_strcasecmp(list[i], name)) { snprintf(out, outsz, "%s/%s", dir, list[i]); found = 1; break; }
    SDL_free(list);
    return found;
}
/* a BloodNet CD image in a folder: .iso, a cue sheet (.cue, GOG's .bdn) or a
 * raw image (.bin, GOG's .gog, .img); cue sheets first, as they say how the
 * image is laid out */
static int find_iso(const char *dir, char *out, size_t outsz) {
    static const char *pats[] = {"*.cue", "*.bdn", "*.iso", "*.gog", "*.bin", "*.img"};
    for (size_t k = 0; k < sizeof pats / sizeof pats[0]; k++) {
        int n = 0;
        char **list = SDL_GlobDirectory(dir, pats[k], SDL_GLOB_CASEINSENSITIVE, &n);
        int found = 0;
        for (int i = 0; list && i < n && !found; i++) {
            snprintf(out, outsz, "%s/%s", dir, list[i]);
            Iso iso;
            if (!iso_open(&iso, out)) {
                found = iso_find(&iso, "BLOODNET\\BLOODNET.DAT") >= 0;
                iso_close(&iso);
            }
        }
        SDL_free(list);
        if (found) return 1;
    }
    return 0;
}

/* a ROM folder: the one in the ini file, or "name" (mt32-roms / soundcanvas-roms)
 * next to the program, in the game folder or above it, or in DOSBox Staging's
 * folder. probe(dir) says whether a folder is the right one. */
static int find_rom_dir(const char *base, const char *gamedir, const char *given, const char *name,
                        int (*probe)(const char *, char *, size_t, const char *), const char *arg, char *out, size_t outsz) {
    char cand[6][1300]; int n = 0;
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
    (void)arg; char t[1400];
    if (!file_exists_ci(dir, "MT32_CONTROL.ROM", t, sizeof t) && !file_exists_ci(dir, "CM32L_CONTROL.ROM", t, sizeof t)) return 0;
    snprintf(out, outsz, "%s", dir);
    return 1;
}
/* The Amiga modules: the folder in the ini file, else the folder (or one of
 * its subfolders) next to the program, the game folder and the two folders
 * above it with the most of the 13 modules. */
static int find_amiga_dir(const char *base, const char *gamedir, const char *given, char *out, size_t outsz) {
    char roots[5][1300]; int nr = 0, best = 0;
    if (given && given[0]) snprintf(roots[nr++], sizeof roots[0], "%s", given);
    else {
        snprintf(roots[nr++], sizeof roots[0], "%s.", base);
        snprintf(roots[nr++], sizeof roots[0], "%s", gamedir);
        snprintf(roots[nr++], sizeof roots[0], "%s/..", gamedir);
        snprintf(roots[nr++], sizeof roots[0], "%s/../..", gamedir);
    }
    for (int r = 0; r < nr && best < AMIGA_SONGS; r++) {
        int n = synth_amiga_scan(roots[r], NULL);
        if (n > best) { best = n; snprintf(out, outsz, "%s", roots[r]); }
        DIR *d = opendir(roots[r]); struct dirent *e; int dirs = 0;
        if (!d) continue;
        while ((e = readdir(d)) && dirs < 200 && best < AMIGA_SONGS) {
            if (e->d_name[0] == '.') continue;
            char p[1600]; struct stat st;
            snprintf(p, sizeof p, "%s/%s", roots[r], e->d_name);
            if (stat(p, &st) || !S_ISDIR(st.st_mode)) continue;
            dirs++;
            n = synth_amiga_scan(p, NULL);
            if (n > best) { best = n; snprintf(out, outsz, "%s", p); }
        }
        closedir(d);
    }
    return best;
}
static int sc_set(const char *dir) {
    char t[1400];
    return file_exists_ci(dir, "sc55_rom1.bin", t, sizeof t) || file_exists_ci(dir, "rom1.bin", t, sizeof t);
}
/* the soundcanvas-roms folder: the model's subfolder (arg), else the first set found */
static int probe_sc(const char *dir, char *out, size_t outsz, const char *model) {
    char sub[1400];
    if (model && model[0]) { snprintf(sub, sizeof sub, "%s/%s", dir, model); if (sc_set(sub)) { snprintf(out, outsz, "%s", sub); return 1; } }
    if (sc_set(dir)) { snprintf(out, outsz, "%s", dir); return 1; }
    int n = 0;
    char **list = SDL_GlobDirectory(dir, NULL, 0, &n);
    int found = 0;
    for (int i = 0; list && i < n && !found; i++) {
        snprintf(sub, sizeof sub, "%s/%s", dir, list[i]);
        if (sc_set(sub)) { snprintf(out, outsz, "%s", sub); found = 1; }
    }
    SDL_free(list);
    return found;
}
/* ------------------------------------------------------------------ keys */
static int sdl_to_xt(SDL_Scancode sc) {
    switch (sc) {
    case SDL_SCANCODE_ESCAPE: return 0x01;
    case SDL_SCANCODE_1: return 0x02; case SDL_SCANCODE_2: return 0x03; case SDL_SCANCODE_3: return 0x04;
    case SDL_SCANCODE_4: return 0x05; case SDL_SCANCODE_5: return 0x06; case SDL_SCANCODE_6: return 0x07;
    case SDL_SCANCODE_7: return 0x08; case SDL_SCANCODE_8: return 0x09; case SDL_SCANCODE_9: return 0x0A;
    case SDL_SCANCODE_0: return 0x0B; case SDL_SCANCODE_MINUS: return 0x0C; case SDL_SCANCODE_EQUALS: return 0x0D;
    case SDL_SCANCODE_BACKSPACE: return 0x0E; case SDL_SCANCODE_TAB: return 0x0F;
    case SDL_SCANCODE_Q: return 0x10; case SDL_SCANCODE_W: return 0x11; case SDL_SCANCODE_E: return 0x12;
    case SDL_SCANCODE_R: return 0x13; case SDL_SCANCODE_T: return 0x14; case SDL_SCANCODE_Y: return 0x15;
    case SDL_SCANCODE_U: return 0x16; case SDL_SCANCODE_I: return 0x17; case SDL_SCANCODE_O: return 0x18;
    case SDL_SCANCODE_P: return 0x19; case SDL_SCANCODE_LEFTBRACKET: return 0x1A; case SDL_SCANCODE_RIGHTBRACKET: return 0x1B;
    case SDL_SCANCODE_RETURN: return 0x1C; case SDL_SCANCODE_LCTRL: return 0x1D;
    case SDL_SCANCODE_A: return 0x1E; case SDL_SCANCODE_S: return 0x1F; case SDL_SCANCODE_D: return 0x20;
    case SDL_SCANCODE_F: return 0x21; case SDL_SCANCODE_G: return 0x22; case SDL_SCANCODE_H: return 0x23;
    case SDL_SCANCODE_J: return 0x24; case SDL_SCANCODE_K: return 0x25; case SDL_SCANCODE_L: return 0x26;
    case SDL_SCANCODE_SEMICOLON: return 0x27; case SDL_SCANCODE_APOSTROPHE: return 0x28; case SDL_SCANCODE_GRAVE: return 0x29;
    case SDL_SCANCODE_LSHIFT: return 0x2A; case SDL_SCANCODE_BACKSLASH: return 0x2B;
    case SDL_SCANCODE_Z: return 0x2C; case SDL_SCANCODE_X: return 0x2D; case SDL_SCANCODE_C: return 0x2E;
    case SDL_SCANCODE_V: return 0x2F; case SDL_SCANCODE_B: return 0x30; case SDL_SCANCODE_N: return 0x31;
    case SDL_SCANCODE_M: return 0x32; case SDL_SCANCODE_COMMA: return 0x33; case SDL_SCANCODE_PERIOD: return 0x34;
    case SDL_SCANCODE_SLASH: return 0x35; case SDL_SCANCODE_RSHIFT: return 0x36; case SDL_SCANCODE_KP_MULTIPLY: return 0x37;
    case SDL_SCANCODE_LALT: return 0x38; case SDL_SCANCODE_SPACE: return 0x39; case SDL_SCANCODE_CAPSLOCK: return 0x3A;
    case SDL_SCANCODE_F1: return 0x3B; case SDL_SCANCODE_F2: return 0x3C; case SDL_SCANCODE_F3: return 0x3D;
    case SDL_SCANCODE_F4: return 0x3E; case SDL_SCANCODE_F5: return 0x3F; case SDL_SCANCODE_F6: return 0x40;
    case SDL_SCANCODE_F7: return 0x41; case SDL_SCANCODE_F8: return 0x42; case SDL_SCANCODE_F9: return 0x43;
    case SDL_SCANCODE_F10: return 0x44; case SDL_SCANCODE_NUMLOCKCLEAR: return 0x45; case SDL_SCANCODE_SCROLLLOCK: return 0x46;
    case SDL_SCANCODE_KP_7: return 0x47; case SDL_SCANCODE_KP_8: return 0x48; case SDL_SCANCODE_KP_9: return 0x49;
    case SDL_SCANCODE_KP_MINUS: return 0x4A; case SDL_SCANCODE_KP_4: return 0x4B; case SDL_SCANCODE_KP_5: return 0x4C;
    case SDL_SCANCODE_KP_6: return 0x4D; case SDL_SCANCODE_KP_PLUS: return 0x4E; case SDL_SCANCODE_KP_1: return 0x4F;
    case SDL_SCANCODE_KP_2: return 0x50; case SDL_SCANCODE_KP_3: return 0x51; case SDL_SCANCODE_KP_0: return 0x52;
    case SDL_SCANCODE_KP_PERIOD: return 0x53;
    case SDL_SCANCODE_KP_ENTER: return 0x11C; case SDL_SCANCODE_RCTRL: return 0x11D; case SDL_SCANCODE_KP_DIVIDE: return 0x135;
    case SDL_SCANCODE_RALT: return 0x138; case SDL_SCANCODE_HOME: return 0x147; case SDL_SCANCODE_UP: return 0x148;
    case SDL_SCANCODE_PAGEUP: return 0x149; case SDL_SCANCODE_LEFT: return 0x14B; case SDL_SCANCODE_RIGHT: return 0x14D;
    case SDL_SCANCODE_END: return 0x14F; case SDL_SCANCODE_DOWN: return 0x150; case SDL_SCANCODE_PAGEDOWN: return 0x151;
    case SDL_SCANCODE_INSERT: return 0x152; case SDL_SCANCODE_DELETE: return 0x153;
    default: return 0;
    }
}

/* ------------------------------------------------------------------ app */
typedef struct {
    Config cfg;
    char base[1024], ini_path[1200];
    SDL_Window *win;
    SDL_Renderer *ren;
    SDL_Texture *tex, *sharp; int tex_w, tex_h, sharp_k;
    CrtGL *gl; char gl_error[512];
    SDL_AudioStream *audio;
    Machine *m;
    uint32_t *frame;
    SDL_FRect dst;
    char status[160]; Uint64 status_until;
    const char *shader_name;
    double tempo; Uint64 tempo_t0; double tempo_emu0;
} App;

static void send_key(App *a, int code, int down) { machine_key(a->m, code & 0xFF, (code & 0x100) != 0, down); }

static void update_layout(App *a) {
    if (a->gl) return;
    int ww, wh;
    SDL_GetRenderOutputSize(a->ren, &ww, &wh);
    double src_w = 320, src_h = a->cfg.aspect ? 240 : 200;
    double s = SDL_min(ww / src_w, wh / src_h);
    if (a->cfg.integer_only && s >= 1) s = SDL_floor(s);
    a->dst.w = (float)(src_w * s); a->dst.h = (float)(src_h * s);
    a->dst.x = (float)((ww - a->dst.w) / 2); a->dst.y = (float)((wh - a->dst.h) / 2);
}

static void update_title(App *a) {
    char title[256];
    int n = snprintf(title, sizeof title, APP_NAME " v" APP_VERSION "  |  %.0f cycles", a->cfg.cycles);
    if (a->tempo > 0 && a->tempo < 0.97) n += snprintf(title + n, sizeof title - n, "  |  tempo %.0f%%", a->tempo * 100);
    if (a->status[0]) snprintf(title + n, sizeof title - n, "  |  %s", a->status);
    SDL_SetWindowTitle(a->win, title);
}

static void set_status(App *a, const char *msg) {
    snprintf(a->status, sizeof a->status, "%s", msg);
    a->status_until = SDL_GetTicks() + 2500;
    update_title(a);
}

static void gl_text_box(App *a, int x, int y, const char *txt, uint32_t col) {
    static uint32_t buf[(160 * 8 + 8) * 14];
    int n = (int)strlen(txt);
    if (n > 160) n = 160;
    int bw = n * 8 + 8, bh = 14;
    const uint8_t *font = machine_font8x8();
    for (int i = 0; i < bw * bh; i++) buf[i] = 0xC8000000u;
    for (int c = 0; c < n; c++)
        for (int yy = 0; yy < 8; yy++)
            for (int xx = 0; xx < 8; xx++)
                if (font[(uint8_t)txt[c] * 8 + yy] & (0x80 >> xx)) buf[(3 + yy) * bw + 4 + c * 8 + xx] = col;
    crtgl_overlay(a->gl, buf, bw, bh, x * 2, y * 2, 2);
}

static void present(App *a) {
    int w, h;
    if (!machine_render(a->m, a->frame, &w, &h)) return;
    if (a->gl) {
        const char *nm = crtgl_frame(a->gl, a->frame, w, h, a->cfg.shader, a->cfg.scale_mode, a->cfg.aspect, a->cfg.integer_only, &a->dst);
        if (nm[0] && nm != a->shader_name) {
            if (a->shader_name && a->cfg.shader != SHADER_NONE) { char msg[96]; snprintf(msg, sizeof msg, "Display: %s", nm); set_status(a, msg); }
            a->shader_name = nm;
        }
        if (a->status[0] && SDL_GetTicks() < a->status_until) gl_text_box(a, 4, 4, a->status, 0xFF78E6FFu);
        else if (a->status[0]) { a->status[0] = 0; update_title(a); }
        crtgl_swap(a->gl);
        return;
    }
    if (!a->tex || w != a->tex_w || h != a->tex_h) {
        if (a->tex) SDL_DestroyTexture(a->tex);
        if (a->sharp) { SDL_DestroyTexture(a->sharp); a->sharp = NULL; }
        a->tex = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_STREAMING, w, h);
        SDL_SetTextureScaleMode(a->tex, a->cfg.scale_mode == 1 ? SDL_SCALEMODE_LINEAR : SDL_SCALEMODE_NEAREST);
        a->tex_w = w; a->tex_h = h;
        update_layout(a);
    }
    SDL_UpdateTexture(a->tex, NULL, a->frame, w * 4);
    SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 255);
    SDL_RenderClear(a->ren);
    if (a->cfg.scale_mode == 2) {
        int k = (int)SDL_ceil(SDL_max(a->dst.w / w, a->dst.h / h));
        if (k < 1) k = 1;
        if (k > 8) k = 8;
        if (!a->sharp || a->sharp_k != k) {
            if (a->sharp) SDL_DestroyTexture(a->sharp);
            a->sharp = SDL_CreateTexture(a->ren, SDL_PIXELFORMAT_ABGR8888, SDL_TEXTUREACCESS_TARGET, w * k, h * k);
            SDL_SetTextureScaleMode(a->sharp, SDL_SCALEMODE_LINEAR);
            a->sharp_k = k;
        }
        SDL_SetRenderTarget(a->ren, a->sharp);
        SDL_RenderTexture(a->ren, a->tex, NULL, NULL);
        SDL_SetRenderTarget(a->ren, NULL);
        SDL_RenderTexture(a->ren, a->sharp, NULL, &a->dst);
    } else SDL_RenderTexture(a->ren, a->tex, NULL, &a->dst);
    if (a->status[0] && SDL_GetTicks() < a->status_until) {
        SDL_SetRenderScale(a->ren, 2, 2);
        SDL_SetRenderDrawColor(a->ren, 0, 0, 0, 200);
        SDL_FRect r = {4, 4, (float)(strlen(a->status) * 8 + 8), 14};
        SDL_RenderFillRect(a->ren, &r);
        SDL_SetRenderDrawColor(a->ren, 255, 230, 120, 255);
        SDL_RenderDebugText(a->ren, 8, 7, a->status);
        SDL_SetRenderScale(a->ren, 1, 1);
    } else if (a->status[0]) { a->status[0] = 0; update_title(a); }
    SDL_RenderPresent(a->ren);
}

static void screenshot(App *a) {
    int w, h;
    machine_render(a->m, a->frame, &w, &h);
    SDL_Surface *s = SDL_CreateSurfaceFrom(w, h, SDL_PIXELFORMAT_ABGR8888, a->frame, w * 4);
    if (!s) return;
    char fn[1300];
    for (int i = 1; i < 10000; i++) {
        snprintf(fn, sizeof fn, "%sbloodnet%04d.bmp", a->base, i);
        FILE *f = fopen(fn, "rb");
        if (f) { fclose(f); continue; }
        break;
    }
    SDL_SaveBMP(s, fn);
    SDL_DestroySurface(s);
}

static void set_cycles(App *a, double c) {
    if (c < 1000) c = 1000;
    if (c > 200000) c = 200000;
    a->cfg.cycles = c;
    a->m->ips = c / 1000.0;
    char v[32]; snprintf(v, sizeof v, "%.0f", c);
    ini_set(a->ini_path, "game", "cycles", v);
    char msg[64]; snprintf(msg, sizeof msg, "Speed: %.0f cycles (saved)", c);
    set_status(a, msg);
}

static void toggle_fullscreen(App *a) {
    a->cfg.fullscreen = !a->cfg.fullscreen;
    SDL_SetWindowFullscreen(a->win, a->cfg.fullscreen);
}

static void error_box(const char *msg) {
    SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, APP_NAME, msg, NULL);
}

int main(int argc, char **argv) {
    static App app;
    App *a = &app;
    config_defaults(&a->cfg);
    const char *bp = SDL_GetBasePath();
    snprintf(a->base, sizeof a->base, "%s", bp ? bp : "./");
    snprintf(a->ini_path, sizeof a->ini_path, "%s%s", a->base, INI_NAME);
    config_load(&a->cfg, a->ini_path);
    {   /* write the ini file of this version (keeping the values) */
        FILE *f = fopen(a->ini_path, "r");
        char first[128] = "";
        if (f) { if (!fgets(first, sizeof first, f)) first[0] = 0; fclose(f); }
        size_t fl = strlen(first);
        while (fl && (first[fl - 1] == '\n' || first[fl - 1] == '\r')) first[--fl] = 0;
        if (strcmp(first, "; " APP_NAME " v" APP_VERSION " settings")) config_write(a->ini_path, &a->cfg);
    }
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--fullscreen")) a->cfg.fullscreen = 1;
        else if (!strcmp(argv[i], "--window")) a->cfg.fullscreen = 0;
        else if (!strcmp(argv[i], "--gamedir") && i + 1 < argc) snprintf(a->cfg.gamedir, sizeof a->cfg.gamedir, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--cd") && i + 1 < argc) snprintf(a->cfg.cd_image, sizeof a->cfg.cd_image, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--cycles") && i + 1 < argc) a->cfg.cycles = atof(argv[++i]);
        else if (!strcmp(argv[i], "--setup")) a->cfg.setup = 1;
    }
    if (!a->cfg.gamedir[0]) snprintf(a->cfg.gamedir, sizeof a->cfg.gamedir, "%s", a->base);
    size_t gl = strlen(a->cfg.gamedir);
    while (gl > 1 && (a->cfg.gamedir[gl - 1] == '/' || a->cfg.gamedir[gl - 1] == '\\')) a->cfg.gamedir[--gl] = 0;

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        fprintf(stderr, "SDL_Init: %s\n", SDL_GetError());
        return 1;
    }
    SDL_SetHint(SDL_HINT_RENDER_VSYNC, "1");

    char tmp[1400];
    if (!file_exists_ci(a->cfg.gamedir, GAME_PROGRAM, tmp, sizeof tmp)) {
        char msg[1800];
        snprintf(msg, sizeof msg,
            "The installed BloodNet was not found in:\n%s\n\n"
            "Put BloodNet-Enhanced.exe in the folder of the installed game (the folder with "
            "BLOODNET.COM and BLOODNET.CFG, usually C:\\MPS\\BNCD), or set gamedir= in %s.",
            a->cfg.gamedir, INI_NAME);
        error_box(msg);
        return 1;
    }
    /* the diskette version has INTRO.DAT and CHARGEN.DAT in the game folder;
     * the CD version runs them from the CD */
    int disk_version = file_exists_ci(a->cfg.gamedir, "INTRO.DAT", tmp, sizeof tmp) &&
                       file_exists_ci(a->cfg.gamedir, "CHARGEN.DAT", tmp, sizeof tmp);
    char iso[1400] = "";
    if (a->cfg.cd_image[0]) snprintf(iso, sizeof iso, "%s", a->cfg.cd_image);
    else if (!disk_version) {
        const char *rel[] = {"", "/..", "/../CD", "/../../CD"};
        int found = find_iso(a->base, iso, sizeof iso);
        for (size_t i = 0; !found && i < sizeof rel / sizeof rel[0]; i++) {
            char d[1400]; snprintf(d, sizeof d, "%s%s", a->cfg.gamedir, rel[i]);
            found = find_iso(d, iso, sizeof iso);
        }
        if (!found) iso[0] = 0;
    }
    if (!disk_version) {
        Iso test;
        if (!iso[0] || iso_open(&test, iso)) {
            char msg[1800];
            snprintf(msg, sizeof msg,
                "The BloodNet CD image was not found%s%s.\n\n"
                "Put the image (.iso, .cue/.bin, or GOG's Bloodnet.bdn/.gog) next to BloodNet-Enhanced.exe "
                "or in the game folder, or set cd_image= in %s.",
                iso[0] ? ":\n" : "", iso, INI_NAME);
            error_box(msg);
            return 1;
        }
        iso_close(&test);
    }

    SDL_WindowFlags wflags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    if (!a->cfg.renderer_sdl) {
        crtgl_set_attributes();
        a->win = SDL_CreateWindow(APP_NAME " v" APP_VERSION, a->cfg.width, a->cfg.height, wflags | SDL_WINDOW_OPENGL);
        if (a->win) {
            a->gl = crtgl_create(a->win, a->gl_error, sizeof a->gl_error);
            if (a->gl) { crtgl_set_white_point(a->gl, (float)a->cfg.white_point); crtgl_set_monitor(a->gl, 0); }
            else { SDL_DestroyWindow(a->win); a->win = NULL; }
        } else snprintf(a->gl_error, sizeof a->gl_error, "no OpenGL window: %s", SDL_GetError());
        char lp[1300]; snprintf(lp, sizeof lp, "%sbloodnet-enhanced-gl.log", a->base);
        if (!a->gl) {
            FILE *lf = fopen(lp, "w");
            if (lf) { fprintf(lf, APP_NAME " v" APP_VERSION ": OpenGL not available, CRT shader off.\n%s\n", a->gl_error); fclose(lf); }
        } else remove(lp);
    }
    if (!a->win) {
        a->win = SDL_CreateWindow(APP_NAME " v" APP_VERSION, a->cfg.width, a->cfg.height, wflags);
        if (!a->win) { error_box(SDL_GetError()); return 1; }
        a->ren = SDL_CreateRenderer(a->win, NULL);
        if (!a->ren) { error_box(SDL_GetError()); return 1; }
        SDL_SetRenderVSync(a->ren, 1);
    }
    if (a->cfg.fullscreen) SDL_SetWindowFullscreen(a->win, true);

    MachineConfig mc = {0};
    mc.hostdir = a->cfg.gamedir;
    mc.iso = disk_version && !iso[0] ? NULL : iso;
    /* GOG's versions put a cloud_saves folder over drive C: (saves, settings) */
    char overlay[1400] = "";
    if (file_exists_ci(a->cfg.gamedir, "cloud_saves", overlay, sizeof overlay)) {
        struct stat st;
        if (stat(overlay, &st) || !S_ISDIR(st.st_mode)) overlay[0] = 0;
    }
    mc.overlay = overlay[0] ? overlay : NULL;
    mc.cd_drive = a->cfg.cd_drive;
    mc.program = a->cfg.setup ? "SETUP.EXE" : GAME_PROGRAM;
    mc.args = "";
    a->m = machine_create(&mc);
    if (!a->m) { error_box("Could not start " GAME_PROGRAM); return 1; }
    {   /* a log next to the program, for problem reports */
        char lp[1300]; snprintf(lp, sizeof lp, "%sbloodnet-enhanced.log", a->base);
        FILE *lf = fopen(lp, "w");
        if (lf) { a->m->log = lf; a->m->log_level = getenv("BNE_LOG") ? atoi(getenv("BNE_LOG")) : 0; }
        machine_logf(a->m, 0, APP_NAME " v" APP_VERSION ", %s version in %s%s%s\n", disk_version ? "diskette" : "CD",
                     a->cfg.gamedir, iso[0] ? ", CD image " : "", iso);
        if (overlay[0]) machine_logf(a->m, 0, "Saves and settings go to %s (as with GOG's DOSBox)\n", overlay);
    }
    a->m->ips = a->cfg.cycles / 1000.0;
    a->frame = calloc(640 * 480, 4);
    {   /* music: which card the game is told it has, and where its MIDI goes */
        char ports[1024]; synth_list_ports(ports, sizeof ports);
        machine_logf(a->m, 0, "MIDI ports: %s\n", ports[0] ? ports : "(none)");
        int music = a->cfg.music, game_card = -1;
        if (music == MUSIC_GAME) {   /* as in BLOODNET.CFG: a MIDI card needs a synth too */
            char cfgp[1400];
            if ((overlay[0] && file_exists_ci(overlay, "BLOODNET.CFG", cfgp, sizeof cfgp)) ||
                file_exists_ci(a->cfg.gamedir, "BLOODNET.CFG", cfgp, sizeof cfgp)) {
                FILE *f = fopen(cfgp, "rb"); uint8_t b[16] = {0};
                if (f) { if (fread(b, 1, sizeof b, f) >= 12) game_card = b[11]; fclose(f); }
            }
        }
        int want_mt32 = music == MUSIC_MT32 || (music == MUSIC_GAME && game_card == 2);
        int want_gm = music == MUSIC_GM || (music == MUSIC_GAME && (game_card == 1 || game_card == 3));
        a->m->cfg_music = a->cfg.setup ? -1 : music == MUSIC_MT32 || music == MUSIC_AMIGA ? 2 : music == MUSIC_GM ? 1 : music == MUSIC_ADLIB ? 5 : music == MUSIC_NONE ? 0 : -1;
        char err[512] = "", dir[1400], msg[600] = "";
        if (music == MUSIC_AMIGA) {
            /* the game plays its MT-32 music into the Amiga player, which only
             * listens for which song it is and when it stops */
            if (find_amiga_dir(a->base, a->cfg.gamedir, a->cfg.amiga_dir, dir, sizeof dir)) {
                synth_set_amiga(a->cfg.amiga_sep);
                a->m->synth = synth_open(SYNTH_AMIGA, dir, 44100, 0, err, sizeof err);
                machine_logf(a->m, 0, "Amiga music folder: %s\n", dir);
                for (int i = 0; a->m->synth && i < AMIGA_SONGS; i++)
                    machine_logf(a->m, 0, "  %-9s %s\n", synth_amiga_song_name(i),
                                 synth_amiga_file(a->m->synth, i)[0] ? synth_amiga_file(a->m->synth, i) : "(not found: no music for this song)");
            } else snprintf(err, sizeof err, "no Amiga music found");
            if (a->m->synth) snprintf(msg, sizeof msg, "Music: %s", synth_name(a->m->synth));
            else { snprintf(msg, sizeof msg, "Music: %s - AdLib music instead", err); if (!a->cfg.setup) a->m->cfg_music = 5; }
        } else if (want_mt32 || want_gm) {
            const char *dev = want_mt32 ? a->cfg.mt32_device : a->cfg.gm_device;
            if (!SDL_strcasecmp(dev, "emulated") || !dev[0]) {
                if (want_mt32 && find_rom_dir(a->base, a->cfg.gamedir, a->cfg.mt32_roms, "mt32-roms", probe_mt32, NULL, dir, sizeof dir))
                    { synth_set_mt32_model(a->cfg.mt32_model); a->m->synth = synth_open(SYNTH_MT32EMU, dir, 44100, 0, err, sizeof err); }
                else if (want_gm && find_rom_dir(a->base, a->cfg.gamedir, a->cfg.sc_roms, "soundcanvas-roms", probe_sc, a->cfg.sc_model, dir, sizeof dir))
                    a->m->synth = synth_open(SYNTH_SC55, dir, 44100, 0, err, sizeof err);
                else snprintf(err, sizeof err, "no %s ROM files found (folder %s)", want_mt32 ? "MT-32" : "Sound Canvas", want_mt32 ? "mt32-roms" : "soundcanvas-roms");
            } else a->m->synth = synth_open(SYNTH_PORT, dev, 44100, want_mt32 && a->cfg.mt32_rev0, err, sizeof err);
            if (a->m->synth) snprintf(msg, sizeof msg, "Music: %s", synth_name(a->m->synth));
            else {
                snprintf(msg, sizeof msg, "Music: %s - AdLib music instead", err);
                if (!a->cfg.setup) a->m->cfg_music = 5;
            }
        } else snprintf(msg, sizeof msg, "Music: %s", music == MUSIC_ADLIB ? "AdLib (FM)" : music == MUSIC_NONE ? "none" : "as in the game's SETUP");
        a->m->music_volume = a->cfg.music_volume;
        a->m->subtitles = a->cfg.subtitles;
        machine_logf(a->m, 0, "%s\n", msg);
        if (!a->cfg.setup) { set_status(a, msg); a->status_until = SDL_GetTicks() + 5000; }
    }
    a->tempo_t0 = SDL_GetTicks();
    update_title(a);

    if (a->cfg.sound) {
        SDL_AudioSpec spec = {SDL_AUDIO_S16, 2, 44100};
        a->audio = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, NULL, NULL);
        if (a->audio) {
            machine_set_audio_rate(a->m, 44100);
            SDL_SetAudioStreamGain(a->audio, a->cfg.volume / 100.0f);
            SDL_ResumeAudioStreamDevice(a->audio);
        }
    }
    if (!a->gl && !a->cfg.renderer_sdl && a->cfg.shader != SHADER_NONE)
        set_status(a, "OpenGL 3.3 not available: CRT shader off (see bloodnet-enhanced-gl.log)");

    Uint64 last = SDL_GetPerformanceCounter();
    double freq = (double)SDL_GetPerformanceFrequency();
    int running = 1;
    static int16_t abuf[8192 * 2];
    int mouse_btn = 0;
    while (running && !a->m->exited) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            switch (e.type) {
            case SDL_EVENT_QUIT: running = 0; break;
            case SDL_EVENT_WINDOW_RESIZED: case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED: update_layout(a); break;
            case SDL_EVENT_KEY_DOWN: case SDL_EVENT_KEY_UP: {
                int down = e.type == SDL_EVENT_KEY_DOWN;
                SDL_Scancode sc = e.key.scancode;
                int ctrl = (e.key.mod & SDL_KMOD_CTRL) != 0;
                if (down && sc == SDL_SCANCODE_RETURN && (e.key.mod & SDL_KMOD_ALT)) { toggle_fullscreen(a); send_key(a, 0x38, 0); break; }
                if (sc == SDL_SCANCODE_F11 && !ctrl) { if (down && !e.key.repeat) toggle_fullscreen(a); break; }
                if (sc == SDL_SCANCODE_F12 && !ctrl) { if (down && !e.key.repeat) screenshot(a); break; }
                if ((sc == SDL_SCANCODE_F11 || sc == SDL_SCANCODE_F12) && ctrl) {
                    if (down) {
                        double c = a->cfg.cycles * (sc == SDL_SCANCODE_F12 ? 1.1 : 1.0 / 1.1);
                        c = SDL_round(c / 500.0) * 500.0;
                        set_cycles(a, c);
                        send_key(a, 0x1D, 0);
                    }
                    break;
                }
                if (sc == SDL_SCANCODE_F6 && ctrl) {
                    if (down && !e.key.repeat) {
                        if (!a->gl) set_status(a, "The CRT shader needs OpenGL 3.3 (renderer=opengl)");
                        else {
                            a->cfg.shader = a->cfg.shader == SHADER_NONE ? SHADER_CRT_AUTO : SHADER_NONE;
                            ini_set(a->ini_path, "display", "shader", shader_to_str(a->cfg.shader));
                            a->shader_name = NULL;
                            set_status(a, a->cfg.shader != SHADER_NONE ? "CRT shader on (saved)" : "CRT shader off (saved)");
                        }
                        send_key(a, 0x1D, 0);
                    }
                    break;
                }
                if (sc == SDL_SCANCODE_F7 && ctrl) {
                    if (down && !e.key.repeat) {
                        a->cfg.subtitles = !a->cfg.subtitles;
                        a->m->subtitles = a->cfg.subtitles;
                        ini_set(a->ini_path, "game", "subtitles", a->cfg.subtitles ? "1" : "0");
                        set_status(a, a->cfg.subtitles ? "Subtitles on (saved)" : "Subtitles off (saved)");
                        send_key(a, 0x1D, 0);
                    }
                    break;
                }
                if (e.key.repeat) break; /* the emulated BIOS repeats held keys itself */
                int xt = sdl_to_xt(sc);
                if (xt) send_key(a, xt, down);
                break;
            }
            case SDL_EVENT_MOUSE_MOTION: {
                if (!a->cfg.mouse || a->dst.w <= 0) break;
                float d = SDL_GetWindowPixelDensity(a->win);
                double fx = (e.motion.x * d - a->dst.x) / a->dst.w, fy = (e.motion.y * d - a->dst.y) / a->dst.h;
                if (fx < 0) fx = 0; if (fx > 0.9999) fx = 0.9999;
                if (fy < 0) fy = 0; if (fy > 0.9999) fy = 0.9999;
                machine_mouse_abs(a->m, fx, fy);
                break;
            }
            case SDL_EVENT_MOUSE_BUTTON_DOWN: case SDL_EVENT_MOUSE_BUTTON_UP: {
                if (!a->cfg.mouse) break;
                int bit = e.button.button == SDL_BUTTON_LEFT ? 1 : (e.button.button == SDL_BUTTON_RIGHT ? 2 : (e.button.button == SDL_BUTTON_MIDDLE ? 4 : 0));
                if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN) mouse_btn |= bit; else mouse_btn &= ~bit;
                machine_mouse_buttons(a->m, mouse_btn);
                break;
            }
            case SDL_EVENT_WINDOW_FOCUS_LOST:
                mouse_btn = 0; machine_mouse_buttons(a->m, 0);
                break;
            default: break;
            }
        }
        /* hide the Windows pointer over the picture: the game draws its own */
        if (a->cfg.mouse) {
            float mx, my; SDL_GetMouseState(&mx, &my);
            float d = SDL_GetWindowPixelDensity(a->win);
            int over = (SDL_GetWindowFlags(a->win) & SDL_WINDOW_MOUSE_FOCUS) && mx * d >= a->dst.x && my * d >= a->dst.y &&
                       mx * d < a->dst.x + a->dst.w && my * d < a->dst.y + a->dst.h;
            if (over) SDL_HideCursor(); else SDL_ShowCursor();
        }

        Uint64 now = SDL_GetPerformanceCounter();
        double dt = (now - last) / freq;
        last = now;
        if (dt > 0.1) dt = 0.1;
        machine_run(a->m, dt * 1e6);
        synth_sync_clock(a->m->synth, a->m->time_us);

        if (a->audio) {
            const int bytes_per_ms = 44100 * 4 / 1000;
            int queued = SDL_GetAudioStreamQueued(a->audio);
            if (queued < 5 * bytes_per_ms) {
                static int16_t silence[44100 / 1000 * 60 * 2];
                SDL_PutAudioStreamData(a->audio, silence, sizeof silence);
                queued += (int)sizeof silence;
            }
            int n;
            while ((n = machine_audio_pull(a->m, abuf, 8192)) > 0)
                if (queued < 200 * bytes_per_ms) { SDL_PutAudioStreamData(a->audio, abuf, n * 4); queued += n * 4; }
        }
        Uint64 tnow = SDL_GetTicks();
        if (tnow - a->tempo_t0 >= 1000) {
            a->tempo = (a->m->time_us - a->tempo_emu0) / 1000.0 / (double)(tnow - a->tempo_t0);
            a->tempo_emu0 = a->m->time_us;
            a->tempo_t0 = tnow;
            update_title(a);
        }
        present(a);
        {   /* test hook: screenshot and quit after N emulated seconds */
            const char *q = getenv("BNE_DEBUG_QUIT");
            if (q && a->m->time_us >= atof(q) * 1e6) { screenshot(a); running = 0; }
        }
        double frame = (SDL_GetPerformanceCounter() - now) / freq;
        if (frame < 0.004) SDL_Delay(2);
    }
    if (a->gl) crtgl_destroy(a->gl);
    machine_destroy(a->m);
    SDL_Quit();
    return 0;
}
