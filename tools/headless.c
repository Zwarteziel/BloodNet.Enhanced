/* Headless test runner: runs the game with a scripted input timeline and
 * writes screenshots as PPM. Usage:
 *   headless <hostdir> <iso> <total_ms> <script> [loglevel] [program]
 * Script lines:  <ms> key <hex scancode> [ext]   (press, release after 80 ms)
 *                <ms> type <text>
 *                <ms> shot <name>
 *                <ms> mouse <x0..1> <y0..1>
 *                <ms> click <buttons>
 *                <ms> log <level>
 *                <ms> state */
#include "../src/machine.h"
#include "../src/subtitles.h"
#include "../src/hle.h"
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

typedef struct { double t; char cmd[16]; char arg[128]; } Ev;

static int ascii_to_scan(char ch, int *shift) {
    static const char *row = "\x1b" "1234567890-=\b\tqwertyuiop[]\r\0asdfghjkl;'`\0\\zxcvbnm,./";
    *shift = 0;
    if (isupper((unsigned char)ch)) { *shift = 1; ch = (char)tolower((unsigned char)ch); }
    if (ch == ' ') return 0x39;
    for (int i = 0; i < 0x35; i++) if (row[i] == ch && ch) return i + 1;
    return 0;
}

static void shot(Machine *m, const char *name) {
    static uint32_t buf[640 * 480];
    int w, h;
    machine_render(m, buf, &w, &h);
    char fn[256]; snprintf(fn, sizeof fn, "%s.ppm", name);
    FILE *f = fopen(fn, "wb");
    fprintf(f, "P6 %d %d 255\n", w, h);
    for (int i = 0; i < w * h; i++) { uint32_t p = buf[i]; fputc(p & 255, f); fputc((p >> 8) & 255, f); fputc((p >> 16) & 255, f); }
    fclose(f);
    fprintf(stderr, "[shot] %s (%dx%d) mode %02X t=%.0fms CS:IP=%04X:%04X\n", fn, w, h, m->vmode, m->time_us / 1000, m->cpu.s[CS], m->cpu.ip);
}

static void state(Machine *m) {
    CPU *c = &m->cpu;
    fprintf(stderr, "[state] t=%.0fms CS:IP=%04X:%04X SS:SP=%04X:%04X EAX=%08X EBX=%08X ECX=%08X EDX=%08X ESI=%08X EDI=%08X DS=%04X ES=%04X FL=%04X halted=%d psp=%04X ips=%.1f\n",
            m->time_us / 1000, c->s[CS], c->ip, c->s[SS], (unsigned)R16(c, SP), c->r[EAX], c->r[EBX], c->r[ECX], c->r[EDX], c->r[ESI], c->r[EDI], c->s[DS], c->s[ES], (unsigned)c->fl, c->halted, m->psp_seg, m->ips);
    fprintf(stderr, "[state] int counts: 08=%llu 10=%llu 16=%llu 21=%llu 2F=%llu 33=%llu 67=%llu; vmode %02X\n",
            (unsigned long long)m->int_count[8], (unsigned long long)m->int_count[0x10], (unsigned long long)m->int_count[0x16], (unsigned long long)m->int_count[0x21],
            (unsigned long long)m->int_count[0x2F], (unsigned long long)m->int_count[0x33], (unsigned long long)m->int_count[0x67], m->vmode);
    fprintf(stderr, "[state] recent:");
    for (int i = 0; i < 16; i++) { uint32_t t = c->trace[(c->trace_pos - 16 + i) & 63]; fprintf(stderr, " %04X:%04X", t >> 16, t & 0xFFFF); }
    fprintf(stderr, "\n");
}

