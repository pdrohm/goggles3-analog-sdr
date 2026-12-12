/* SPDX-License-Identifier: AGPL-3.0-or-later
 * fpv.h — streaming FM-CVBS (PAL/NTSC) decoder for Sparrow2 I/Q, line by line.
 * Freestanding C99: no libc, no libm.
 *
 * Input: int16 I/Q at 15.36 MSPS, 1 or 2 lanes (antennas), any chunk size.
 * Front-end (per lane): DC removal -> half-band Hilbert split into the lower
 * and upper half of the band, decimate by 2 (7.68 MSPS) -> FM discriminator
 * product, both lanes added (MRC).  When the receiver clips (high gain) the
 * upper half holds the mirror of the picture: it is folded back.  At very low
 * level a narrow filter is used.  Then: zero-phase FIR, atan2, amplitude.
 * Back-end: H-sync flywheel on the amplitude dip (the sync tip is outside the
 * radio filter) or on the frequency minimum, V-sync row, clamp on the back
 * porch, cubic resample to FPV_W pixels.  Each line is given to the caller as
 * soon as it is complete.
 */
#ifndef FPV_H
#define FPV_H
#include <stdint.h>

#define FPV_W        640
#define FPV_FS2      7680000.0       /* rate after the front-end */
#define FPV_NB       512             /* front-end block (output samples) */
#define FPV_TMAX     8               /* max Hilbert half-taps */
#define FPV_MMAX     16              /* max post-FIR half length */
#define FPV_LBUF     16384           /* line buffer (output samples) */
#define FPV_NFMAX    320
#define FPV_MAXROWS  256             /* rows kept for one snapshot capture */
#define FPV_CW       128             /* colour samples per line (active part) */
#define FPV_CRING    32768           /* colour ring: 1.92 MSPS, 17 ms (cfg.ch_async: the rows take their colour later) */

enum { FPV_SIDE_AUTO = 0, FPV_SIDE_NEG = 1, FPV_SIDE_POS = 2, FPV_SIDE_CENTER = 3 };
enum { FPV_ST_LOW = 0, FPV_ST_MID = 1, FPV_ST_HIGH = 2 };

typedef struct {
    int   lanes;         /* 1 or 2 */
    int   force_std;     /* 0 auto, 1 PAL, 2 NTSC */
    int   side;          /* FPV_SIDE_* */
    int   hilb_t;        /* Hilbert half-taps: 4, 6 or 8 */
    int   fold;          /* 0 never, 1 auto (when the upper half is strong), 2 always */
    float fold_lo, fold_hi;   /* upper/lower power ratio where the fold starts / is full */
    float low_rms;       /* per-lane rms below this = low state (narrow filter) */
    float min_rms;       /* below this = no signal */
    int   post;          /* post filter: 0 = 3.0 MHz, 1 = 2.6 MHz, 2 = 1.5 MHz, 3 = auto (2.6 mid, 1.5 high),
                          * 4 = follows the noise of the back porch (3.0 clean, 2.6, 1.5 noisy) */
    int   notch;         /* 1 = 2.066 MHz notch on the video */
    float g1, g2;        /* H flywheel gains (phase, period) */
    float vs_thr;        /* a row with the carrier gone for more than this part = V-sync row */
    float good_thr;      /* a row with amplitude below good_thr * reference = bad row */
    int   ph_lin;        /* phase stream: 0 = low-pass on the phasor (atan2 per sample), 1 = on the frequency itself:
                          * 30 % cheaper, as good on the radio recordings, but it loses the lock when the sync tip is
                          * inside the radio filter (simulated bars).  Default 0. */
    int   ph_imp;        /* phase stream: impulse filter limit in codes (256 = one turn), 0 = off */
    int   ph_wide;       /* phase stream (ph_lin) from the 20 MHz radio filter, video centred on 0: sync by frequency, no carrier gate */
    int   ph_hold;       /* phase stream (ph_lin): where the carrier is gone keep the last video value, 1 = on */
    int   color;         /* 1 = decode PAL colour (costs CPU) */
    float c_delay;       /* input samples: colour path against the luma path */
    float c_beta;        /* colour is kept only above c_beta * junk (control band) */
    float bump_lo, bump_hi; /* MHz: burst window frequency above the porch; < lo normal burst, > hi inverted burst */
    int   ch_async;      /* phase stream + colour: the colour front-end runs in another thread/process (fpv_chroma_poll),
                          * and the rows get their colour later (fpv_row_color).  The fpv_t must be in memory that both see. */
} fpv_cfg_t;

