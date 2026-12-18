/* BloodNet Enhanced - subtitles for the CD version's speech.
 *
 * The CD version speaks its dialogue (SOUND\SPEECH.SL) but no longer shows
 * the text box of the diskette version. The text is still on the CD:
 *  - SPEECH.SL: word count, dword offset of the directory, the VOC files, and
 *    the directory: per file a dword offset and an 8-byte name, "L1120".
 *  - DATA\LAURA.TF and DATA\JOHN.TF: the lines for the "L" and "J" files,
 *    by number: word count, dword size, the text (lines end in CR LF), and
 *    a dword offset per line at the end of the file.
 *  - DATA\BN.TFD: the dialogue records, 18 bytes: id, type (0 = the other
 *    character speaks, 1 = Ransom Stark, others are script commands), ...,
 *    letter ('L'/'J') and line number of the speech.
 *  - DATA\BN.CFD: the characters, 324 bytes each: id, name (30 bytes), ...,
 *    and from offset 0x5C the ids of dialogue records that belong to them.
 *  - DATA\DEFAULT.FNT: the game's dialogue font (line segments).
 * When the game starts reading a speech file, the matching line is drawn in
 * a box like the diskette version's: next to Stark's portrait at the bottom
 * left for his lines, next to the other character's at the top right.
 * On the core: the reads come from GameInfo.file_event (bn_subs_file_read in
 * this file), the box is drawn by GameInfo.render_over.
 * GPL-3.0-or-later. */
#include "machine.h"
#include "bn.h"
#include "subtitles.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#define MAXREC 8192
typedef struct { uint16_t id, type; char letter; uint16_t num; } Rec;
typedef struct { uint32_t off, size; char name[9]; } Voc;
typedef struct { int w; int nops; int8_t ops[40][5]; } Glyph;

struct Subs {
    int loaded, ok;
    /* text */
    char *tf_data[2]; uint32_t *tf_off[2]; int tf_n[2]; uint32_t tf_size[2];   /* 0 = L (LAURA), 1 = J (JOHN) */
    /* the diskette version's text (DATA\BN.EL), for lines the CD's files leave empty */
    uint8_t *el; uint32_t el_size;
    const uint8_t *el_sub[2]; uint32_t el_sub_size[2]; int el_n[2];
    /* dialogue records and their owners */
    Rec *rec; int nrec;
    int16_t *owner;              /* by record id: character index, -1 none, -2 several */
    char (*cname)[31]; int nchar;
    /* speech directory */
    uint32_t dir_pos; Voc *voc; int nvoc;
    /* records the game read last (a block of 10) */
    uint16_t recent[64]; int nrecent;
    /* font */
    Glyph g[128]; int font_h;
    /* what is shown */
    int active; int player;
    char name[40];
    char text[4096];
    double t_start, t_end;
    char last_npc[31]; double last_npc_t;
    double dma_off_since;
};

/* ------------------------------------------------------------------ loading */
static uint8_t *read_cd(Machine *m, const char *path, uint32_t *size) {
    if (!m->have_iso) return NULL;
    int e = iso_find(&m->iso, path);
    if (e < 0) return NULL;
    uint32_t n = m->iso.e[e].size;
    uint8_t *b = malloc(n + 1);
    if (!b) return NULL;
    if (iso_read(&m->iso, e, 0, b, n) != n) { free(b); return NULL; }
    b[n] = 0; *size = n;
    return b;
}
static uint16_t w16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static uint32_t d32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

static void load_tf(Subs *s, Machine *m, int k, const char *path) {
    uint32_t n; uint8_t *b = read_cd(m, path, &n);
    if (!b || n < 6) { free(b); return; }
    int cnt = w16(b);
    if ((uint32_t)cnt * 4 + 6 > n) { free(b); return; }
    s->tf_data[k] = (char *)b; s->tf_size[k] = n; s->tf_n[k] = cnt;
    s->tf_off[k] = malloc(sizeof(uint32_t) * (size_t)cnt);
    for (int i = 0; i < cnt; i++) s->tf_off[k][i] = d32(b + n - 4 * (uint32_t)cnt + 4 * (uint32_t)i);
}

/* BN.EL: word count, dword offset of the directory, sub-files in the .TF
 * format ("john", "laura", ...; the lines have no line ends: each ends where
 * the next begins), and the directory (dword offset, 8-byte name). */