int main(int argc, char **argv) {
    if (argc < 5) { fprintf(stderr, "usage: headless <hostdir> <iso> <ms> <script> [loglevel] [program]\n"); return 1; }
    MachineConfig cfg = {0};
    cfg.hostdir = argv[1];
    cfg.iso = strcmp(argv[2], "none") ? argv[2] : NULL;
    cfg.overlay = getenv("BNE_OVERLAY");
    cfg.cd_drive = 3;
    cfg.program = argc > 6 ? argv[6] : "BLOODNET.COM";
    cfg.args = getenv("BNE_ARGS") ? getenv("BNE_ARGS") : "";
    Machine *m = machine_create(&cfg);
    if (!m) return 1;
    if (argc > 5) m->log_level = atoi(argv[5]);
    if (getenv("BNE_TRACE_CS")) { m->cpu.trace_cs = (int)strtol(getenv("BNE_TRACE_CS"), NULL, 16); m->cpu.trace_left = getenv("BNE_TRACE_N") ? atol(getenv("BNE_TRACE_N")) : 2000; }
    if (getenv("BNE_CLOCK")) m->clock_base = atof(getenv("BNE_CLOCK"));
    /* music: BNE_MUSIC=mt32|gm|adlib|none, BNE_SYNTH=mt32emu:<romdir> | sc55:<romdir> */
    if (getenv("BNE_MUSIC")) {
        const char *mu = getenv("BNE_MUSIC");
        m->cfg_music = !strcmp(mu, "mt32") ? 2 : !strcmp(mu, "gm") ? 1 : !strcmp(mu, "adlib") ? 5 : 0;
    }
    if (getenv("BNE_SYNTH")) {
        char err[256]; const char *sy = getenv("BNE_SYNTH");
        synth_set_mt32_model(getenv("BNE_MT32MODEL") && !strcmp(getenv("BNE_MT32MODEL"), "mt32"));
        int kind = !strncmp(sy, "mt32emu:", 8) ? SYNTH_MT32EMU : !strncmp(sy, "sc55:", 5) ? SYNTH_SC55 : !strncmp(sy, "amiga:", 6) ? SYNTH_AMIGA : SYNTH_NONE;
        m->synth = synth_open(kind, strchr(sy, ':') + 1, 44100, 0, err, sizeof err);
        fprintf(stderr, "synth: %s %s\n", synth_name(m->synth), m->synth ? "" : err);
    }
    double total = atof(argv[3]);
    FILE *wav = NULL; long wav_frames = 0;
    if (getenv("BNE_WAV")) { wav = fopen(getenv("BNE_WAV"), "wb"); machine_set_audio_rate(m, 44100); fseek(wav, 44, SEEK_SET); }
    Ev ev[512]; int nev = 0;
    FILE *sf = fopen(argv[4], "r");
    char line[256];
    while (sf && fgets(line, sizeof line, sf) && nev < 512) {
        if (line[0] == '#' || line[0] == '\n') continue;
        Ev *e = &ev[nev];
        e->arg[0] = 0;
        int n = 0;
        if (sscanf(line, "%lf %15s %n", &e->t, e->cmd, &n) >= 2) {
            snprintf(e->arg, sizeof e->arg, "%s", line + n);
            size_t l = strlen(e->arg); while (l && (e->arg[l - 1] == '\n' || e->arg[l - 1] == '\r')) e->arg[--l] = 0;
            nev++;
        }
    }
    if (sf) fclose(sf);
    int ei = 0;
    double step = 5.0;
    for (double t = 0; t < total && !m->exited; t += step) {
        while (ei < nev && ev[ei].t <= t) {
            Ev *e = &ev[ei++];
            if (!strcmp(e->cmd, "shot")) shot(m, e->arg);
            else if (!strcmp(e->cmd, "state")) state(m);
            else if (!strcmp(e->cmd, "dump")) { FILE *f = fopen(e->arg, "wb"); fwrite(m->mem, 1, 0x110000, f); fclose(f); }
            else if (!strcmp(e->cmd, "log")) m->log_level = atoi(e->arg);
            else if (!strcmp(e->cmd, "key")) {
                unsigned sc; int x = 0;
                sscanf(e->arg, "%x %d", &sc, &x);
                machine_key(m, (int)sc, x, 1); machine_run(m, 80000); machine_key(m, (int)sc, x, 0);
            } else if (!strcmp(e->cmd, "type")) {
                for (const char *p = e->arg; *p; p++) {
                    int sh, sc = ascii_to_scan(*p, &sh);
                    if (!sc) continue;
                    if (sh) machine_key(m, 0x2A, 0, 1);
                    machine_key(m, sc, 0, 1); machine_run(m, 60000); machine_key(m, sc, 0, 0);
                    if (sh) machine_key(m, 0x2A, 0, 0);
                    machine_run(m, 60000);
                }
            } else if (!strcmp(e->cmd, "mouse")) {
                double x, y; sscanf(e->arg, "%lf %lf", &x, &y); machine_mouse_abs(m, x, y);
            } else if (!strcmp(e->cmd, "speech")) {
                subs_debug_play(m, e->arg);
            } else if (!strcmp(e->cmd, "click")) {
                int b = atoi(e->arg); machine_mouse_buttons(m, b); machine_run(m, 100000); machine_mouse_buttons(m, 0);
            }
        }
        double tgt = (t + step) * 1000;
        if (tgt > m->time_us) machine_run(m, tgt - m->time_us);
        if (wav) { int16_t ab[4096 * 2]; int n; while ((n = machine_audio_pull(m, ab, 4096)) > 0) { fwrite(ab, 4, (size_t)n, wav); wav_frames += n; } }
    }
    state(m);
    if (getenv("BNE_DUMP")) { FILE *f = fopen(getenv("BNE_DUMP"), "wb"); fwrite(m->mem, 1, 0x110000, f); fclose(f); }
    if (wav) {
        uint32_t data = (uint32_t)(wav_frames * 4);
        fseek(wav, 0, SEEK_SET);
        uint8_t h[44] = "RIFF....WAVEfmt ";
        uint32_t v;
        v = 36 + data; memcpy(h + 4, &v, 4);
        v = 16; memcpy(h + 16, &v, 4);
        uint16_t s = 1; memcpy(h + 20, &s, 2); s = 2; memcpy(h + 22, &s, 2);
        v = 44100; memcpy(h + 24, &v, 4); v = 44100 * 4; memcpy(h + 28, &v, 4);
        s = 4; memcpy(h + 32, &s, 2); s = 16; memcpy(h + 34, &s, 2);
        memcpy(h + 36, "data", 4); memcpy(h + 40, &data, 4);
        fwrite(h, 1, 44, wav); fclose(wav);
    }
    fprintf(stderr, "exited=%d code=%d midi messages=%llu\n", m->exited, m->exit_code, (unsigned long long)m->midi_count);
    machine_destroy(m);
    return 0;
}