/* one decoded line */
typedef struct {
    float   pix[FPV_W];  /* MHz above the blank level */
    float   amp;         /* mean amplitude (power units) of the active part */
    float   gone;        /* part of the line with no carrier (0..1) */
    float   blank;       /* blank level used (MHz) */
    float   q;           /* quality 0..1 (state, amplitude) */
    int     frow;        /* field row (0 = V-sync row), -1 = not known yet */
    uint8_t good, vsync, state;
    uint8_t jump;        /* this line is not contiguous with the line before: 1 = new lock or a hole of unknown length
                          * (field row not known), 2 = a marked hole (fpv_skip: field row still valid) */
    /* colour (cfg.color): chroma of the active part in the frame of the receiver oscillator, not yet locked */
    uint8_t has_c;       /* 1 = cr/ci/cx/burst are valid */
    int8_t  bw;          /* burst use: +1 normal, -1 inverted (weak carrier on the porch), 0 do not use (set by the fit) */
    float   bump;        /* MHz: frequency in the burst window above the rest of the porch */
    float   br, bi;      /* burst phasor */
    float   cr[FPV_CW], ci[FPV_CW];   /* chroma, MHz */
    float   cx[FPV_CW];  /* power in the control band (5.4 MHz): noise and edges, no chroma there */
    uint8_t c_pend;      /* cfg.ch_async: the colour is not sampled yet, call fpv_row_color() */
    double  c_t0;        /* place of the line in the colour ring (input samples) */
    uint32_t c_epoch;    /* which run of the stream (fpv_reset counts them): the ring index starts again in each run */
    uint32_t line_no;    /* counts lines since reset */
    uint64_t t_end;      /* input sample index (15.36 MSPS) of the end of the line */
} fpv_row_t;

typedef void (*fpv_row_cb)(void *user, const fpv_row_t *row);