static void load_el(Subs *s, Machine *m) {
    uint32_t n; uint8_t *b = read_cd(m, "BLOODNET/DATA/BN.EL", &n);
    if (!b || n < 6) { free(b); return; }
    int cnt = w16(b); uint32_t dir = d32(b + 2);
    if (dir + (uint32_t)cnt * 12 > n) { free(b); return; }
    s->el = b; s->el_size = n;
    for (int i = 0; i < cnt; i++) {
        uint32_t off = d32(b + dir + i * 12), end = dir;
        for (int j = 0; j < cnt; j++) { uint32_t o2 = d32(b + dir + j * 12); if (o2 > off && o2 < end) end = o2; }
        char nm[9]; memcpy(nm, b + dir + i * 12 + 4, 8); nm[8] = 0;
        int k = !strcmp(nm, "laura") ? 0 : !strcmp(nm, "john") ? 1 : -1;
        if (k < 0 || end <= off + 6) continue;
        const uint8_t *sb = b + off; uint32_t ss = end - off;
        int lc = w16(sb);
        if ((uint32_t)lc * 4 + 6 > ss) continue;
        s->el_sub[k] = sb; s->el_sub_size[k] = ss; s->el_n[k] = lc;
    }
}
/* line num of sub-file k of BN.EL into out; returns its length */
static int el_line(Subs *s, int k, int num, char *out, int outsz) {
    if (!s->el_sub[k] || num < 0 || num >= s->el_n[k]) return 0;
    const uint8_t *sb = s->el_sub[k]; uint32_t ss = s->el_sub_size[k];
    uint32_t idx = ss - 4 * (uint32_t)s->el_n[k];
    uint32_t start = d32(sb + idx + 4 * (uint32_t)num), end = idx;
    for (int i = 0; i < s->el_n[k]; i++) { uint32_t o = d32(sb + idx + 4 * (uint32_t)i); if (o > start && o < end) end = o; }
    if (start >= end) return 0;
    int len = 0;
    for (uint32_t p = start; p < end && len < outsz - 1; p++) { if (sb[p] == 0) break; out[len++] = (char)sb[p]; }
    out[len] = 0;
    return len;
}

static void load_font(Subs *s, Machine *m) {
    uint32_t n; uint8_t *b = read_cd(m, "BLOODNET/DATA/DEFAULT.FNT", &n);
    if (!b || n < 6) { free(b); return; }
    s->font_h = w16(b);
    uint32_t p = 6;
    while (p + 4 <= n) {
        int code = w16(b + p), w = w16(b + p + 2); p += 4;
        Glyph g = {0}; g.w = w;
        while (p < n) {
            int t = b[p++];
            if (t == 0) break;
            int len = t == 1 ? 2 : 4;
            if (p + (uint32_t)len > n || (t != 1 && t != 2 && t != 3)) { p = n; break; }
            if (g.nops < 40) { g.ops[g.nops][0] = (int8_t)t; for (int i = 0; i < len; i++) g.ops[g.nops][1 + i] = (int8_t)b[p + i]; g.nops++; }
            p += (uint32_t)len;
        }
        if (code >= 0 && code < 128) s->g[code] = g;
    }
    free(b);
}

static void subs_load(Machine *m) {
    Subs *s = S.subs;
    s->loaded = 1;
    load_tf(s, m, 0, "BLOODNET/DATA/LAURA.TF");
    load_tf(s, m, 1, "BLOODNET/DATA/JOHN.TF");
    load_font(s, m);
    load_el(s, m);
    uint32_t n; uint8_t *b = read_cd(m, "BLOODNET/DATA/BN.TFD", &n);
    if (b) {
        s->nrec = (int)(n / 18);
        s->rec = calloc((size_t)s->nrec, sizeof(Rec));
        for (int i = 0; i < s->nrec; i++) {
            const uint8_t *r = b + i * 18;
            s->rec[i].id = w16(r); s->rec[i].type = w16(r + 2);
            s->rec[i].letter = (char)toupper(r[14]); s->rec[i].num = w16(r + 16);
        }
        free(b);
    }
    s->owner = malloc(sizeof(int16_t) * 65536);
    for (int i = 0; i < 65536; i++) s->owner[i] = -1;
    b = read_cd(m, "BLOODNET/DATA/BN.CFD", &n);
    if (b) {
        s->nchar = (int)(n / 324);
        s->cname = calloc((size_t)s->nchar, sizeof *s->cname);
        for (int c = 0; c < s->nchar; c++) {
            const uint8_t *r = b + c * 324;
            memcpy(s->cname[c], r + 2, 30); s->cname[c][30] = 0;
            for (int k = 0x5C; k + 2 <= 324; k += 2) {
                uint16_t id = w16(r + k);
                if (id == 0 || id == 0xFFFF) continue;
                s->owner[id] = s->owner[id] == -1 || s->owner[id] == c ? (int16_t)c : -2;
            }
        }
        free(b);
    }
    s->ok = s->tf_data[0] && s->tf_data[1] && s->nrec && s->font_h;
    machine_logf(m, 0, "Subtitles: %s (%d + %d lines, %d dialogue records, %d characters)\n",
                 s->ok ? "ready" : "text not found on the CD", s->tf_n[0], s->tf_n[1], s->nrec, s->nchar);
}

