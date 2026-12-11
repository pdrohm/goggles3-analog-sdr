/* SPDX-License-Identifier: AGPL-3.0-or-later
 * paldec.h — weak-signal FM-CVBS (PAL/NTSC) snapshot decoder, C port of
 * tools/fable_decoder/paldec.py.  Freestanding C99: no libc, no libm.
 *
 * One capture (int16 [Ia,Qa,Ib,Qb] per step, 15.36 MSPS, time-contiguous):
 *   MRC of both lanes on the complex product, 3 MHz zero-phase LPF, atan2,
 *   2.066 MHz notch, H-sync from the amplitude dip (carrier leaves the passband
 *   at sync tip), V-sync from the "carrier gone" line, rows resampled to 768 px.
 * pd_field_* keeps a persistent field that successive captures fill.
 */
#ifndef PALDEC_H
#define PALDEC_H
#include <stdint.h>

#define PD_W        768
#define PD_MAXN     196608      /* complex steps per capture */
#define PD_MAXROWS  200
#define PD_MAXW0    984
#define PD_NFMAX    312

enum { PD_OK = 0, PD_SHORT = 1, PD_WEAK = 2, PD_NOCARRIER = 3 };

typedef struct {
    float min_rms;       /* fast skip: raw I/Q rms below this = no carrier (default 6) */
    float blank_max;     /* amp-sync mode: blank level above this (MHz) = no carrier (default -3) */
    float rho_max;       /* I/Q impropriety limit for the composite (default 0.08) */
    float blend;         /* weight of the new row over a row that already has data (default 0.5) */
    float good_amp;      /* a row is good if its amplitude >= good_amp * reference (default 0.4) */
    int   force_std;     /* 0 auto, 1 PAL, 2 NTSC */
} pd_cfg_t;

typedef struct {
    int   status;        /* PD_* */
    int   is_pal;
    int   mode_freq;     /* 0 = H-sync from amplitude, 1 = from frequency */
    float L, ph;         /* samples per line, phase */
    int   n_rows;
    float vs_score;      /* > 0.5 = V-sync row found */
    int   vs_row;
    float blank;         /* MHz */
    float amp;           /* median filtered amplitude */
    float rms;           /* raw I/Q rms (all lanes) */
    float rho;
    float hi;            /* 99.8 percentile of img */
    int   n_good;
    uint8_t good[PD_MAXROWS];
    float img[PD_MAXROWS * PD_W];   /* MHz above blank */
} pd_cap_t;

typedef struct {
    float    f[PD_NFMAX * PD_W];
    uint8_t  have[PD_NFMAX];
    uint32_t row_seq[PD_NFMAX];
    int      nf;         /* 312 PAL, 262 NTSC */
    int      is_pal;
    uint32_t seq;        /* captures that wrote rows */
    float    hi;         /* smoothed white level */
    float    last_corr;  /* correlation of the last capture placed without V-sync */
    int      last_off;
} pd_field_t;

void pd_cfg_default(pd_cfg_t *c);

/* Decode one capture.  iq: n steps of 4 int16.  Returns o->status. */
int pd_decode(const int16_t *iq, uint32_t n, const pd_cfg_t *cfg, pd_cap_t *o);

void pd_field_init(pd_field_t *f);
/* Put a decoded capture into the field.  Returns rows written (0 = rejected:
 * rho too high, or no V-sync and no good correlation with the field). */
int  pd_field_add(pd_field_t *f, const pd_cap_t *o, const pd_cfg_t *cfg);
/* 99.9 percentile of the filled rows (white level). */
float pd_field_white(const pd_field_t *f);
/* Draw the field into an ARGB canvas.  box43: 1 = 4:3 letterbox, 0 = stretch. */
void pd_field_blit(const pd_field_t *f, uint32_t *argb, int w, int h, int stride_px,
                   float lo, float hi, int box43);
/* 8-bit copy of the visible field rows (PD_W wide), returns number of rows. */
int  pd_field_gray(const pd_field_t *f, uint8_t *dst, float lo, float hi);

#endif