typedef struct {
    fpv_cfg_t cfg;
    fpv_row_cb cb; void *user;
    /* ---- front-end ---- */
    float e_i[2][FPV_NB + 2 * FPV_TMAX + 8], e_q[2][FPV_NB + 2 * FPV_TMAX + 8];
    float o_i[2][FPV_NB + 2 * FPV_TMAX + 8], o_q[2][FPV_NB + 2 * FPV_TMAX + 8];
    int   st_have;                     /* samples in the staging arrays */
    int   ph_mode;                     /* 1 = the input is the phase stream (fpv_feed_ph8) */
    int16_t pend[4]; int have_pend;
    float bl_hist[5]; int bl_n;          /* phase stream: blank level of the last good lines */
    double pz_m; uint64_t pz_end; uint32_t pz_used, pz_exp, rec_ns, rec_ev_off[2], rec_ev_m[2];   /* writer pauses said by the radio */
    uint8_t rec_hdr[64]; uint32_t rec_pos, rec_left, rec_bad, rec_skipped;   /* phase stream in records */
    uint32_t rec_tend, rec_t_ok, rec_newburst;    /* radio clock (CPU cycles, 40.625 per sample) at the end of the last record; a new command follows */
    uint32_t rec_pk_sum, rec_pk_n, rec_pk_clip;   /* level of the radio signal from the record headers (peak of |I|, |Q|; 2047 = full scale): the caller reads and clears */
    int8_t ph_x1, ph_x2;                 /* phase stream: the last two steps (impulse filter) */
    float dc_i[2], dc_q[2]; int dc_init;
    float nr[2][FPV_NB + 8], ni[2][FPV_NB + 8], ur[2][FPV_NB + 8], ui[2][FPV_NB + 8]; /* 3 history + block */
    float pr[FPV_NB + 2 * FPV_MMAX + 8], pi[FPV_NB + 2 * FPV_MMAX + 8];
    float pw[FPV_NB + 2 * FPV_MMAX + 8];   /* phase stream: part of "no carrier" steps, same index as pr */
    int   p_have;
    int   side;                        /* resolved side */
    float ac_r, ac_i;                  /* lag-1 autocorrelation of the raw input (carrier side) */
    int   state;                       /* FPV_ST_* of the last block */
    int   low_cnt;
    float nz1, nz2; int nz_init;
    float nz3, nz4;      /* state of the 2nd notch (sound subcarrier) */
    float fold_w;
    float blk_rms, blk_ratio;          /* last block */
    double sum_pw; uint32_t n_pw; double sum_up, sum_lo;
    uint32_t n_state[3];
    uint64_t in_count;                 /* input steps consumed */
    /* ---- line buffer ---- */
    float d[FPV_LBUF], a[FPV_LBUF];
    uint8_t st[FPV_LBUF];              /* front-end state per output sample */
    int   lb_have;                     /* valid samples in d/a */
    uint64_t lb_base;                  /* absolute output index of d[0] */
    /* ---- tracker ---- */
    int    is_pal, use_freq, locked;
    double L, pos;                     /* line period, absolute position of the next 0H (output samples) */
    float  aref, blank, sync_c;
    int    frow, nf, lines_since_vs, bad_lines;
    uint32_t line_no;
    int    row_state;
    float  pa_hist[5]; int pa_n;       /* carrier power on the back porch, last lines */
    int    run_n; float run_sg, run_sk, run_pk;   /* V-sync run */
    int    acquire_lines;
    double vs_pos, vc_pos; int vs_frow, vc_frow, vs_ok, vc_ok; uint32_t vs_rej;   /* phase stream: time of the last V-sync, and of a refused one */
    float  d_hold;
    int    hold, hold_i;               /* phase stream: one row waits for the next line */
    int    jump, good_run, run_pre;    /* phase stream: hole seen, good lines in a row, the same before the V-sync run */
    /* ---- colour front-end ---- */
    float  ch_hp[2][2], ch_prev[2][2];
    float  cq[4][FPV_NB / 2 + 16]; int cd_have;     /* full-rate frequency, 4 sample phases */
    float  s1[2][2][FPV_NB / 2 + 32], s1d[FPV_NB / 2 + 32]; int s1_have, s1_next;   /* [channel][re,im] at 3.84 MSPS */
    float  rot[2][2]; int ch_init;
    float  c_r[FPV_CRING], c_i[FPV_CRING], c_x[FPV_CRING], c_d[FPV_CRING];   /* chroma, junk power, mean frequency */
    uint64_t ch_count;                 /* ring samples written */
    uint64_t ch_base;                  /* ring index of the last restart of the colour front-end */
    uint32_t epoch, ch_epoch;          /* fpv_reset count: of the decoder, of the colour front-end */
    /* cfg.ch_async: blocks of full-rate frequency (and restarts) on their way to the colour front-end */
#define FPV_CQN 128
    float  cq_fe[FPV_CQN][FPV_NB], cq_fo[FPV_CQN][FPV_NB];
    int32_t cq_n[FPV_CQN]; uint64_t cq_arg[FPV_CQN];     /* n > 0: samples; -1: restart at ring index arg; -2: full reset */
    uint32_t cq_wr, cq_rd, cq_drop; int cq_need_reset;
    /* ---- colour lock memory (kept over fpv_reset) ---- */
    float  c_fd; int c_fd_n;           /* subcarrier offset of the camera crystal (Hz) and its confidence */
    float  c_amp;                      /* burst amplitude of normal lines (MHz) */
    /* ---- noise of the luma (cfg.post == 4) ---- */
    float  nz_r[FPV_LBUF];             /* the line buffer before the post filter (phase stream, ph_lin): the noise is
                                        * measured there, so the filter in use does not change the measure */
    float  nz_var;                     /* mean variance of the back porch after the colour burst (MHz^2), 0 = none yet */
    int    pf_sel;                     /* post filter in use: 0 = 3.0, 1 = 2.6, 2 = 1.5 MHz */
} fpv_t;

