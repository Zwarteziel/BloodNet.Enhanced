/* BloodNet Enhanced - emulated PC: memory, timer, keyboard, VGA, mouse,
 * AdLib, Sound Blaster, DOS, EMS and a CD-ROM drive from an ISO image.
 * Hardware parts derived from SWOTL / Blade Warrior Enhanced.
 * GPL-3.0-or-later. */
#ifndef BNE_MACHINE_H
#define BNE_MACHINE_H
#include <stdint.h>
#include <stdio.h>
#include "cpu.h"
#include "iso9660.h"
#include "../third_party/opl3.h"
#include "music.h"

#define MAX_FILES 64
#define AUDIO_RING 32768
#define MAX_PROCS 8
#define EMS_PAGES 512          /* 8 MB of expanded memory */
#define EMS_HANDLES 64
#define EMS_FRAME 0xE000       /* page frame segment */

typedef struct {
    int used, iso_entry;      /* iso_entry >= 0: a file on the CD */
    FILE *f;
    uint32_t pos;             /* position for CD files */
    uint16_t owner;           /* PSP of the program that opened it */
    int refs;                 /* duplicated handles share the file */
    int device;               /* 1 = character device (EMMXXXX0, NUL, CON) */
    int cow;                  /* opened for writing but read from the game folder: copy to the overlay on the first write */
    char name[160];
} DosFile;

typedef struct {
    uint16_t psp;
    uint16_t ret_ss, ret_sp;  /* the parent's stack inside its EXEC call */
} Proc;

typedef struct Machine {
    CPU cpu;
    uint8_t *mem;
    int log_level;
    FILE *log;

    /* drives: C = host folder, CD = ISO image */
    char hostdir[1024];       /* folder of drive C: (the installed game) */
    char overlay[1024];       /* "" or a folder over drive C: that takes all writes (GOG's cloud_saves) */
    Iso iso; int have_iso;
    int cd_drive;             /* 0 = A ... 3 = D */
    int cur_drive;            /* 2 = C */
    char cwd[26][128];        /* current directory per drive, without the drive or leading '\\' */

    /* time (virtual, microseconds) */
    double time_us;
    double clock_base;
    double ips;               /* instructions per microsecond */
    double slice_t0;
    uint64_t slice_ic0;
    int in_slice;
    double slice_deadline;

    /* PIC (master only; IRQ 0-7) */
    uint8_t pic_imr, pic_irr, pic_isr, pic_icw_step;

    /* PIT */
    uint16_t pit_reload[3];
    uint8_t pit_mode[3], pit_rw[3], pit_wstate[3], pit_rstate[3];
    uint16_t pit_latch[3]; int pit_latched[3];
    double pit_start_us[3];
    double next_irq0_us;
    uint8_t port61;

    /* keyboard */
    uint8_t kbq[256]; int kbq_head, kbq_tail;
    uint8_t kb_data;
    double kb_next_us;
    int kb_prefix_e0;

    /* VGA */
    int vmode;
    uint8_t dac[256][3];
    uint8_t dac_widx, dac_ridx, dac_wcomp, dac_rcomp, dac_mask, dac_state;
    uint8_t seq_idx, seq[8];
    uint8_t gc_idx, gc[16];
    uint8_t crtc_idx, crtc[32];
    uint8_t attr_idx, attr[32]; int attr_flip;
    uint8_t misc;
    uint8_t latch[4];
    uint8_t *vram;            /* 4 planes x 64K, used when unchained */
    int planar;
    uint32_t palette_rgba[256];
    double idle_until;
    uint64_t last_3da_ic; int poll_3da_run;
    uint64_t stat_3da, stat_dac, flip_count, retrace_count; int saw_retrace;

    /* mouse */
    int mouse_x, mouse_y, mouse_buttons, mouse_shown;
    int mouse_minx, mouse_maxx, mouse_miny, mouse_maxy;
    int mouse_press_cnt[3], mouse_rel_cnt[3];
    int mouse_press_x[3], mouse_press_y[3], mouse_rel_x[3], mouse_rel_y[3];
    int mouse_mickey_x, mouse_mickey_y;
    int mouse_gx, mouse_gy; double mouse_gfx, mouse_gfy;   /* position on the 320x200 screen (for the mickeys) */
    int mouse_gmax_x, mouse_gmax_y;   /* largest target position: the whole screen, so that pushing against the bottom edge scrolls the New York map */
    int mouse_resync;
    uint16_t mouse_cb_mask, mouse_cb_seg, mouse_cb_off;   /* event handler (INT 33h/0Ch) */
    int mouse_cb_pending, mouse_cb_busy; uint16_t mouse_cb_cond;
    double mouse_last_poll_us;

    /* OPL (AdLib) */
    opl3_chip opl;
    uint8_t opl_index[2];
    uint8_t opl_timer1, opl_timer2, opl_ctrl;
    double opl_t1_start, opl_t2_start;
    int16_t audio_ring[AUDIO_RING * 2];
    uint32_t audio_wpos, audio_rpos;
    double audio_rate;
    double audio_gen_pos;
    int spk_on;

    /* DMA controller (8-bit channels 0-3) */
    uint16_t dma_addr[4], dma_count[4], dma_base_addr[4], dma_base_count[4];
    uint8_t dma_page[4], dma_mode[4], dma_mask, dma_ff;

    /* Sound Blaster (DSP at 220h, IRQ 7, DMA 1) */
    int sb_enabled;
    uint16_t sb_base; int sb_irq, sb_dma;
    uint8_t sb_out[64]; int sb_out_n, sb_out_r;   /* bytes to read from 22Ah */
    uint8_t sb_cmd, sb_args[4]; int sb_nargs, sb_need;
    int sb_reset_state;
    int sb_speaker;
    uint8_t sb_tc;                /* time constant */
    uint32_t sb_block;            /* block length - 1 (for auto-init / DSP 2.x) */
    int sb_dma_on, sb_autoinit, sb_paused, sb_16, sb_stereo;
    uint32_t sb_left;             /* bytes left in the current block */
    double sb_frac;               /* fractional samples */
    int sb_irq_pending;           /* the DSP raised its IRQ; acked by reading 22Eh */
    int16_t sb_last;
    double sb_rate;
    uint8_t sb_mixer_idx, sb_mixer[256];
    uint8_t sb_test;

    /* MPU-401 (UART mode) */
    int mpu_uart; uint8_t mpu_out[16]; int mpu_out_n;
    uint8_t midi_msg[520]; int midi_len, midi_need; uint8_t midi_status; int midi_sysex;
    uint64_t midi_count;
    Synth *synth;              /* where the MIDI music goes (NULL = nowhere) */
    int music_volume;          /* percent, emulated synths */
    uint32_t ml_dir_pos, ml_off[64]; char ml_name[64][9]; int ml_n;   /* MUSIC.ML directory */
    struct Subs *subs; int subtitles;   /* subtitles for the speech (subtitles.c) */
    int cfg_music;             /* -1, or the music card to report from BLOODNET.CFG (byte 11) */

    /* DOS */
    DosFile files[MAX_FILES];
    Proc procs[MAX_PROCS]; int nprocs;
    uint16_t psp_seg;
    uint16_t dta_seg, dta_off;
    uint16_t last_error;
    uint8_t dos_ext_pending;
    int exited, exit_code;
    uint16_t child_exit;      /* AX for INT 21h/4Dh */
    char find_pattern[64];
    char find_dir[260]; int find_drive;
    int find_index;
    uint8_t find_attr;
    char program[260];        /* first program, for the environment */

    /* EMS */
    uint8_t *ems;                     /* EMS_PAGES * 16K */
    int ems_owner[EMS_PAGES];         /* handle owning each page, -1 free */
    int ems_handle_used[EMS_HANDLES];
    int ems_handle_pages[EMS_HANDLES];
    int *ems_handle_map[EMS_HANDLES]; /* logical page -> physical EMS page */
    char ems_handle_name[EMS_HANDLES][8];
    int ems_map[4];                   /* frame page -> EMS page (-1 = none) */
    int ems_saved[EMS_HANDLES][4]; int ems_saved_valid[EMS_HANDLES];

    /* stats */
    uint64_t int_count[256];
    uint64_t dos_calls;
    uint64_t typ_dummy;

    /* typematic */
    int typ_code;
    double typ_next_us, typ_rate_hz, typ_delay_us;
} Machine;