/* ------------------------------------------------------------------ who speaks */
static const Rec *find_rec(Subs *s, char letter, int num) {
    for (int i = 0; i < s->nrecent; i++) {   /* the block the game has just read */
        uint16_t id = s->recent[i];
        for (int j = 0; j < s->nrec; j++)
            if (s->rec[j].id == id && s->rec[j].letter == letter && s->rec[j].num == num) return &s->rec[j];
    }
    for (int j = 0; j < s->nrec; j++) if (s->rec[j].letter == letter && s->rec[j].num == num && s->rec[j].type <= 1) return &s->rec[j];
    return NULL;
}
static int owner_of(Subs *s, int id) { return id >= 0 && id < 65536 && s->owner[id] >= 0 ? s->owner[id] : -1; }
/* A record that no character lists: the character of the nearest listed
 * records, if the nearest by id and the nearest by line number agree. */
static int guess_owner(Subs *s, const Rec *r) {
    /* the records the game read with this one (the rest of the conversation) */
    int v = -1, mixed = 0;
    for (int i = 0; i < s->nrecent; i++) {
        int o = owner_of(s, s->recent[i]);
        if (o < 0 || abs((int)s->recent[i] - (int)r->id) > 12) continue;
        if (v < 0) v = o; else if (o != v && strcmp(s->cname[o], s->cname[v])) mixed = 1;
    }
    if (v >= 0 && !mixed) return v;
    int a = -1, da = 1 << 30;
    for (int d = 1; d <= 4 && a < 0; d++) {
        int lo = owner_of(s, r->id - d), hi = owner_of(s, r->id + d);
        if (lo >= 0 && hi >= 0 && lo != hi) return -1;
        if (lo >= 0) { a = lo; da = d; } else if (hi >= 0) { a = hi; da = d; }
    }
    if (a < 0) return -1;
    int b = -1, db = 1 << 30;
    for (int j = 0; j < s->nrec; j++) {
        const Rec *q = &s->rec[j];
        if (q->letter != r->letter || q->type != 0 || q == r) continue;
        int o = owner_of(s, q->id); if (o < 0) continue;
        int d = abs((int)q->num - (int)r->num);
        if (d < db) { db = d; b = o; }
    }
    (void)da;
    return db <= 6 && b == a ? a : -1;
}

/* ------------------------------------------------------------------ hooks */
Subs *subs_create(void) { return calloc(1, sizeof(Subs)); }
void subs_destroy(Subs *s) {
    if (!s) return;
    for (int k = 0; k < 2; k++) { free(s->tf_data[k]); free(s->tf_off[k]); }
    free(s->el);
    free(s->rec); free(s->owner); free(s->cname); free(s->voc); free(s);
}

void subs_tfd_read(Machine *m, uint32_t pos, const uint8_t *buf, uint32_t n) {
    Subs *s = S.subs; (void)pos;
    if (!s) return;
    s->nrecent = 0;
    for (uint32_t i = 0; i + 18 <= n && s->nrecent < 64; i += 18) s->recent[s->nrecent++] = w16(buf + i);
}

static int cmp_voc(const void *a, const void *b) {
    uint32_t x = ((const Voc *)a)->off, y = ((const Voc *)b)->off;
    return x < y ? -1 : x > y;
}