/* Picture tuning (v0.3).  One copy per process; set it before the processes start. */
typedef struct {
    int   cgate;         /* colour gate: 0 = hard cut above beta * junk (v0.2), 1 = soft m^2 / (m^2 + beta^2 junk) */
    float cbeta;         /* gate beta (v0.2: 1.6, soft: 1.0) */
    float ctc;           /* chroma average over fields: the least weight of the new field (1 = off); motion gets 1 */
    float cmot;          /* a colour change above cmot * junk is motion (the new field gets more weight) */
    int   cwide;         /* 1 = [1 2 3 2 1] chroma smoothing along the line on noisy rows */
    int   ygain;         /* 1 = less chroma in bright parts (two side bands in the radio filter: the halo) */
    int   ilace;         /* 1 = draw the two fields of a frame half a row apart (real interlace) */
    float nzhi, nzlo;    /* cfg.post == 4: porch noise (MHz^2, 2.6 MHz units) above nzhi = 1.5 MHz filter, below nzlo = 3.0 MHz */
} fpv_tune_t;
extern fpv_tune_t fpv_tune;

void fpv_cfg_default(fpv_cfg_t *c);
void fpv_init(fpv_t *s, const fpv_cfg_t *cfg, fpv_row_cb cb, void *user);
/* new capture that is not contiguous with the last one: drop filter and phase state.
 * The line period and the standard are kept. */
void fpv_reset(fpv_t *s);
/* iq: n steps, each step = 2 * lanes int16 (I, Q per lane). */
void fpv_feed(fpv_t *s, const int16_t *iq, uint32_t n);
/* Phase stream from the radio: 1 byte per sample at 15.36 MSPS = phase step, 256 codes = 2 pi, 1 antenna.
 * Do not mix with fpv_feed without fpv_init. */
void fpv_feed_ph8(fpv_t *s, const int8_t *ph, uint32_t n);
/* The source dropped n input samples at this point and knows it (a marked hole in the stream). */
void fpv_feed_f8rec(fpv_t *s, const uint8_t *p, uint32_t n);
void fpv_pause(fpv_t *s, uint32_t n, uint32_t win);
void fpv_skip(fpv_t *s, uint32_t n);
/* A new radio command follows (the stream stopped and starts again).  The records carry the clock of the radio, so the
 * time between the two commands is known to a few samples: the decoder keeps its line and field place (no new lock). */
void fpv_rec_gap(fpv_t *s);
/* end of a snapshot capture: decode the lines still in the buffer. */
void fpv_flush(fpv_t *s);
/* cfg.ch_async.  fpv_chroma_poll: run the colour front-end on the blocks that wait (call it in a loop from the
 * colour thread/process; returns the number of blocks done).  fpv_row_color: give a row its colour from the ring:
 * 1 = done, 0 = no colour for this row, -1 = the front-end is not there yet (try again soon). */
int  fpv_chroma_poll(fpv_t *s);
int  fpv_row_color(const fpv_t *s, fpv_row_t *row);

/* ---------------- field + canvas (snapshot and stream) ---------------- */
typedef struct {
    float    f[FPV_NFMAX * FPV_W];
    float    fu[FPV_NFMAX * FPV_CW], fv[FPV_NFMAX * FPV_CW], fx[FPV_NFMAX * FPV_CW];  /* U, V (white = 1), junk power */
    uint8_t  nc[FPV_NFMAX];            /* colour captures averaged in the row (0 = no colour) */
    uint32_t seqc[FPV_NFMAX];
    float    q[FPV_NFMAX];
    uint8_t  have[FPV_NFMAX];
    uint32_t seq[FPV_NFMAX];
    int      nf;
    uint32_t cap_seq;
    float    hi;
    float    last_corr; int last_off;
} fpv_field_t;