typedef struct {
    const char *hostdir;     /* the installed game: BLOODNET.COM etc. */
    const char *overlay;     /* NULL or a folder that takes the writes to drive C: */
    const char *iso;         /* the CD image (may be NULL) */
    int cd_drive;            /* 3 = D */
    const char *program;     /* e.g. "BLOODNET.COM" */
    const char *args;
} MachineConfig;

Machine *machine_create(const MachineConfig *cfg);
void machine_destroy(Machine *m);
void machine_run(Machine *m, double us);

void machine_key(Machine *m, int scancode, int ext, int down);
void machine_mouse_move(Machine *m, int dx, int dy);
void machine_mouse_abs(Machine *m, double fx, double fy);
void machine_mouse_buttons(Machine *m, int buttons);

int machine_render(Machine *m, uint32_t *rgba, int *w, int *h);
int machine_audio_pull(Machine *m, int16_t *out, int frames);
void machine_set_audio_rate(Machine *m, int rate);

void machine_logf(Machine *m, int level, const char *fmt, ...);

/* shared with hle.c */
void vga_set_mode(Machine *m, int mode, int clear);
void vga_set_dac(Machine *m, int i, uint8_t r, uint8_t g, uint8_t b);
const uint8_t *machine_font8x8(void);
void pic_raise(Machine *m, int irq);
double machine_now(Machine *m);
void ems_init(Machine *m);
void ems_int67(Machine *m);

void music_ml_read(Machine *m, uint32_t pos, const uint8_t *buf, uint32_t n);
#endif