void subs_speech_read(Machine *m, uint32_t pos, const uint8_t *buf, uint32_t n, uint32_t file_size) {
    Subs *s = S.subs;
    if (!s) return;
    if (pos == 0 && n >= 6) { s->dir_pos = d32(buf + 2); return; }
    if (pos == s->dir_pos && s->dir_pos) {
        if (!s->loaded) subs_load(m);
        free(s->voc);
        s->nvoc = (int)(n / 12);
        s->voc = calloc((size_t)s->nvoc + 1, sizeof(Voc));
        for (int i = 0; i < s->nvoc; i++) {
            s->voc[i].off = d32(buf + i * 12);
            memcpy(s->voc[i].name, buf + i * 12 + 4, 8); s->voc[i].name[8] = 0;
        }
        qsort(s->voc, (size_t)s->nvoc, sizeof(Voc), cmp_voc);
        for (int i = 0; i < s->nvoc; i++) s->voc[i].size = (i + 1 < s->nvoc ? s->voc[i + 1].off : s->dir_pos) - s->voc[i].off;
        (void)file_size;
        return;
    }
    if (!s->ok || !s->nvoc || !S.subtitles) return;
    /* the start of a speech file? */
    int lo = 0, hi = s->nvoc - 1, f = -1;
    while (lo <= hi) { int mid = (lo + hi) / 2; if (s->voc[mid].off == pos) { f = mid; break; } if (s->voc[mid].off < pos) lo = mid + 1; else hi = mid - 1; }
    if (f < 0) return;
    const Voc *v = &s->voc[f];
    char letter = (char)toupper((unsigned char)v->name[0]);
    int k = letter == 'L' ? 0 : letter == 'J' ? 1 : -1;
    int num = atoi(v->name + 1);
    if (k < 0 || num < 0 || num >= s->tf_n[k]) return;
    /* the text: up to CR LF */
    const char *t = s->tf_data[k] + s->tf_off[k][num];
    const char *end = s->tf_data[k] + s->tf_size[k];
    int len = 0;
    while (t + len < end && t[len] != '\r' && t[len] != '\n' && len < (int)sizeof s->text - 1) len++;
    memcpy(s->text, t, (size_t)len); s->text[len] = 0;
    {   /* an empty line on the CD (the poem in the cafe): the diskette's text */
        int blank = 1;
        for (int i = 0; i < len; i++) if (s->text[i] != ' ') blank = 0;
        if (blank) len = el_line(s, k, num, s->text, (int)sizeof s->text);
    }
    /* the diskette's box breaks verses with runs of dots: real line breaks */
    for (int i = 0; i < len; ) {
        int j = i; while (j < len && s->text[j] == '.') j++;
        if (j - i >= 4) {
            int a = i, b = j;
            while (a > 0 && s->text[a - 1] == ' ') a--;
            while (b < len && s->text[b] == ' ') b++;
            s->text[a] = '\n';
            memmove(s->text + a + 1, s->text + b, (size_t)(len - b + 1));
            len -= b - a - 1; i = a + 1;
        } else i = j > i ? j : i + 1;
    }
    /* single spaces, as in the diskette version */
    int o2 = 0;
    for (int i = 0; i < len; i++) if (!(s->text[i] == ' ' && o2 && s->text[o2 - 1] == ' ')) s->text[o2++] = s->text[i];
    len = o2; s->text[len] = 0;
    while (len && s->text[len - 1] == ' ') s->text[--len] = 0;
    if (!len) return;
    /* how long it plays: 8-bit mono VOC, the rate from the first block */
    double rate = 11025;
    if (n >= 32 && !memcmp(buf, "Creative Voice File", 19)) {
        int hs = w16(buf + 20);
        if (hs + 6 <= (int)n && buf[hs] == 1) rate = 1000000.0 / (256 - buf[hs + 4]);
        else if (hs + 12 <= (int)n && buf[hs] == 9) rate = d32(buf + hs + 4);
    }
    double dur = (v->size > 64 ? v->size - 32 : v->size) / rate;
    /* who speaks */
    const Rec *r = find_rec(s, letter, num);
    double now = m->time_us;
    s->player = r && r->type == 1;
    s->name[0] = 0;
    if (s->player) snprintf(s->name, sizeof s->name, "Ransom Stark");
    else if (r) {
        int o = owner_of(s, r->id);
        if (o < 0) o = guess_owner(s, r);
        if (o >= 0) snprintf(s->name, sizeof s->name, "%s", s->cname[o]);
        else if (s->last_npc[0] && now - s->last_npc_t < 60e6) snprintf(s->name, sizeof s->name, "%s", s->last_npc);
    }
    if (!s->player && s->name[0]) { snprintf(s->last_npc, sizeof s->last_npc, "%s", s->name); s->last_npc_t = now; }
    s->t_start = now; s->t_end = now + dur * 1e6 + 300000;
    s->dma_off_since = -1;
    s->active = 1;
    machine_logf(m, 1, "speech %s (%.1f s, %s): %s\n", v->name, dur, s->name[0] ? s->name : "?", s->text);
}