typedef struct {
    fpv_row_t rows[FPV_MAXROWS];
    int   n;
    int   vs_idx;        /* index of the V-sync row (can be < 0), -1000 = none */
    float vs_score;
    float rms; float ratio; int state; int is_pal; int use_freq; float L; float blank;
    int   n_good;
    /* colour lock of this capture */
    int   c_ok;          /* 1 = burst found */
    float c_rr, c_ri;    /* +U axis at row 0 (unit phasor, receiver oscillator frame) */
    float c_fd;          /* Hz */
    int   c_s;           /* +1: even rows carry +V */
    float c_amp, c_q;    /* burst amplitude (MHz), coherent part 0..1 */
    int   c_norm, c_inv; /* burst lines used: normal, inverted */
} fpv_cap_t;

#define FPV_SC_W     48              /* bursts kept for the stream colour lock */
#define FPV_SC_SPAN  64              /* lines: older bursts are not used */
/* stream -> field: see fpv_sfield_row */
typedef struct {
    fpv_field_t fld;
    fpv_row_t pend[FPV_NFMAX]; int np;   /* rows that wait for the V-sync */
    uint32_t fields;                     /* V-syncs seen */
    int rows_field, rows_last;           /* rows written since the last V-sync / in the field before it */
    uint32_t rows_lost;                  /* rows dropped: a hole came before the V-sync */
    /* causal colour lock */
    float c_br[FPV_SC_W], c_bi[FPV_SC_W]; int64_t c_bl[FPV_SC_W]; int c_n, c_head;   /* bursts in use, their line */
    float c_bump[9]; int c_nb;
    int64_t c_li; uint64_t c_t_prev; int c_have_prev, c_have_p;
    float c_fd; int c_fd_n;              /* crystal offset (Hz), confidence */
    float c_amp, c_q, c_rr, c_ri; int c_ok, c_s;
    float c_pu[FPV_CW], c_pv[FPV_CW];    /* U, V of the line before (PAL line average) */
    uint32_t c_rows;                     /* rows that got colour */
    float bump_lo, bump_hi;
} fpv_sfield_t;
void fpv_sfield_init(fpv_sfield_t *sf);
/* Give each row of the stream callback.  Returns 1 at a V-sync: the field is ready to show. */
int  fpv_sfield_row(fpv_sfield_t *sf, const fpv_row_t *row);

int  fpv_sfield_flush(fpv_sfield_t *sf);
void fpv_field_init(fpv_field_t *f);
/* Snapshot helper: reset, feed, flush, collect the rows of one capture. */
void fpv_decode_capture(fpv_t *s, const int16_t *iq, uint32_t n, fpv_cap_t *cap);
/* Put the rows of one capture in the field.  persist: 0 = new rows replace old rows,
 * 1 = equal quality rows are averaged.  Returns rows written. */
int  fpv_field_add(fpv_field_t *f, const fpv_cap_t *cap, float persist);
float fpv_field_white(const fpv_field_t *f);
void fpv_field_blit(const fpv_field_t *f, uint32_t *argb, int w, int h, int stride_px,
                    float lo, float hi, int box43);
int  fpv_field_gray(const fpv_field_t *f, uint8_t *dst, float lo, float hi);
/* same as fpv_field_blit with colour.  sat: 0 = gray, 1 = as sent, 1.5 = stronger. */
void fpv_field_blit_color(const fpv_field_t *f, uint32_t *argb, int w, int h, int stride_px,
                          float lo, float hi, int box43, float sat);
void fpv_field_blit_color_rows(const fpv_field_t *f, uint32_t *argb, int w, int h, int stride_px,
                               float lo, float hi, int box43, float sat, int y0, int y1);
int  fpv_field_ready_y(const fpv_field_t *f, int h, int last_row);
/* burst lock of the rows of one capture (fpv_decode_capture calls it). */
void fpv_color_fit(fpv_t *s, fpv_cap_t *cap);
/* U, V (white = 1) of row r of a locked capture: PAL line average with row r - 1.  Returns 0 if no colour. */
int  fpv_color_row(const fpv_cap_t *cap, int r, float *u, float *v);
#endif