/* ------------------------------------------------------------------ drawing */
#define TEXT_RGB 0xFF6DC3DFu      /* (223,195,109) as 0xAABBGGRR */
static void put(uint32_t *px, int w, int h, int x, int y, uint32_t c) { if (x >= 0 && y >= 0 && x < w && y < h) px[y * w + x] = c; }
static uint32_t grey(int v) { return 0xFF000000u | (uint32_t)v << 16 | (uint32_t)v << 8 | (uint32_t)v; }

static int text_w(Subs *s, const char *t, int n) {
    int w = 0;
    for (int i = 0; i < n; i++) { unsigned c = (unsigned char)t[i]; w += c < 128 && s->g[c].w ? s->g[c].w : 5; }
    return w;
}
static void draw_text(Subs *s, uint32_t *px, int W, int H, int x, int y, const char *t, int n, uint32_t col) {
    for (int i = 0; i < n; i++) {
        unsigned c = (unsigned char)t[i];
        const Glyph *g = c < 128 ? &s->g[c] : NULL;
        if (!g || !g->w) { x += 5; continue; }
        for (int k = 0; k < g->nops; k++) {
            const int8_t *o = g->ops[k];
            if (o[0] == 1) put(px, W, H, x + o[2], y + o[1], col);
            else if (o[0] == 2) {
                int y1 = o[1], x1 = o[2], y2 = o[3], x2 = o[4];
                int steps = abs(y2 - y1) > abs(x2 - x1) ? abs(y2 - y1) : abs(x2 - x1);
                if (!steps) steps = 1;
                for (int i2 = 0; i2 <= steps; i2++)
                    put(px, W, H, x + x1 + (x2 - x1) * i2 / steps, y + y1 + (y2 - y1) * i2 / steps, col);
            } else if (o[0] == 3) {
                for (int yy = 0; yy < o[3]; yy++) for (int xx = 0; xx < o[4]; xx++) put(px, W, H, x + o[2] + xx, y + o[1] + yy, col);
            }
        }
        x += g->w;
    }
}

/* The frame, after the diskette version's: 7 pixels of chain-like bands with
 * short breaks (no long unbroken lines). Grey levels by distance d from the
 * outer edge (0-6) and position t along the edge. */
static const uint8_t frame_corner[7][7] = {
    {219, 178, 178, 178,   0, 178, 178},
    {178,   0,   0, 219,   0,   0,   0},
    {178,   0, 105, 219, 219, 178, 219},
    {219,   0, 178, 142, 105, 142, 178},
    {178,   0, 178, 178,   0,   0, 219},
    {142,   0,   0, 219, 105, 142, 178},
    {178,   0, 105, 219,   0,   0, 219},
};
static const uint8_t frame_h[7][4] = {          /* top and bottom edges */
    {0, 178, 178, 105}, {0, 0, 0, 0}, {219, 178, 178, 178}, {105, 69, 105, 0},
    {142, 69, 142, 0}, {178, 0, 178, 178}, {0, 0, 0, 0},
};
static const uint8_t frame_v[7][4] = {          /* left and right edges */
    {142, 178, 142, 178}, {0, 0, 0, 0}, {105, 219, 178, 0}, {219, 178, 178, 178},
    {0, 105, 0, 105}, {0, 142, 0, 142}, {219, 178, 219, 178},
};
static void draw_box(uint32_t *px, int W, int H, int x0, int y0, int x1, int y1) {
    for (int y = y0; y <= y1; y++)
        for (int x = x0; x <= x1; x++) {
            int dx = x - x0 < x1 - x ? x - x0 : x1 - x;          /* distance to the left/right edge */
            int dy = y - y0 < y1 - y ? y - y0 : y1 - y;
            int v;
            if (dx < 7 && dy < 7) v = frame_corner[dy][dx];
            else if (dy < 7) v = frame_h[dy][(x - x0) & 3];
            else if (dx < 7) v = frame_v[dx][(y - y0) & 3];
            else v = 0;
            put(px, W, H, x, y, grey(v));
        }
}

void subs_draw(Machine *m, uint32_t *px, int W, int H) {
    Subs *s = S.subs;
    if (!s || !s->active || !S.subtitles || W != 320 || H != 200) return;
    double now = m->time_us;
    /* the speech has stopped (skipped) or its time is over */
    if (!m->sb_dma_on || m->sb_paused) { if (s->dma_off_since < 0) s->dma_off_since = now; }
    else s->dma_off_since = -1;
    if (now > s->t_end || (s->dma_off_since >= 0 && now - s->dma_off_since > 400000 && now - s->t_start > 500000)) { s->active = 0; return; }

    /* wrap into lines of the box's width */
    const int bw = 208, inner = bw - 2 * 11;
    const char *t = s->text; int tl = (int)strlen(t);
    int ls[160], ln[160], nl = 0, p = 0;
    while (p < tl && nl < 160) {
        while (p < tl && (t[p] == ' ' || t[p] == '\n')) p++;
        if (p >= tl) break;
        int e = p, last = -1;
        while (e < tl && t[e] != '\n' && text_w(s, t + p, e - p + 1) <= inner) { if (t[e] == ' ') last = e; e++; }
        if (e < tl && t[e] != '\n' && last > p) e = last;
        ls[nl] = p; ln[nl] = e - p; nl++;
        p = e;
    }
    /* pages of at most 5 lines, shown in turn by their share of the text */
    const int per = 5;
    int pages = (nl + per - 1) / per, page = 0;
    if (pages > 1) {
        double frac = (now - s->t_start) / (s->t_end - 300000 - s->t_start);
        int chars = 0, total = tl ? tl : 1;
        for (page = 0; page < pages - 1; page++) {
            for (int i = page * per; i < (page + 1) * per && i < nl; i++) chars += ln[i];
            if ((double)chars / total > frac) break;
        }
    }
    int first = page * per, cnt = nl - first < per ? nl - first : per;
    int lh = s->font_h + 2;
    int has_name = s->name[0] != 0;
    int bh = 9 + (has_name ? lh + 1 : 0) + cnt * lh + 6;
    int x0, y0;
    if (s->player) { x0 = 50; y0 = 195 - bh; }      /* next to Stark, bottom left */
    else { x0 = 62; y0 = 2; }                         /* next to the other character, top right */
    draw_box(px, W, H, x0, y0, x0 + bw - 1, y0 + bh - 1);
    int y = y0 + 9 + s->font_h - 2;
    if (has_name) {
        int nw = text_w(s, s->name, (int)strlen(s->name));
        draw_text(s, px, W, H, x0 + (bw - nw) / 2, y, s->name, (int)strlen(s->name), TEXT_RGB);
        y += lh + 1;
    }
    for (int i = 0; i < cnt; i++, y += lh) draw_text(s, px, W, H, x0 + 11, y, t + ls[first + i], ln[first + i], TEXT_RGB);
}

/* After a read (GameInfo.file_event, FILE_READ) of SPEECH.SL or BN.TFD: the
 * game's registers are still those of the call, so DS:DX is the buffer and
 * BX the handle; the bytes are copied out of the game's memory. */
void bn_subs_file_read(Machine *m, const char *path, unsigned done) {
    const char *b = strrchr(path, '\\'); const char *b2 = strrchr(path, '/');
    if (b2 > b) b = b2;
    b = b ? b + 1 : path;
    int speech = !strcasecmp(b, "SPEECH.SL"), tfd = !strcasecmp(b, "BN.TFD");
    if ((!speech && !tfd) || !S.subs || !done) return;
    CPU *c = &m->cpu;
    int h = CPU_W(c, BX);
    if (h < 0 || h >= MAX_FILES || !m->files[h].used) return;
    DosFile *f = &m->files[h];
    uint32_t after = f->iso_entry >= 0 ? f->pos : (uint32_t)ftell(f->f);
    uint32_t pos = after - done;
    uint32_t addr = ((uint32_t)c->s[DS] << 4) + CPU_W(c, DX);
    static uint8_t buf[65536 * 2];
    /* the start of a speech file needs only its header; the directory all */
    uint32_t n = done;
    if (speech && pos != S.subs->dir_pos && n > 4096) n = 4096;
    if (n > sizeof buf) n = sizeof buf;
    for (uint32_t i = 0; i < n; i++) buf[i] = mem_rb(c, addr + i);
    if (speech) {
        subs_speech_read(m, pos, buf, n, f->iso_entry >= 0 ? m->iso.e[f->iso_entry].size : 0);
    } else subs_tfd_read(m, pos, buf, n);
}
