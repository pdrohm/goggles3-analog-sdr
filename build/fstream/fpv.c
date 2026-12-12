/* SPDX-License-Identifier: AGPL-3.0-or-later
 * fpv.c — streaming FM-CVBS decoder (see fpv.h).  Freestanding C99, no libc, no libm.
 * Build with -O3 -ffast-math (the loops are written for auto-vectorization).
 */
#include "fpv.h"
#if defined(__aarch64__) && !defined(FPV_NO_NEON)
#include <arm_neon.h>
#define FPV_NEON 1
#endif
#ifdef FPV_TRACE
#include <stdio.h>
#endif

#ifdef FPV_FREESTANDING
/* the compiler makes memcpy calls for struct copies; the daemon has no libc */
__attribute__((weak)) void *memcpy(void *d, const void *s, __SIZE_TYPE__ n)
{
    unsigned char *a = d; const unsigned char *b = s;
    for (__SIZE_TYPE__ i = 0; i < n; i++) a[i] = b[i];
    return d;
}
#endif

#ifdef FPV_PROF
#include <time.h>
double fpv_prof[8];
static inline double prof_now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec * 1e9 + (double)t.tv_nsec; }
#define P0 double p__t = prof_now()
#define P1(i) { double p__n = prof_now(); fpv_prof[i] += p__n - p__t; p__t = p__n; }
#else
#define P0
#define P1(i)
#endif
#define K_MHZ      1.2223099f        /* 7.68 MHz / (2*pi) */
#define HALF_MHZ   3.84f
#define US         7.68f             /* output samples per microsecond */
#define L_PAL      491.52
#define L_NTSC     488.10667
#define SYNC_W     36                /* 4.7 us */
#define SYNC_R     12                /* search +- samples */
#define ACQ_LINES  16

/* half-band low-pass, odd taps h[1], h[3], ... (kaiser) */
static const float HB4[4] = { 0.305335868f, -0.072540002f, 0.020055824f, -0.002598613f };
static const float HB6[6] = { 0.311114362f, -0.086237624f, 0.035121692f, -0.013237673f, 0.003720102f, -0.000430307f };
static const float HB8[8] = { 0.314440966f, -0.094999961f, 0.046591482f, -0.024252350f, 0.011989686f, -0.005209006f,
                              0.001767811f, -0.000315606f };
/* post filters at 7.68 MSPS, centre tap first */
static const float PF30[5] = { 0.783260128f, 0.175176521f, -0.084509167f, 0.020145089f, -0.002442507f };
static const float PF26[5] = { 0.673533295f, 0.232664101f, -0.076676391f, 0.002221480f, 0.005024163f };
static const float PF15[9] = { 0.390637414f, 0.289217758f, 0.087366254f, -0.039059481f, -0.042147482f, -0.003399966f,
                               0.010047014f, 0.003875355f, -0.001218158f };
static const float PF05[17] = { 0.129661992f, 0.124961683f, 0.111623697f, 0.091769532f, 0.068420209f, 0.044862351f,
                                0.023997458f, 0.007830164f, -0.002792708f, -0.008152547f, -0.009377629f, -0.008011584f,
                                -0.005563028f, -0.003158209f, -0.001375124f, -0.000275458f, 0.000410195f };

static inline float f_abs(float x) { return __builtin_fabsf(x); }
static inline float f_sqrt(float x) { return __builtin_sqrtf(x); }

static inline float fpv_atan2(float y, float x)
{
    float ax = f_abs(x), ay = f_abs(y);
    float mx = ax > ay ? ax : ay, mn = ax > ay ? ay : ax;
    float t = mn / (mx + 1e-30f), s = t * t;
    float r = t * (0.99997726f + s * (-0.33262347f + s * (0.19354346f + s * (-0.11643287f +
              s * (0.05265332f + s * (-0.01172120f))))));
    r = ay > ax ? 1.57079633f - r : r;
    r = x < 0.0f ? 3.14159265f - r : r;
    return y < 0.0f ? -r : r;
}

static float fpv_select(float *v, int n, int k)
{
    int lo = 0, hi = n - 1;
    while (lo < hi) {
        float p = v[(lo + hi) >> 1];
        int i = lo, j = hi;
        while (i <= j) {
            while (v[i] < p) i++;
            while (v[j] > p) j--;
            if (i <= j) { float t = v[i]; v[i] = v[j]; v[j] = t; i++; j--; }
        }
        if (k <= j) hi = j; else if (k >= i) lo = i; else break;
    }
    return v[k];
}

void fpv_cfg_default(fpv_cfg_t *c)
{
    c->lanes = 2; c->force_std = 0; c->side = FPV_SIDE_AUTO; c->hilb_t = 4;
    c->fold = 1; c->fold_lo = 0.02f; c->fold_hi = 0.08f;
    c->low_rms = 12.0f; c->min_rms = 1.0f; c->post = 3; c->notch = 1;
    c->g1 = 0.125f; c->g2 = 0.002f; c->vs_thr = 0.50f; c->good_thr = 0.16f;
    c->ph_lin = 0; c->ph_imp = 0; c->ph_hold = 0; c->ph_wide = 0; c->ch_async = 0;
    c->color = 0; c->c_delay = 32.0f; c->c_beta = 1.6f; c->bump_lo = 0.25f; c->bump_hi = 0.6f;
}

/* ---- colour front-end in another thread/process (cfg.ch_async) ---- */
static void ch_reset_now(fpv_t *s, int full, uint64_t count2)
{
    uint64_t count = full ? 0u : count2;         /* full: count2 = the new epoch, the ring index starts at 0 */
    s->cd_have = 0; s->s1_have = 0; s->s1_next = 5; s->ch_init = 0;
    if (full) {
        for (int c = 0; c < 2; c++) { s->rot[c][0] = 1.0f; s->rot[c][1] = 0.0f; }
        for (int l = 0; l < 2; l++) { s->ch_prev[l][0] = 0; s->ch_prev[l][1] = 0; s->ch_hp[l][0] = 0; s->ch_hp[l][1] = 0; }
    }
    __atomic_store_n(&s->ch_base, count, __ATOMIC_SEQ_CST); __atomic_store_n(&s->ch_count, count, __ATOMIC_SEQ_CST);
    if (full) __atomic_store_n(&s->ch_epoch, (uint32_t)count2, __ATOMIC_SEQ_CST);
}
/* one message to the colour front-end.  Queue full for a long time = that thread is dead: drop, restart later. */
static void cq_push(fpv_t *s, const float *fe, const float *fo, int n, uint64_t arg)
{
    uint32_t wr = s->cq_wr;
    for (uint32_t spin = 0; wr - __atomic_load_n(&s->cq_rd, __ATOMIC_SEQ_CST) >= FPV_CQN; spin++) {
        if (spin > 4000000u) { s->cq_drop++; s->cq_need_reset = 1; return; }
#if defined(__aarch64__)
        __asm__ volatile("yield");
#endif
    }
    if (n > 0 && s->cq_need_reset) {
        s->cq_need_reset = 0;
        cq_push(s, 0, 0, -1, (s->in_count > 2u * (uint64_t)n ? s->in_count - 2u * (uint64_t)n : 0u) / 8u);     /* about the start of this block */
        if (s->cq_need_reset) return;
        wr = s->cq_wr;
    }
    uint32_t k = wr % FPV_CQN;
    if (n > FPV_NB) n = FPV_NB;
    for (int i = 0; i < n; i++) { s->cq_fe[k][i] = fe[i]; s->cq_fo[k][i] = fo[i]; }
    s->cq_n[k] = n; s->cq_arg[k] = arg;
    __atomic_store_n(&s->cq_wr, wr + 1u, __ATOMIC_SEQ_CST);
}
/* the colour front-end starts again at the input sample in_count (after a hole) */
static void ch_reset(fpv_t *s, int full)
{
    if (full) s->epoch++;
    uint64_t c = full ? (uint64_t)s->epoch : s->in_count / 8u;
    if (s->cfg.ch_async && s->cfg.color) cq_push(s, 0, 0, full ? -2 : -1, c);
    else ch_reset_now(s, full, c);
}

void fpv_reset(fpv_t *s)
{
    s->st_have = 0; s->have_pend = 0; s->dc_init = 0; s->p_have = 0; s->ph_x1 = s->ph_x2 = -32; s->bl_n = 0;
    for (int l = 0; l < 2; l++)
        for (int i = 0; i < 3; i++) { s->nr[l][i] = 0; s->ni[l][i] = 0; s->ur[l][i] = 0; s->ui[l][i] = 0; }
    s->lb_have = 0; s->lb_base = 0; s->locked = 0; s->frow = -1; s->lines_since_vs = 1000;
    s->bad_lines = 0; s->line_no = 0; s->in_count = 0; s->fold_w = 0.0f; s->state = FPV_ST_MID;
    s->sum_pw = 0; s->n_pw = 0; s->sum_up = 0; s->sum_lo = 0;
    s->n_state[0] = s->n_state[1] = s->n_state[2] = 0; s->row_state = -1; s->low_cnt = 0; s->nz_init = 0; s->pa_n = 0; s->run_n = 0; s->run_pk = 0;
    s->hold = 0; s->hold_i = 0; s->rec_ns = 0; s->d_hold = -4.9f;
    s->jump = 1; s->good_run = 0; s->run_pre = 0; s->vs_ok = 0; s->vc_ok = 0; s->vs_rej = 0;
    s->rec_pos = 0; s->rec_left = 0; s->rec_bad = 0; s->rec_skipped = 0; s->pz_m = 0.0; s->pz_end = 0; s->pz_used = 0; s->pz_exp = 0;
    ch_reset(s, 1);
}

void fpv_init(fpv_t *s, const fpv_cfg_t *cfg, fpv_row_cb cb, void *user)
{
    s->cq_wr = 0; s->cq_rd = 0; s->cq_drop = 0; s->cq_need_reset = 0; s->ch_base = 0; s->ch_count = 0; s->epoch = 0; s->ch_epoch = 0;
    s->cfg = *cfg; s->cb = cb; s->user = user;
    s->is_pal = cfg->force_std != 2; s->L = s->is_pal ? L_PAL : L_NTSC;
    s->side = cfg->side == FPV_SIDE_AUTO ? FPV_SIDE_NEG : cfg->side;
    s->ac_r = 0; s->ac_i = 0; s->use_freq = 0; s->aref = 0; s->blank = 0; s->nf = s->is_pal ? 312 : 262;
    s->sync_c = 0; s->c_fd = 0.0f; s->c_fd_n = 0; s->c_amp = 0.0f; s->ph_mode = 0;
    s->nz_var = 0.0f; s->pf_sel = 1;
    fpv_reset(s);
}

/* ====================================================================== */
/* back-end: H flywheel, rows                                             */

static float g_scr[1024];
#ifdef FPV_DEBUG
float fpv_dbg[8];
#endif
fpv_tune_t fpv_tune = { 1, 1.4f, 0.25f, 32.0f, 1, 1, 0, 0.035f, 0.0f };

/* profile fold of metric m over nl lines at period L; returns contrast, *xmin = dip start */
static float fold_dip(const float *m, int have, double L, int nl, float *xmin, float *med_out)
{
    static float prof[512], sm[512];
    int nc = (int)L;                          /* 491 or 488 bins (last partial bin dropped) */
    for (int c = 0; c < nc; c++) prof[c] = 0.0f;
    for (int r = 0; r < nl; r++) {
        int b = (int)(r * L);
        if (b + nc > have) { nl = r; break; }
        const float *p = m + b;
        for (int c = 0; c < nc; c++) prof[c] += p[c];
    }
    if (nl < 4) return 0.0f;
    float inv = 1.0f / (float)nl, sacc = 0.0f;
    for (int c = 0; c < nc; c++) prof[c] *= inv;
    for (int j = 0; j < SYNC_W; j++) sacc += prof[j];
    int amin = 0; float vmin = 1e30f;
    for (int c = 0; c < nc; c++) {
        sm[c] = sacc * (1.0f / SYNC_W);
        if (sm[c] < vmin) { vmin = sm[c]; amin = c; }
        sacc += prof[(c + SYNC_W) % nc] - prof[c];
        g_scr[c] = sm[c];
    }
    float med = fpv_select(g_scr, nc, nc / 2);
    float ym = sm[(amin + nc - 1) % nc], yp = sm[(amin + 1) % nc], den = ym - 2.0f * vmin + yp;
    float dx = den > 1e-12f ? 0.5f * (ym - yp) / den : 0.0f;
    *xmin = (float)amin + dx; *med_out = med;
    return med - vmin;
}

/* A real sync is at the same place in the first and in the second half of the lines.  Noise is not. */
static int acq_consistent(const float *m, int have, double L, float thr)
{
    int lines = (int)((double)have / L) - 1, nh = lines / 2;
    if (nh > ACQ_LINES / 2) nh = ACQ_LINES / 2;
    if (nh < 4) return 0;
    int off = (int)(nh * L);
    float x1 = 0, x2 = 0, m1 = 0, m2 = 0;
    float c1 = fold_dip(m, have, L, nh, &x1, &m1), c2 = fold_dip(m + off, have - off, L, nh, &x2, &m2);
    if (thr > 0.0f) { if (c1 < thr || c2 < thr) return 0; }
    else if (c1 < 0.2f * m1 || c2 < 0.2f * m2) return 0;
    float d = x1 - (x2 + (float)((double)off - nh * L));
    while (d > 0.5f * (float)L) d -= (float)L;
    while (d < -0.5f * (float)L) d += (float)L;
    return d > -4.0f && d < 4.0f;
}

static void acquire(fpv_t *s)
{
    int have = s->lb_have;
    float x = 0, med = 0, c = 0;
    int try_pal = s->cfg.force_std != 2, try_ntsc = s->cfg.force_std != 1;
    float xp = 0, mp = 0, cp = -1, xn = 0, mn = 0, cn = -1;
    if (try_pal)  { double L = s->is_pal ? s->L : L_PAL;  cp = fold_dip(s->a, have, L, ACQ_LINES, &xp, &mp); }
    if (try_ntsc) { double L = !s->is_pal ? s->L : L_NTSC; cn = fold_dip(s->a, have, L, ACQ_LINES, &xn, &mn); }
    int pal = try_pal && (!try_ntsc || cp / (mp + 1e-9f) >= cn / (mn + 1e-9f));
    if (pal != s->is_pal) { s->is_pal = pal; s->L = pal ? L_PAL : L_NTSC; s->nf = pal ? 312 : 262; }
    if (pal) { x = xp; med = mp; c = cp; } else { x = xn; med = mn; c = cn; }
    s->use_freq = 0;
    float aref = med;
    if (c / (med + 1e-9f) < 0.3f) {
        /* no amplitude dip: the sync tip is inside the filter.  Use the frequency minimum. */
        float cf = fold_dip(s->d, have, s->L, ACQ_LINES, &x, &med);
        if (cf < 0.5f || !acq_consistent(s->d, have, s->L, 0.35f)) { s->locked = 0; return; }
        s->use_freq = 1; s->sync_c = cf;
    } else {
        if (!acq_consistent(s->a, have, s->L, 0.0f)) { s->locked = 0; return; }
        s->sync_c = c / (med + 1e-9f);
    }
    (void)aref; s->pos = (double)s->lb_base + (double)x;
    s->locked = 1; s->bad_lines = 0; s->blank = 1e9f; s->jump = 1; s->good_run = 0; s->frow = -1; s->lines_since_vs = 1000; s->vs_ok = 0; s->vc_ok = 0;
}

static inline float cubic(const float *p, float f)
{
    float a = p[-1], b = p[0], c = p[1], d = p[2];
    return b + 0.5f * f * (c - a + f * (2.0f * a - 5.0f * b + 4.0f * c - d + f * (3.0f * (b - c) + d - a)));
}

static void lb_compact(fpv_t *s, int keep_from);
static float med5(const float *v, int n)
{
    float t[5]; for (int i = 0; i < n; i++) t[i] = v[i];
    for (int i = 1; i < n; i++) { float x = t[i]; int j = i - 1; while (j >= 0 && t[j] > x) { t[j + 1] = t[j]; j--; } t[j + 1] = x; }
    return t[n / 2];
}

/* Phase stream: the radio drops samples without a mark (holes).  After a hole the sync is at a new place in the
 * line.  When PH_BAD lines in a row had no sync where the flywheel expects it, look for it in the next 4 lines and jump.
 * Needs samples up to pos + 5 L.  Returns 1 if the position changed. */
/* Phase stream: the time between V-syncs is exact (holes are counted), so the field row comes from the clock.
 * Row of the line at `pos`, from the last V-sync. */
static int frow_clock(const fpv_t *s, double pos)
{
    double FL = s->is_pal ? 312.5 : 262.5, x = (pos - s->vs_pos) / s->L;
    x -= FL * __builtin_floor(x / FL);
    return s->vs_frow + (int)(x + 0.5);
}
static void frow_add(fpv_t *s, int k)       /* k lines went by with no decode; s->pos = the next line */
{
    if (s->frow < 0) return;
    if (s->ph_mode && s->vs_ok) { s->frow = frow_clock(s, s->pos) - 1; return; }
    s->frow += k; while (s->frow >= s->nf) s->frow -= s->nf;
}
static fpv_row_t g_rows[2];
#define PH_BAD     4                 /* lines with no sync before the search (a V-sync has syncs each half line) */
static int resync(fpv_t *s)
{
    int i0 = (int)(s->pos - (double)s->lb_base);
    if (i0 < 0 || i0 + (int)(5.0 * s->L) + SYNC_W > s->lb_have) return 0;
    float x = 0.0f, med = 0.0f;
    float c = fold_dip((s->use_freq ? s->d : s->a) + i0, s->lb_have - i0, s->L, 4, &x, &med);
#ifdef FPV_TRACE
    fprintf(stderr, "  fold c=%.2f med=%.2f x=%.1f\n", (double)c, (double)med, (double)x);
#endif
    if (s->use_freq ? c < 0.5f : c < 0.3f * med) return 0;
    if (x < (float)SYNC_R || x > (float)s->L - (float)SYNC_R) return 0;      /* the sync is where it must be */
    double newpos = (double)s->lb_base + (double)i0 + (double)x;
    if (s->pz_m > 0.0) {
        /* The radio said how many samples its writer did not write near here (fpv_pause).  The sync we found is
         * x + pz_m after the place where the flywheel expected a line: so many whole lines went by.  The field row
         * stays valid, and the time (lb_base, in_count) goes on by the pause. */
        int k = (int)(((double)x + s->pz_m) / s->L + 0.5);
        /* the pause is known to a few samples, so the place of the sync after it is known too.  A dip at another
         * place is a dark vertical edge of the picture (or the second part of the pause is not here yet): wait. */
        double r = (double)x + s->pz_m - (double)k * s->L;
        if ((r > (double)SYNC_R || r < -(double)SYNC_R) && s->bad_lines < PH_BAD) return 0;
#ifdef FPV_TRACE
        fprintf(stderr, "resync-marked line=%u x=%.1f pz=%.0f k=%d frow=%d bad=%d pos2=%.0f\n", s->line_no, (double)x, s->pz_m, k, s->frow, s->bad_lines, 2.0 * s->pos);
#endif
        uint64_t sh = (uint64_t)(s->pz_m + 0.5);
        if (s->hold) { g_rows[s->hold_i].good = 0; g_rows[s->hold_i].q = 0.0f; }
        s->line_no += (uint32_t)k; s->lines_since_vs += k;
        s->lb_base += sh; s->in_count += 2u * sh; s->pos = newpos + (double)sh;
        frow_add(s, k);
        ch_reset(s, 0);
        s->pz_m = 0.0; s->pz_used++;
        s->run_n = 0; s->bad_lines = 0; s->pa_n = 0; s->good_run = 0; s->jump = 2;
        return 1;
    }
    int fc = (s->ph_mode && s->rec_ns && s->vs_ok) ? frow_clock(s, newpos) : -1;
    if (fc >= 0 && (fc <= 12 || fc >= s->nf - 8)) {
        /* records: the holes are counted, so the clock is still right.  By the clock this is the V-sync, where the
         * pulses are half a line apart: the stream came back there and the line sync went to the wrong pulse.
         * (At another place of the field the cause is a hole that nobody counted: the clock is lost.) */
        s->pos = newpos; s->frow = fc - 1;
        s->run_n = 0; s->bad_lines = 0; s->pa_n = 0; s->good_run = 0; s->jump = 2;
        return 1;
    }
    s->pos = newpos;
    s->frow = -1; s->lines_since_vs = 1000; s->run_n = 0; s->bad_lines = 0; s->pa_n = 0; s->good_run = 0; s->jump = 1;
    s->vs_ok = 0; s->vc_ok = 0;
    return 1;
}

/* decode the line at s->pos.  Needs samples up to pos + L + SYNC_R + SYNC_W. */
/* colour of one line from the ring (see fpv.h) */
int fpv_row_color(const fpv_t *s, fpv_row_t *rowp)
{
#define row (*rowp)
    if (!row.c_pend) return row.has_c;
    double t0 = row.c_t0;
    double qa = (t0 + 5.6 * 15.36) * 0.125 - 2.0, qb = (t0 + 62.2 * 15.36) * 0.125 + 2.0;
    { uint32_t ep = __atomic_load_n(&s->ch_epoch, __ATOMIC_SEQ_CST);
      if (ep != row.c_epoch) {
          if ((int32_t)(row.c_epoch - ep) > 0) return -1;      /* the colour front-end did not see the reset yet */
          row.c_pend = 0; return 0;                             /* a row of the run before: its ring is gone */
      } }
    uint64_t cnt = __atomic_load_n(&s->ch_count, __ATOMIC_SEQ_CST);
    { uint64_t base = __atomic_load_n(&s->ch_base, __ATOMIC_SEQ_CST);
      if (qa < (double)base + 1.0) { row.c_pend = 0; return 0; } }          /* before the last restart: that part of the ring is old */
    if (!(qb < (double)cnt - 1.0)) return -1;
    row.c_pend = 0;
    if (!(qa >= 0.0 && cnt >= 4u && qa > (double)cnt - (double)FPV_CRING + 1.0)) return 0;
    /* Keep absolute qa for overwrite checks. Remove whole ring turns before the
     * int casts below (1.92 MSPS reaches INT_MAX after about 18 min 38 s).
     * qa is nonnegative and precedes every sampled point, even across wrap. */
    uint64_t origin = (uint64_t)qa & ~((uint64_t)FPV_CRING - 1u);
    t0 -= (double)origin * 8.0;
    {
        {
            const float *cr = s->c_r, *ci = s->c_i, *cx = s->c_x;
            int qc = (int)((t0 + 6.725 * 15.36) * 0.125 + 0.5);
            int m1 = (qc - 1) & (FPV_CRING - 1), m2 = qc & (FPV_CRING - 1), m3 = (qc + 1) & (FPV_CRING - 1);
            row.br = 0.25f * cr[m1] + 0.5f * cr[m2] + 0.25f * cr[m3];
            row.bi = 0.25f * ci[m1] + 0.5f * ci[m2] + 0.25f * ci[m3];
            /* mean frequency in the burst window against the porch after it (full-rate discriminator) */
            { int q2 = (int)((t0 + 8.8 * 15.36) * 0.125 + 0.5); const float *cdm = s->c_d;
              row.bump = (cdm[m1] + cdm[m2] + cdm[m3]) * (1.0f / 3.0f)
                       - 0.5f * (cdm[q2 & (FPV_CRING - 1)] + cdm[(q2 + 1) & (FPV_CRING - 1)]); }
            double q0 = (t0 + 10.2 * 15.36) * 0.125, qs = 52.0 * 15.36 * 0.125 / (double)(FPV_CW - 1);
            for (int i = 0; i < FPV_CW; i++) {
                double q = q0 + qs * (double)i; int qi = (int)q; float f = (float)(q - (double)qi);
                int a = qi & (FPV_CRING - 1), b = (qi + 1) & (FPV_CRING - 1);
                row.cr[i] = cr[a] + (cr[b] - cr[a]) * f; row.ci[i] = ci[a] + (ci[b] - ci[a]) * f;
                row.cx[i] = cx[a] + (cx[b] - cx[a]) * f;
            }
        }
    }
    if (s->cfg.ch_async) {
        /* the front-end went on while we read: was the start of the line written over? */
        uint64_t c2 = __atomic_load_n(&s->ch_count, __ATOMIC_SEQ_CST);
        if (!(qa > (double)c2 - (double)FPV_CRING + 1.0)) return 0;
    }
    row.has_c = 1;
    return 1;
#undef row
}
static void ch_back(fpv_t *s, const float *zer, const float *zei, int nb);
int fpv_chroma_poll(fpv_t *s)
{
    int n = 0;
    for (;;) {
        uint32_t rd = s->cq_rd;
        if (rd == __atomic_load_n(&s->cq_wr, __ATOMIC_SEQ_CST)) break;
        uint32_t k = rd % FPV_CQN; int nb = s->cq_n[k];
        if (nb > 0) ch_back(s, s->cq_fe[k], s->cq_fo[k], nb);
        else ch_reset_now(s, nb == -2, s->cq_arg[k]);
        __atomic_store_n(&s->cq_rd, rd + 1u, __ATOMIC_SEQ_CST); n++;
    }
    return n;
}

static float g_cw[64][4]; static int g_cw_init;
/* Phase stream: a row waits for the next one before it goes out (hold).  A pause of the radio is seen one line
 * late, and the line where it was is half shifted: resync() marks the row on hold as bad. */
static void hold_out(fpv_t *s)
{
    if (!s->hold) return;
    s->hold = 0;
    if (s->cb) s->cb(s->user, &g_rows[s->hold_i]);
}
static void do_line(fpv_t *s)
{
    fpv_row_t *rowp = &g_rows[s->ph_mode ? (s->hold_i ^= 1) : 0];
#define row (*rowp)
    const float *m = s->use_freq ? s->d : s->a;
    double rel = s->pos - (double)s->lb_base;
    int i0 = (int)rel;
    float paref = s->pa_n ? med5(s->pa_hist, s->pa_n) : 0.0f;
    float e = 0.0f; int sync_ok = 0;
    if (i0 - SYNC_R >= 0) {
        float sacc = 0.0f, best = 1e30f; int bx = 0;
        float sv[2 * SYNC_R + 1];
        for (int j = 0; j < SYNC_W; j++) sacc += m[i0 - SYNC_R + j];
        for (int x = -SYNC_R; x <= SYNC_R; x++) {
            sv[x + SYNC_R] = sacc;
            if (sacc < best) { best = sacc; bx = x; }
            sacc += m[i0 + x + SYNC_W] - m[i0 + x];
        }
        if (bx > -SYNC_R && bx < SYNC_R) {
            float ym = sv[bx + SYNC_R - 1], yp = sv[bx + SYNC_R + 1], den = ym - 2.0f * best + yp;
            float dx = den > 1e-12f ? 0.5f * (ym - yp) / den : 0.0f;
            float lvl = best * (1.0f / SYNC_W);
            if (s->use_freq) sync_ok = s->blank < 1e8f ? (s->blank - lvl > 0.8f) : 1;
            else             sync_ok = s->pa_n ? lvl < 0.5f * paref : 1;
            if (sync_ok) e = (float)(i0 + bx) + dx - (float)rel;
        }
    }
#ifdef FPV_TRACE
    if (s->pz_m > 0.0) fprintf(stderr, "   line=%u sync_ok=%d e=%.2f\n", s->line_no, sync_ok, (double)e);
#endif
    double pos = s->pos;
    if (sync_ok) {
        float gs = s->row_state == FPV_ST_LOW ? 0.25f : 1.0f;
        pos += (double)(gs * s->cfg.g1 * e);
        if (s->row_state != FPV_ST_LOW) s->L += (double)(s->cfg.g2 * e);
        double Ln = s->is_pal ? L_PAL : L_NTSC;
        if (s->L > Ln + 0.25) s->L = Ln + 0.25;
        if (s->L < Ln - 0.25) s->L = Ln - 0.25;
        s->bad_lines = 0;
    } else s->bad_lines++;
    rel = pos - (double)s->lb_base;
    int ib = (int)rel; float fb = (float)(rel - ib);
    int state = s->st[ib + (int)(0.5 * s->L)];
    int low = state == FPV_ST_LOW;
    if (low != (s->row_state == FPV_ST_LOW)) { s->pa_n = 0; paref = 0.0f; s->run_n = 0; }   /* big gain step */
    s->row_state = state;
    /* back porch 6.0 .. 9.5 us: blank level and carrier power at the blank level */
    float bl = 0.0f, pa = 0.0f;
    { int b0 = ib + (int)(6.0f * US), b1 = ib + (int)(9.5f * US);
      for (int k = b0; k < b1; k++) { bl += s->d[k]; pa += s->a[k]; }
      bl /= (float)(b1 - b0); pa /= (float)(b1 - b0); }
    if (s->pa_n == 0) paref = pa;
    if (s->cfg.post == 4 && s->ph_mode && s->cfg.ph_lin && sync_ok && state != FPV_ST_LOW) {
        /* noise of the luma: variance of the flat porch after the colour burst (8.0 .. 10.0 us), mean over ~64 lines.
         * It picks the post filter: 3.0 MHz clean, 2.6 MHz, 1.5 MHz noisy (with hysteresis). */
        int b0 = ib + (int)(8.2f * US), b1 = ib + (int)(9.6f * US); float m1 = 0.0f, m2 = 0.0f;
        for (int k = b0; k < b1; k++) { float x = s->nz_r[k]; m1 += x; m2 += x * x; }
        float nn = (float)(b1 - b0); m1 /= nn; float var = m2 / nn - m1 * m1;
        if (var < 0.0f) var = 0.0f;
        if (var > 4.0f) var = 4.0f;                          /* one bad line (edge, click) must not move the mean much */
        s->nz_var = s->nz_var > 0.0f ? s->nz_var + (1.0f / 64.0f) * (var - s->nz_var) : var;
        float v = s->nz_var;
        if (s->pf_sel == 1 && v > fpv_tune.nzhi) s->pf_sel = 2;
        else if (s->pf_sel == 2 && v < fpv_tune.nzhi * 0.6f) s->pf_sel = 1;
        else if (s->pf_sel == 1 && v < fpv_tune.nzlo) s->pf_sel = 0;
        else if (s->pf_sel == 0 && v > fpv_tune.nzlo * 1.6f) s->pf_sel = 1;
    }
    /* active part: mean power, part of the line with no carrier, peak */
    float ra = 0.0f, gone = 0.0f, mx = 0.0f;
    { int c0 = ib + (int)(0.12 * s->L), c1 = ib + (int)(0.95 * s->L), cnt = 0;
      if (!s->use_freq) {
          const float *a = s->a; float thr = (state == FPV_ST_HIGH ? 0.12f : 0.30f) * paref;
          for (int k = c0; k < c1; k++) { ra += a[k]; cnt += a[k] < thr; mx = a[k] > mx ? a[k] : mx; }
      } else {
          float thr = (s->blank > 1e8f ? bl : s->blank) - 0.9f;      /* first line after a lock: the level of its own porch */
          for (int k = c0; k < c1; k++) { ra += s->a[k]; cnt += s->d[k] < thr; }
          mx = 1e30f;
      }
      ra /= (float)(c1 - c0); gone = (float)cnt / (float)(c1 - c0); }
    if (low) gone = 0.0f;
    if (gone > 0.5f && mx < 0.5f * paref) {          /* gain went down: new reference, not a V-sync */
        s->pa_n = 0; s->run_n = 0; gone = 0.0f; paref = pa;
    }
    if (s->pa_n < 5) s->pa_hist[s->pa_n++] = pa;
    else { for (int i = 0; i < 4; i++) s->pa_hist[i] = s->pa_hist[i + 1]; s->pa_hist[4] = pa; }
    /* V-sync: run of lines with the carrier gone; row 0 = centre of the run */
    int vsync = 0;
    if (gone > 0.25f && s->run_n < 5) {
        if (s->run_n == 0) { s->run_sg = 0.0f; s->run_sk = 0.0f; s->run_pk = 0.0f; s->run_pre = s->good_run; }
        s->run_sg += gone; s->run_sk += gone * (float)s->run_n; if (gone > s->run_pk) s->run_pk = gone;
        s->run_n++;
    } else {
        if (s->run_n > 0 && s->run_n < 5 && s->run_pk > s->cfg.vs_thr && s->lines_since_vs > 20
            && (!s->ph_mode || s->run_pre >= 6)) {
            int c = (int)(s->run_sk / s->run_sg + 0.5f);          /* 0 .. run_n-1 */
            int nfr = s->run_n - c - 1, ok = 1;                  /* this line gets +1 below */
            if (s->ph_mode && s->vs_ok) {
                /* a V-sync comes a whole number of fields after the last one.  If not, it is a dark part of the
                 * picture; two in a row that agree with each other = the signal changed, take them. */
                double FL = s->is_pal ? 312.5 : 262.5;
                double x = (pos - s->vs_pos) / s->L - (double)(nfr + 1 - s->vs_frow), f = x - FL * __builtin_floor(x / FL + 0.5);
                if (f > 3.0 || f < -3.0) {
                    ok = 0;
                    if (s->vc_ok) {
                        x = (pos - s->vc_pos) / s->L - (double)(nfr + 1 - s->vc_frow); f = x - FL * __builtin_floor(x / FL + 0.5);
                        if (x > 100.0 && f < 3.0 && f > -3.0) ok = 1;
                    }
                    if (!ok) { s->vc_ok = 1; s->vc_pos = pos; s->vc_frow = nfr + 1; s->vs_rej++; }
                }
            }
            if (ok) {
                s->frow = nfr;
                int span = s->lines_since_vs - s->frow;
                if (span > 200 && span < 330 && !s->ph_mode) s->nf = span;        /* a stream with holes: keep the standard */
                s->lines_since_vs = s->frow; vsync = 1;
                s->vs_pos = pos; s->vs_frow = nfr + 1; s->vs_ok = 1; s->vc_ok = 0;
            }
        }
        s->run_n = 0;
    }
    int good = low ? 1 : (gone < 0.4f && s->run_n == 0);
    if (s->ph_mode) {
        /* no amplitude to trust: a line is good only with a sync and a steady carrier */
        if (s->bad_lines >= PH_BAD) good = 0;
        if (s->pz_m > 0.0 && !sync_ok) good = 0;      /* a pause of the radio is near: no sync = the line is after it, shifted */
        if (good) { if (s->good_run < 1000) s->good_run++; } else if (s->run_n == 0) s->good_run = 0;
        if (!sync_ok && gone > 0.8f && s->bad_lines < 1000) s->bad_lines += 2;         /* no signal: give up the lock sooner */
    }
    if (good) {
        if (s->blank > 1e8f) s->blank = bl;
        else { float db = bl - s->blank; if (db > -1.0f && db < 1.0f) s->blank += 0.25f * db; else s->blank += 0.03f * db; }
        if (s->ph_mode) {
            /* phase stream: the radio changes its gain 6 times per second, and the first line after a bad stretch can
             * give a wrong blank level.  5 good lines in a row that agree, far from the level in use: take them. */
            if (s->bl_n < 5) s->bl_hist[s->bl_n++] = bl;
            else { for (int i = 0; i < 4; i++) s->bl_hist[i] = s->bl_hist[i + 1]; s->bl_hist[4] = bl; }
            if (s->bl_n == 5) {
                float lo = s->bl_hist[0], hi = lo;
                for (int i = 1; i < 5; i++) { float v = s->bl_hist[i]; lo = v < lo ? v : lo; hi = v > hi ? v : hi; }
                float md = med5(s->bl_hist, 5), db = md - s->blank;
                if (hi - lo < 0.5f && (db > 0.6f || db < -0.6f)) s->blank = md;
            }
        }
    } else if (s->ph_mode) s->bl_n = 0;
    float blank = s->blank > 1e8f ? bl : s->blank;
    if (s->frow >= 0) { s->frow++; if (!vsync && s->frow >= s->nf + 3) s->frow = (s->ph_mode && s->vs_ok) ? frow_clock(s, pos) : 3; }
    s->lines_since_vs++;
    /* active picture: 10.2 us .. 62.2 us after 0H, cubic resample */
    {
        /* cubic weights by table: 64 steps of the fraction (error < 0.4 % of a sample), position in Q16 */
        if (!g_cw_init) {
            for (int q = 0; q < 64; q++) {
                float f = ((float)q + 0.5f) * (1.0f / 64.0f), f2 = f * f, f3 = f2 * f;
                g_cw[q][0] = 0.5f * (-f + 2.0f * f2 - f3); g_cw[q][1] = 0.5f * (2.0f - 5.0f * f2 + 3.0f * f3);
                g_cw[q][2] = 0.5f * (f + 4.0f * f2 - 3.0f * f3); g_cw[q][3] = 0.5f * (-f2 + f3);
            }
            g_cw_init = 1;
        }
        const float *restrict d = s->d + ib - 1; float *restrict px = row.pix;
        uint32_t xq = (uint32_t)((fb + 10.2f * US) * 65536.0f), sq = (uint32_t)(52.0f * US / (float)(FPV_W - 1) * 65536.0f + 0.5f);
#ifdef FPV_NEON
        /* 4 pixels at a time: 4 products of 4 taps, then the sums across (the A55 is slow with one pixel at a time) */
        { const float32x4_t vb = vdupq_n_f32(blank);
          for (int i = 0; i < FPV_W; i += 4, xq += 4u * sq) {
              uint32_t x0 = xq, x1 = xq + sq, x2 = xq + 2u * sq, x3 = xq + 3u * sq;
              float32x4_t a0 = vmulq_f32(vld1q_f32(d + (x0 >> 16)), vld1q_f32(g_cw[(x0 >> 10) & 63u]));
              float32x4_t a1 = vmulq_f32(vld1q_f32(d + (x1 >> 16)), vld1q_f32(g_cw[(x1 >> 10) & 63u]));
              float32x4_t a2 = vmulq_f32(vld1q_f32(d + (x2 >> 16)), vld1q_f32(g_cw[(x2 >> 10) & 63u]));
              float32x4_t a3 = vmulq_f32(vld1q_f32(d + (x3 >> 16)), vld1q_f32(g_cw[(x3 >> 10) & 63u]));
              vst1q_f32(px + i, vsubq_f32(vpaddq_f32(vpaddq_f32(a0, a1), vpaddq_f32(a2, a3)), vb));
          } }
#else
        for (int i = 0; i < FPV_W; i++, xq += sq) {
            const float *p = d + (xq >> 16), *w = g_cw[(xq >> 10) & 63u];
            px[i] = w[0] * p[0] + w[1] * p[1] + w[2] * p[2] + w[3] * p[3] - blank;
        }
#endif
    }
    row.has_c = 0; row.bw = 0; row.bump = 0.0f; row.br = 0.0f; row.bi = 0.0f; row.c_pend = 0; row.c_t0 = 0.0;
    if (s->cfg.color && s->is_pal) {
        /* colour ring sample q is at input sample 27 + 8 q */
        row.c_t0 = 2.0 * pos + (double)s->cfg.c_delay - 27.0; row.c_pend = 1; row.c_epoch = s->epoch;
        if (!s->cfg.ch_async && fpv_row_color(s, &row) < 0) row.c_pend = 0;      /* (async: the consumer of the row calls it) */
    }
    row.amp = ra; row.gone = gone; row.blank = blank; row.good = (uint8_t)good; row.vsync = (uint8_t)vsync; row.state = (uint8_t)state;
    row.q = !good ? 0.0f : (state == FPV_ST_MID ? 1.0f : (state == FPV_ST_HIGH ? 0.5f : 0.15f));
#ifdef FPV_DEBUG
    fpv_dbg[0] = (float)sync_ok; fpv_dbg[1] = (float)s->bad_lines; fpv_dbg[2] = gone; fpv_dbg[3] = paref; fpv_dbg[4] = e; fpv_dbg[5] = (float)s->run_n;
#endif
    row.frow = s->frow; row.line_no = s->line_no++; row.jump = (uint8_t)s->jump; s->jump = 0;
    row.t_end = 2u * (uint64_t)(pos + s->L);
    s->pos = pos + s->L;
    if (s->ph_mode) {
        P0; if (s->hold && s->cb) s->cb(s->user, &g_rows[s->hold_i ^ 1]);
        s->hold = 1; P1(5);
    } else { P0; if (s->cb) s->cb(s->user, &row); P1(5); }
#undef row
    if (s->bad_lines > 48) { s->locked = 0; lb_compact(s, (int)(s->pos - (double)s->lb_base)); }
}

/* is there a line sync at s->pos?  (the same test as in do_line) */
static int sync_peek(const fpv_t *s)
{
    const float *m = s->use_freq ? s->d : s->a;
    int i0 = (int)(s->pos - (double)s->lb_base);
    if (i0 - SYNC_R < 0 || (s->use_freq ? s->blank > 1e8f : s->pa_n == 0)) return 1;
    float sacc = 0.0f, best = 1e30f; int bx = 0;
    for (int j = 0; j < SYNC_W; j++) sacc += m[i0 - SYNC_R + j];
    for (int x = -SYNC_R; x <= SYNC_R; x++) { if (sacc < best) { best = sacc; bx = x; } sacc += m[i0 + x + SYNC_W] - m[i0 + x]; }
#ifdef FPV_TRACE
    if (s->pz_m > 0.0) fprintf(stderr, "   peek line=%u bx=%d lvl=%.2f blank=%.2f\n", s->line_no, bx, (double)(best / SYNC_W), (double)s->blank);
#endif
    if (bx <= -SYNC_R || bx >= SYNC_R) return 0;
    float lvl = best * (1.0f / SYNC_W);
    return s->use_freq ? s->blank - lvl > 0.8f : lvl < 0.5f * med5(s->pa_hist, s->pa_n);
}

static void lb_compact(fpv_t *s, int keep_from)
{
    if (keep_from <= 0) return;
    if (keep_from > s->lb_have) keep_from = s->lb_have;
    int n = s->lb_have - keep_from;
    for (int i = 0; i < n; i++) { s->d[i] = s->d[i + keep_from]; s->a[i] = s->a[i + keep_from]; s->st[i] = s->st[i + keep_from]; }
    if (s->cfg.post == 4) for (int i = 0; i < n; i++) s->nz_r[i] = s->nz_r[i + keep_from];
    s->lb_have = n; s->lb_base += (uint64_t)keep_from;
}

static void track(fpv_t *s, int flush)
{
    for (;;) {
        if (!s->locked) {
            int need = (int)(ACQ_LINES * s->L) + 64;
            if (s->lb_have < need && !(flush && s->lb_have > (int)(6 * s->L))) return;
            acquire(s);
            if (!s->locked) {
                if (flush) return;
                lb_compact(s, (int)(4 * s->L));      /* no sync found: slide and try again */
                continue;
            }
        }
        double rel = s->pos - (double)s->lb_base;
        if (rel < 0) { s->pos += s->L; continue; }
        int tail = flush ? 8 : SYNC_R + SYNC_W + 8;
        if (s->ph_mode && !flush && rel + s->L + tail <= (double)s->lb_have
            && (s->bad_lines >= PH_BAD || (s->pz_m > 0.0 && (s->bad_lines >= 1 || !sync_peek(s))))) {
            if (rel + 5.0 * s->L + SYNC_W + 2 > (double)s->lb_have) return;
            if (s->pz_m > 0.0 && s->bad_lines == 0 && s->hold) { g_rows[s->hold_i].good = 0; g_rows[s->hold_i].q = 0.0f; }   /* the pause was in that line */
#ifdef FPV_TRACE
            fprintf(stderr, "try-resync line=%u bad=%d pz=%.0f peek=%d\n", s->line_no, s->bad_lines, s->pz_m, sync_peek(s));
#endif
            if (resync(s)) continue;
        }
        if (rel + s->L + tail > (double)s->lb_have) return;
        if (flush && rel + s->L + SYNC_R + SYNC_W + 2 > (double)s->lb_have) {
            /* last line of a capture: no room to look for the next sync, that is fine */
        }
        do_line(s);
    }
}

/* ====================================================================== */
/* front-end                                                              */
#define K_MHZ1     2.4446198f        /* 15.36 MHz / (2*pi) */
#define PH_GATE0   0.8f              /* MHz: carrier nearer to 0 than this = not video */
#define PH_MHZ     0.06f             /* 15.36 MHz / 256 */
#define PH_GATE1   1.6f              /* MHz: carrier further than this = video */

static void lb_append(fpv_t *s, const float *yr, const float *yi, int n, int state, const float *ph, const float *raw)
{
    if (s->lb_have + n > FPV_LBUF) {
        int keep = s->locked ? (int)(s->pos - (double)s->lb_base) - (SYNC_R + 8) : s->lb_have - (int)((ACQ_LINES + 2) * s->L);
        if (keep < n) keep = n;                   /* must make room */
        lb_compact(s, keep);
    }
    float *d = s->d + s->lb_have, *a = s->a + s->lb_have;
    if (raw) { float *r = s->nz_r + s->lb_have; for (int k = 0; k < n; k++) r[k] = raw[k]; }
    float off = s->side == FPV_SIDE_NEG ? -HALF_MHZ : (s->side == FPV_SIDE_POS ? HALF_MHZ : 0.0f);
    if (!ph) for (int k = 0; k < n; k++) {
        d[k] = fpv_atan2(yi[k], yr[k]) * K_MHZ + off;
        a[k] = f_sqrt(yr[k] * yr[k] + yi[k] * yi[k]);
    } else {
        /* phase stream: there is no amplitude.  The phasor length says how steady the frequency is.  Where the
         * carrier is gone (sync tip outside the radio filter, or no signal) the radio sees 1 or 2 counts of
         * noise and the DC spur: the steps are 0 or a quarter turn, and ph[] (the part of such steps) is near 1.
         * There the "amplitude" goes to 0.  So the sync is a dip, as with real amplitude. */
        float sg = s->side == FPV_SIDE_POS ? -K_MHZ1 : K_MHZ1;
        float white = s->blank < 1e8f ? s->blank + 2.4f : -2.5f; int fold = s->cfg.fold != 0;
        if (s->cfg.ph_lin) {
            /* the low-pass was made on the frequency itself: no phasor, no atan2 (cheap) */
            float sl = s->side == FPV_SIDE_POS ? -1.0f : 1.0f;
            const int hold = s->cfg.ph_hold != 0; const float ca = hold ? 0.0f : 1.0f;     /* hold: the wrong half is noise, not video */
            int k = 0;
            if (s->cfg.ph_wide) {
                /* wide radio filter (20 MHz), video centred on 0: the carrier is always there, the sync tip too.
                 * No "amplitude": the tracker finds the sync as the lowest frequency (use_freq). */
                for (; k < n; k++) { d[k] = yr[k] * sl; a[k] = 1.0f; }
            }
#ifdef FPV_NEON
            { const float32x4_t vsl = vdupq_n_f32(sl), v0 = vdupq_n_f32(PH_GATE0), vk = vdupq_n_f32(1.0f / (PH_GATE1 - PH_GATE0)),
                  v1 = vdupq_n_f32(PH_GATE1), vw = vdupq_n_f32(white), vca = vdupq_n_f32(ca), one = vdupq_n_f32(1.0f), zero = vdupq_n_f32(0.0f);
              const uint32x4_t vfold = vdupq_n_u32(fold ? 0xffffffffu : 0u);
              for (; k + 4 <= n; k += 4) {
                  float32x4_t f = vmulq_f32(vld1q_f32(yr + k), vsl);
                  float32x4_t g = vminq_f32(vmaxq_f32(vmulq_f32(vsubq_f32(vabsq_f32(f), v0), vk), zero), one);
                  uint32x4_t clip = vandq_u32(vcgtq_f32(f, v1), vfold);
                  vst1q_f32(d + k, vbslq_f32(clip, vw, f));
                  vst1q_f32(a + k, vmulq_f32(vsubq_f32(one, vld1q_f32(ph + k)), vbslq_f32(clip, vca, g)));
              } }
#endif
            for (; k < n; k++) {
                float f = yr[k] * sl, g = (f_abs(f) - PH_GATE0) * (1.0f / (PH_GATE1 - PH_GATE0));
                g = g < 0.0f ? 0.0f : (g > 1.0f ? 1.0f : g);
                int clip = f > PH_GATE1 && fold;
                d[k] = clip ? white : f;
                a[k] = (1.0f - ph[k]) * (clip ? ca : g);
            }
            if (hold && !s->cfg.ph_wide) {
                /* carrier gone for a moment (a fade): the radio gives steps of 0 = "more than white", a white dash
                 * in the picture.  Keep the last value with a carrier.  The sync is found on a[], not on d[]. */
                float h = s->d_hold; k = 0;
#ifdef FPV_NEON
                { const float32x4_t thr = vdupq_n_f32(0.6f);
                  for (; k + 4 <= n; k += 4) {
                      if (vmaxvq_u32(vcltq_f32(vld1q_f32(a + k), thr)) == 0u) { h = d[k + 3]; continue; }     /* the usual case */
                      for (int j = k; j < k + 4; j++) { if (a[j] < 0.6f) d[j] = h; else h = d[j]; }
                  } }
#endif
                for (; k < n; k++) { if (a[k] < 0.6f) d[k] = h; else h = d[k]; }
                s->d_hold = h;
            }
        } else
        for (int k = 0; k < n; k++) {
            float f = fpv_atan2(yi[k], yr[k]) * sg, g = (f_abs(f) - PH_GATE0) * (1.0f / (PH_GATE1 - PH_GATE0));
            g = g < 0.0f ? 0.0f : (g > 1.0f ? 1.0f : g);
            /* carrier in the wrong half: the radio clipped (high gain, bright picture).  The value is lost: white. */
            int clip = f > PH_GATE1 && fold;
            d[k] = clip ? white : f;
            a[k] = (1.0f - ph[k]) * (clip ? 1.0f : g * (yr[k] * yr[k] + yi[k] * yi[k]));
        }
    }
    if (s->cfg.notch & 1) {
        /* iirnotch(2.066 MHz, Q = 12) at 7.68 MSPS: a fixed tone in the video of this VTX */
        static const float NC[5] = { 0.934105026f, 0.222619915f, 0.934105026f, 0.222619915f, 0.868210053f };
        float s1 = s->nz1, s2 = s->nz2;
        if (!(s->nz_init & 1)) { float c = d[0]; s2 = (NC[2] - NC[4]) * c; s1 = (NC[1] - NC[3]) * c + s2; s->nz_init |= 1; }
        for (int k = 0; k < n; k++) {
            float x = d[k], y = NC[0] * x + s1;
            s1 = NC[1] * x - NC[3] * y + s2; s2 = NC[2] * x - NC[4] * y; d[k] = y;
        }
        s->nz1 = s1; s->nz2 = s2;
    }
    if (s->cfg.notch & 2) {
        /* The VTX sends sound on a 6.5 MHz subcarrier.  With the video in the middle of the radio filter it is strong
         * (21 dB over the floor) and the half-band folds it to 7.68 - 6.501 = 1.179 MHz: a checker pattern in the picture.
         * iirnotch(1.179 MHz, Q = 6) at 7.68 MSPS. */
        static const float NA[5] = { 0.925451070f, -1.054593458f, 0.925451070f, -1.054593458f, 0.850902140f };
        float s1 = s->nz3, s2 = s->nz4;
        if (!(s->nz_init & 2)) { float c = d[0]; s2 = (NA[2] - NA[4]) * c; s1 = (NA[1] - NA[3]) * c + s2; s->nz_init |= 2; }
        for (int k = 0; k < n; k++) {
            float x = d[k], y = NA[0] * x + s1;
            s1 = NA[1] * x - NA[3] * y + s2; s2 = NA[2] * x - NA[4] * y; d[k] = y;
        }
        s->nz3 = s1; s->nz4 = s2;
    }
    uint8_t *st = s->st + s->lb_have;
    for (int k = 0; k < n; k++) st[k] = (uint8_t)state;
    s->lb_have += n;
}

/* ---------------- colour front-end ----------------
 * Full-rate discriminator (the chroma sideband is in the other half of the band, the luma path does not see it),
 * then band-pass at the subcarrier, down to 1.92 MSPS.  A second band at 5.4 MHz measures noise and edges. */
#define CH_HPK   0.0122f              /* one-pole high-pass 30 kHz: the slow DC spur of the radio beats with the carrier.
                                       * Wider is cleaner but kills the chroma of pixels whose carrier is 4.43 MHz below zero */
#define CH_GAIN  (1.16f * 0.15f / 0.7f) /* burst 0.15 V, white 0.7 V; 1.16: the 3-sample burst window reads high */
static const float G43R[15] = { -0.003623920f, 0.000659861f, 0.005055462f, 0.007037783f, 0.040142055f, -0.116415919f, -0.047588393f, 0.225068876f, -0.047588393f, -0.116415919f, 0.040142055f, 0.007037783f, 0.005055462f, 0.000659861f, -0.003623920f };
static const float G43I[15] = { 0.000470059f, -0.005771492f, 0.001883656f, -0.010298367f, 0.044993045f, 0.061446366f, -0.192109714f, 0.000000000f, 0.192109714f, -0.061446366f, -0.044993045f, 0.010298367f, -0.001883656f, 0.005771492f, -0.000470059f };
static const float G54R[15] = { 0.003544765f, -0.004490488f, -0.000264719f, -0.010371288f, 0.056772521f, -0.038212229f, -0.117898505f, 0.225068876f, -0.117898505f, -0.038212229f, 0.056772521f, -0.010371288f, -0.000264719f, -0.004490488f, 0.003544765f };
static const float G54I[15] = { 0.000887917f, 0.003685248f, -0.005388486f, -0.006929873f, -0.020313533f, 0.125968836f, -0.158967732f, 0.000000000f, 0.158967732f, -0.125968836f, 0.020313533f, 0.006929873f, 0.005388486f, -0.003685248f, -0.000887917f };
static const float CH2[6] = { 0.439714955f, 0.283723963f, 0.037984221f, -0.035962846f, -0.008747499f, 0.003144684f };
static const float ROTC[2] = { 0.564221411484f, -0.831469612303f }, ROTS[2] = { 0.825623521239f, 0.555570233020f };

#define CH_HPD   0.821683090f             /* (1-k)^16 */
static const float CH_WE[8] = { 0.010148343f, 0.010400569f, 0.010659064f, 0.010923983f, 0.011195487f, 0.011473738f, 0.011758905f, 0.012051160f };
static const float CH_WO[8] = { 0.010273682f, 0.010529023f, 0.010790711f, 0.011058902f, 0.011333759f, 0.011615447f, 0.011904136f, 0.012200000f };

/* One-pole high-pass of one component (even and odd samples in their own arrays), in blocks of 16 samples:
 * the low-pass state at the block end is exact (weighted sum), inside the block it is a straight line.
 * No sample-to-sample dependency, so it runs in SIMD.  Returns the new state. */
static float ch_hp(const float *restrict e, const float *restrict o, float *restrict ze, float *restrict zo, float h, int nb)
{
    static const float RE[8] = { 0, 2, 4, 6, 8, 10, 12, 14 }, RO[8] = { 1, 3, 5, 7, 9, 11, 13, 15 };
    int j = 0;
    for (; j + 8 <= nb; j += 8) {
        float acc = 0.0f;
        for (int t = 0; t < 8; t++) acc += CH_WE[t] * e[j + t] + CH_WO[t] * o[j + t];
        float h1 = CH_HPD * h + acc, sl = (h1 - h) * (1.0f / 16.0f);
        for (int t = 0; t < 8; t++) { ze[j + t] = e[j + t] - (h + sl * RE[t]); zo[j + t] = o[j + t] - (h + sl * RO[t]); }
        h = h1;
    }
    for (; j < nb; j++) {
        float a = e[j] - h; h += CH_HPK * a; ze[j] = a;
        a = o[j] - h; h += CH_HPK * a; zo[j] = a;
    }
    return h;
}

/* p = a conj(b), written or added */
static void ch_prod(const float *restrict ar, const float *restrict ai, const float *restrict br, const float *restrict bi,
                    float *restrict pr, float *restrict pi, int n, int add)
{
    if (!add) for (int k = 0; k < n; k++) { pr[k] = ar[k] * br[k] + ai[k] * bi[k]; pi[k] = ai[k] * br[k] - ar[k] * bi[k]; }
    else      for (int k = 0; k < n; k++) { pr[k] += ar[k] * br[k] + ai[k] * bi[k]; pi[k] += ai[k] * br[k] - ar[k] * bi[k]; }
}
static const float ROT4C[2] = { -0.736014016399f, -0.707106781187f }, ROT4S[2] = { -0.676966297289f, -0.707106781187f };   /* 4 steps of the rotator */

/* stage 1 on the 4 sample phases (x[p][i] is input sample 4 i + p): two complex band-pass filters, one output
 * for each 4 input samples; window = samples 4 m .. 4 m + 14.  Taps folded: real part even, imaginary part odd. */
static void ch_bp(const float *restrict q0, const float *restrict q1, const float *restrict q2, const float *restrict q3,
                  float *restrict o0, float *restrict o1, float *restrict o2, float *restrict o3, float *restrict od, int cnt)
{
    for (int m = 0; m < cnt; m++) {
        float x0 = q0[m], x1 = q1[m], x2 = q2[m], x3 = q3[m], x4 = q0[m + 1], x5 = q1[m + 1], x6 = q2[m + 1], x7 = q3[m + 1];
        float x8 = q0[m + 2], x9 = q1[m + 2], x10 = q2[m + 2], x11 = q3[m + 2], x12 = q0[m + 3], x13 = q1[m + 3], x14 = q2[m + 3];
        float s0 = x14 + x0, s1 = x13 + x1, s2 = x12 + x2, s3 = x11 + x3, s4 = x10 + x4, s5 = x9 + x5, s6 = x8 + x6;
        float d0 = x14 - x0, d1 = x13 - x1, d2 = x12 - x2, d3 = x11 - x3, d4 = x10 - x4, d5 = x9 - x5, d6 = x8 - x6;
        o0[m] = G43R[7] * x7 + G43R[0] * s0 + G43R[1] * s1 + G43R[2] * s2 + G43R[3] * s3 + G43R[4] * s4 + G43R[5] * s5 + G43R[6] * s6;
        o2[m] = G54R[7] * x7 + G54R[0] * s0 + G54R[1] * s1 + G54R[2] * s2 + G54R[3] * s3 + G54R[4] * s4 + G54R[5] * s5 + G54R[6] * s6;
        o1[m] = G43I[0] * d0 + G43I[1] * d1 + G43I[2] * d2 + G43I[3] * d3 + G43I[4] * d4 + G43I[5] * d5 + G43I[6] * d6;
        o3[m] = G54I[0] * d0 + G54I[1] * d1 + G54I[2] * d2 + G54I[3] * d3 + G54I[4] * d4 + G54I[5] * d5 + G54I[6] * d6;
        od[m] = 0.125f * (x3 + x4 + x5 + x6 + x7 + x8 + x9 + x10);
    }
}
/* to baseband: x[m] *= rot * w^m, 4 phasors side by side so the recurrence is 4 times shorter.  Returns the new rot. */
static void ch_rot(float *restrict xr, float *restrict xi, float *rot, float wc, float ws, float w4c, float w4s, int cnt)
{
    float vr[5], vi[5];
    vr[0] = rot[0]; vi[0] = rot[1];
    for (int k = 1; k < 5; k++) { vr[k] = vr[k - 1] * wc + vi[k - 1] * ws; vi[k] = vi[k - 1] * wc - vr[k - 1] * ws; }
    int m = 0;
    for (; m + 4 <= cnt; m += 4) {
        for (int k = 0; k < 4; k++) {
            float a = xr[m + k], b = xi[m + k];
            xr[m + k] = a * vr[k] - b * vi[k]; xi[m + k] = a * vi[k] + b * vr[k];
        }
        for (int k = 0; k < 4; k++) { float t = vr[k] * w4c + vi[k] * w4s; vi[k] = vi[k] * w4c - vr[k] * w4s; vr[k] = t; }
    }
    int r = cnt - m;
    for (int k = 0; k < r; k++) { float a = xr[m + k], b = xi[m + k]; xr[m + k] = a * vr[k] - b * vi[k]; xi[m + k] = a * vi[k] + b * vr[k]; }
    float g = 1.5f - 0.5f * (vr[r] * vr[r] + vi[r] * vi[r]);
    rot[0] = vr[r] * g; rot[1] = vi[r] * g;
}
/* stage 2: 11-tap low-pass, one output for each 2 inputs; x points at the first tap of output 0 */
static void ch_lp(const float *restrict x, float *restrict y, int cnt)
{
    for (int i = 0; i < cnt; i++) {
        const float *p = x + 2 * i;
        y[i] = CH2[0] * p[5] + CH2[1] * (p[4] + p[6]) + CH2[2] * (p[3] + p[7]) + CH2[3] * (p[2] + p[8])
             + CH2[4] * (p[1] + p[9]) + CH2[5] * (p[0] + p[10]);
    }
}
static void ch_disc(const float *restrict pr, const float *restrict pi, float *restrict d, int n)
{
    for (int k = 0; k < n; k++) d[k] = fpv_atan2(pi[k], pr[k]) * K_MHZ1;
}

static void ch_back(fpv_t *s, const float *zer, const float *zei, int nb);
static void ch_run(fpv_t *s, int nb)
{
    int lanes = s->cfg.lanes, T = s->cfg.hilb_t;
    /* even and odd input samples stay in their own arrays up to the discriminator: no shuffles.
     * zo has one sample of history at index 0.  product: even = e[j] conj(o[j-1]), odd = o[j] conj(e[j]) */
    float per[FPV_NB], pei[FPV_NB], por[FPV_NB], poi[FPV_NB];
    float zer[FPV_NB], zei[FPV_NB], zor[FPV_NB + 1], zoi[FPV_NB + 1];
    for (int l = 0; l < lanes; l++) {
        const float *ei = s->e_i[l] + T, *eq = s->e_q[l] + T, *oi = s->o_i[l] + T, *oq = s->o_q[l] + T;
        float hr = s->ch_hp[l][0], hq = s->ch_hp[l][1];
        if (!s->ch_init) { hr = ei[0]; hq = eq[0]; }
        zor[0] = s->ch_prev[l][0]; zoi[0] = s->ch_prev[l][1];
        hr = ch_hp(ei, oi, zer, zor + 1, hr, nb);
        hq = ch_hp(eq, oq, zei, zoi + 1, hq, nb);
        s->ch_hp[l][0] = hr; s->ch_hp[l][1] = hq; s->ch_prev[l][0] = zor[nb]; s->ch_prev[l][1] = zoi[nb];
        ch_prod(zer, zei, zor, zoi, per, pei, nb, l);
        ch_prod(zor + 1, zoi + 1, zer, zei, por, poi, nb, l);
    }
    s->ch_init = 1;
    ch_disc(per, pei, zer, nb); ch_disc(por, poi, zei, nb);      /* zer, zei: frequency of the even and odd samples */
    ch_back(s, zer, zei, nb);
}

/* zer, zei: frequency (MHz) of the even and odd input samples of this block */
static void ch_back(fpv_t *s, const float *zer, const float *zei, int nb)
{
    int n = 2 * nb;
    {
        float *q0 = s->cq[0], *q1 = s->cq[1], *q2 = s->cq[2], *q3 = s->cq[3];
        int g = s->cd_have;
        if (!(g & 3) && !(nb & 1)) {
            int b = g >> 2, h = nb >> 1;
            for (int i = 0; i < h; i++) { q0[b + i] = zer[2 * i]; q1[b + i] = zei[2 * i]; q2[b + i] = zer[2 * i + 1]; q3[b + i] = zei[2 * i + 1]; }
        } else for (int k = 0; k < nb; k++) {
            int ga = g + 2 * k, gb = ga + 1;
            s->cq[ga & 3][ga >> 2] = zer[k]; s->cq[gb & 3][gb >> 2] = zei[k];
        }
        s->cd_have = g + n;
        /* stage 1: band-pass at the subcarrier and at the control band, every 4th sample, then to baseband */
        int cnt = s->cd_have >= 15 ? (s->cd_have - 15) / 4 + 1 : 0, h0 = s->s1_have;
        if (cnt > 0) {
            ch_bp(q0, q1, q2, q3, s->s1[0][0] + h0, s->s1[0][1] + h0, s->s1[1][0] + h0, s->s1[1][1] + h0, s->s1d + h0, cnt);
            ch_rot(s->s1[0][0] + h0, s->s1[0][1] + h0, s->rot[0], ROTC[0], ROTS[0], ROT4C[0], ROT4S[0], cnt);
            ch_rot(s->s1[1][0] + h0, s->s1[1][1] + h0, s->rot[1], ROTC[1], ROTS[1], ROT4C[1], ROT4S[1], cnt);
            s->s1_have += cnt;
            int left = s->cd_have - 4 * cnt, e = (left + 3) >> 2;
            for (int p = 0; p < 4; p++) for (int i = 0; i < e; i++) s->cq[p][i] = s->cq[p][i + cnt];
            s->cd_have = left;
        }
    }
    /* stage 2: low-pass, every 2nd sample -> ring */
    {
        int c = s->s1_next, cnt = s->s1_have > c + 5 ? (s->s1_have - c - 6) / 2 + 1 : 0;
        float y0[FPV_NB / 4 + 16], y1[FPV_NB / 4 + 16], y2[FPV_NB / 4 + 16], y3[FPV_NB / 4 + 16], yd[FPV_NB / 4 + 16];
        if (cnt > 0) {
            ch_lp(s->s1[0][0] + c - 5, y0, cnt); ch_lp(s->s1[0][1] + c - 5, y1, cnt);
            ch_lp(s->s1[1][0] + c - 5, y2, cnt); ch_lp(s->s1[1][1] + c - 5, y3, cnt);
            const float *sd = s->s1d + c - 1;
            for (int i = 0; i < cnt; i++) {
                y2[i] = y2[i] * y2[i] + y3[i] * y3[i];
                yd[i] = 0.25f * (sd[2 * i] + sd[2 * i + 2]) + 0.5f * sd[2 * i + 1];
            }
            for (int i = 0; i < cnt; i++) {
                int w = (int)((s->ch_count + (uint64_t)i) & (FPV_CRING - 1));
                s->c_r[w] = y0[i]; s->c_i[w] = y1[i]; s->c_x[w] = y2[i]; s->c_d[w] = yd[i];
            }
            __atomic_store_n(&s->ch_count, s->ch_count + (uint64_t)cnt, __ATOMIC_SEQ_CST); s->s1_next += 2 * cnt;
        }
    }
    { int sh = s->s1_next - 5; if (sh > 0) { int m = s->s1_have - sh;
        for (int ch = 0; ch < 2; ch++) for (int p = 0; p < 2; p++) { float *x = s->s1[ch][p]; for (int i = 0; i < m; i++) x[i] = x[i + sh]; }
        for (int i = 0; i < m; i++) s->s1d[i] = s->s1d[i + sh];
        s->s1_have = m; s->s1_next = 5; } }
}

/* ---------------- phase-stream front-end ----------------
 * Input: 1 byte per sample at 15.36 MSPS, the phase step from the sample before, 256 codes = 2 pi (the radio made
 * the FM discriminator).  Staging: e_i/e_q/o_i/o_q[0] = unit phasor of the even/odd steps, e_i/o_i[1] = the same
 * steps in MHz for the colour path.  Luma: half-band low-pass of the phasors, every 2nd sample (7.68 MSPS). */
static void fe_run(fpv_t *s);
static float g_phc[256], g_phs[256]; static int g_ph_init;
static void ph_tables(void)
{
    /* cos, sin of k * 2 pi / 256 by rotation (no libm) */
    const double c1 = 0.99969881869620425, s1 = 0.024541228522912288;
    double c = 1.0, sn = 0.0;
    for (int k = 0; k < 256; k++) {
        g_phc[k] = (float)c; g_phs[k] = (float)sn;
        double t = c * c1 - sn * s1; sn = sn * c1 + c * s1; c = t;
    }
    g_ph_init = 1;
}
static void fe_post(fpv_t *s, int state, int ph);
/* one pass over the block: all taps of one output sample at a time (the A55 is slow with one pass per tap) */
static inline __attribute__((always_inline)) void hb_lin(float *restrict pr, const float *restrict fe, const float *restrict fo,
                                                          const float *hb, const int T, int nb)
{
    for (int j = 0; j < nb; j++) {
        float a = 0.5f * fe[j];
        for (int t = 0; t < T; t++) a += hb[t] * (fo[j - t - 1] + fo[j + t]);
        pr[j] = a;
    }
}
static inline __attribute__((always_inline)) void pf_lin(float *restrict y, const float *restrict x, const float *pf, const int M, int n)
{
    for (int k = 0; k < n; k++) {
        float a = pf[0] * x[k];
        for (int t = 1; t <= M; t++) a += pf[t] * (x[k - t] + x[k + t]);
        y[k] = a;
    }
}
#define PH_TINY(c) ((float)(((c) > -24 && (c) < 24) || ((c) > 60 && (c) < 68) || (c) == -128))
static void ph_block(fpv_t *s, int nb)
{
    int T = s->cfg.hilb_t; P0;
    if (s->cfg.color) { if (s->cfg.ch_async) cq_push(s, s->e_i[1] + T, s->o_i[1] + T, nb, 0u); else ch_back(s, s->e_i[1] + T, s->o_i[1] + T, nb); }
    P1(6);
    const float *hb = T == 4 ? HB4 : (T == 8 ? HB8 : HB6);
    const float *ei = s->e_i[0] + T, *eq = s->e_q[0] + T, *oi = s->o_i[0] + T, *oq = s->o_q[0] + T;
    float *pr = s->pr + s->p_have, *pi = s->pi + s->p_have;
    if (s->cfg.ph_lin) {
        const float *fe = s->e_i[1] + T, *fo = s->o_i[1] + T;
        if (T == 4) hb_lin(pr, fe, fo, hb, 4, nb); else if (T == 6) hb_lin(pr, fe, fo, hb, 6, nb); else hb_lin(pr, fe, fo, hb, 8, nb);
    } else {
    for (int j = 0; j < nb; j++) { pr[j] = 0.5f * ei[j]; pi[j] = 0.5f * eq[j]; }
    for (int t = 0; t < T; t++) {
        float g = hb[t];
        const float *a = oi - t - 1, *b = oi + t, *c = oq - t - 1, *d = oq + t;
        for (int j = 0; j < nb; j++) { pr[j] += g * (a[j] + b[j]); pi[j] += g * (c[j] + d[j]); }
    }
    }
    { const float *restrict we = s->e_q[1] + T, *restrict wo = s->o_q[1] + T; float *restrict w = s->pw + s->p_have;
      for (int j = 0; j < nb; j++)
          w[j] = 0.125f * (we[j - 2] + wo[j - 2] + we[j - 1] + wo[j - 1] + we[j] + wo[j] + we[j + 1] + wo[j + 1]); }
    s->state = FPV_ST_MID; s->n_state[FPV_ST_MID]++; s->n_pw++; s->sum_pw += 1.0;
    s->p_have += nb;
    P1(1);
    fe_post(s, FPV_ST_MID, 1);
}

static void pause_expire(fpv_t *s);
#define PH_FOLD(c) ((int)(uint8_t)(c))
/* The carrier is near -4.5 MHz: a step of more than +5.7 MHz is a step below -7.68 MHz that went round.
 * PH_ROT moves the cut to there: t = (int8)(c + 32) is the unwrapped step + 32, still in 8 bits. */
#define PH_ROT     32
/* Impulse filter.  The radio packs I and Q in 6 bits; after a gain step up they wrap for a moment, and one step
 * in each turn of the carrier is wrong by about half a turn.  A step that is more than cfg.ph_imp codes away from
 * the median of itself and its two neighbours is replaced by that median.  Real video never does that (the limit
 * is 4 MHz in one sample), the colour subcarrier is far below.  Output = input delayed by one sample. */
static void ph_clean(fpv_t *s, const int8_t *restrict ph, int8_t *restrict out, int n)
{
    int8_t x1 = s->ph_x1, x2 = s->ph_x2; int thr = s->cfg.ph_imp;
    if (thr <= 0) { for (int i = 0; i < n; i++) out[i] = (int8_t)(ph[i] + PH_ROT); return; }
    int8_t head[4]; int nh = n < 2 ? n : 2;
    for (int i = 0; i < nh; i++) {
        int8_t c = (int8_t)(ph[i] + PH_ROT);
        int8_t lo = x2 < c ? x2 : c, hi = x2 < c ? c : x2, m = x1 < lo ? lo : (x1 > hi ? hi : x1);
        int d = (int)x1 - (int)m; if (d < 0) d = -d;
        head[i] = d > thr ? m : x1; x2 = x1; x1 = c;
    }
    for (int i = 0; i < nh; i++) out[i] = head[i];
    for (int i = 2; i < n; i++) {
        int8_t a = (int8_t)(ph[i - 2] + PH_ROT), b = (int8_t)(ph[i - 1] + PH_ROT), c = (int8_t)(ph[i] + PH_ROT);
        int8_t lo = a < c ? a : c, hi = a < c ? c : a, m = b < lo ? lo : (b > hi ? hi : b);
        int d = (int)b - (int)m; if (d < 0) d = -d;
        out[i] = d > thr ? m : b;
    }
    if (n >= 2) { s->ph_x2 = (int8_t)(ph[n - 2] + PH_ROT); s->ph_x1 = (int8_t)(ph[n - 1] + PH_ROT); }
    else { s->ph_x2 = x2; s->ph_x1 = x1; }
}

/* n2 pairs of steps into the staging arrays (room for them was checked) */
static void ph_pairs(fpv_t *s, const int8_t *ph, int n2)
{
    int8_t t[2 * (FPV_NB + 32)];
    int k = s->st_have; P0;
    ph_clean(s, ph, t, 2 * n2);
    float *ei = s->e_i[0] + k, *eq = s->e_q[0] + k, *oi = s->o_i[0] + k, *oq = s->o_q[0] + k;
    float *fe = s->e_i[1] + k, *fo = s->o_i[1] + k, *we = s->e_q[1] + k, *wo = s->o_q[1] + k;
    if (s->cfg.ph_lin) {
        int m = 0;
#ifdef FPV_NEON
        /* 16 pairs at a time.  PH_TINY on the rotated code x = c + 32: 8 < x < 56, 92 < x < 100, x == -96 */
        { const float32x4_t vm = vdupq_n_f32(PH_MHZ); const int16x8_t vr = vdupq_n_s16(PH_ROT); const uint8x16_t u1 = vdupq_n_u8(1);
          for (; m + 16 <= n2; m += 16) {
              int8x16x2_t v = vld2q_s8(t + 2 * m);
              for (int h = 0; h < 2; h++) {
                  int8x16_t x = v.val[h]; float *fq = h ? fo + m : fe + m, *wq = h ? wo + m : we + m;
                  int16x8_t lo = vsubq_s16(vmovl_s8(vget_low_s8(x)), vr), hi = vsubq_s16(vmovl_s8(vget_high_s8(x)), vr);
                  vst1q_f32(fq,      vmulq_f32(vcvtq_f32_s32(vmovl_s16(vget_low_s16(lo))), vm));
                  vst1q_f32(fq + 4,  vmulq_f32(vcvtq_f32_s32(vmovl_s16(vget_high_s16(lo))), vm));
                  vst1q_f32(fq + 8,  vmulq_f32(vcvtq_f32_s32(vmovl_s16(vget_low_s16(hi))), vm));
                  vst1q_f32(fq + 12, vmulq_f32(vcvtq_f32_s32(vmovl_s16(vget_high_s16(hi))), vm));
                  uint8x16_t tn = vorrq_u8(vorrq_u8(vandq_u8(vcgtq_s8(x, vdupq_n_s8(8)), vcltq_s8(x, vdupq_n_s8(56))),
                                                    vandq_u8(vcgtq_s8(x, vdupq_n_s8(92)), vcltq_s8(x, vdupq_n_s8(100)))),
                                           vceqq_s8(x, vdupq_n_s8(-96)));
                  tn = vandq_u8(tn, u1);
                  uint16x8_t tl = vmovl_u8(vget_low_u8(tn)), th = vmovl_u8(vget_high_u8(tn));
                  vst1q_f32(wq,      vcvtq_f32_u32(vmovl_u16(vget_low_u16(tl))));
                  vst1q_f32(wq + 4,  vcvtq_f32_u32(vmovl_u16(vget_high_u16(tl))));
                  vst1q_f32(wq + 8,  vcvtq_f32_u32(vmovl_u16(vget_low_u16(th))));
                  vst1q_f32(wq + 12, vcvtq_f32_u32(vmovl_u16(vget_high_u16(th))));
              }
          } }
#endif
        for (; m < n2; m++) {
            int a = t[2 * m] - PH_ROT, b = t[2 * m + 1] - PH_ROT;          /* -160 .. 95 */
            fe[m] = PH_MHZ * (float)a; fo[m] = PH_MHZ * (float)b;
            we[m] = PH_TINY(a); wo[m] = PH_TINY(b);
        }
    } else
    for (int m = 0; m < n2; m++) {
        int a8 = (int8_t)(t[2 * m] - PH_ROT), b8 = (int8_t)(t[2 * m + 1] - PH_ROT);
        int a = PH_FOLD(a8), b = PH_FOLD(b8);
        ei[m] = g_phc[a]; eq[m] = g_phs[a]; oi[m] = g_phc[b]; oq[m] = g_phs[b];
        fe[m] = PH_MHZ * (float)a8; fo[m] = PH_MHZ * (float)b8;
        we[m] = PH_TINY(a8); wo[m] = PH_TINY(b8);
    }
    s->st_have += n2; s->in_count += 2u * (uint64_t)n2;
    P1(0);
}

void fpv_feed_ph8(fpv_t *s, const int8_t *ph, uint32_t n)
{
    if (!g_ph_init) ph_tables();
    int T = s->cfg.hilb_t;
    s->ph_mode = 1;
    if (s->pz_m > 0.0 && s->in_count > s->pz_end) pause_expire(s);
    if (s->have_pend && n) {
        int8_t two[2] = { (int8_t)s->pend[0], ph[0] };
        s->have_pend = 0; ph++; n--;
        ph_pairs(s, two, 1);
        if (s->st_have >= FPV_NB + 2 * T) { fe_run(s); track(s, 0); }
    }
    while (n >= 2) {
        int room = FPV_NB + 2 * T - s->st_have;
        int n2 = (int)(n / 2); if (n2 > room) n2 = room;
        ph_pairs(s, ph, n2);
        ph += 2 * n2; n -= 2u * (uint32_t)n2;
        if (s->st_have >= FPV_NB + 2 * T) { fe_run(s); { P0; track(s, 0); P1(4); } }
    }
    if (n) { s->pend[0] = (int16_t)ph[0]; s->have_pend = 1; }
}

static void fe_block(fpv_t *s, int nb)
{
    if (s->ph_mode) { ph_block(s, nb); return; }
    if (s->cfg.color) ch_run(s, nb);
    const fpv_cfg_t *cfg = &s->cfg;
    int T = cfg->hilb_t, lanes = cfg->lanes;
    const float *hb = T == 4 ? HB4 : (T == 8 ? HB8 : HB6);
    float hi[FPV_NB], hq[FPV_NB];
    float plo = 0.0f, pup = 0.0f, acr = 0.0f, aci = 0.0f;
    int center = s->side == FPV_SIDE_CENTER, act = 0;
    for (int l = 0; l < lanes; l++) {
        const float *ei = s->e_i[l] + T, *eq = s->e_q[l] + T, *oi = s->o_i[l] + T, *oq = s->o_q[l] + T;
        float *nr = s->nr[l] + 3, *ni = s->ni[l] + 3, *ur = s->ur[l] + 3, *ui = s->ui[l] + 3;
        /* DC: mean of this block; the first block uses its own mean, then a slow follower */
        { float si = 0.0f, sq = 0.0f;
          for (int j = 0; j < nb; j++) { si += ei[j] + oi[j]; sq += eq[j] + oq[j]; }
          si /= (float)(2 * nb); sq /= (float)(2 * nb);
          if (!s->dc_init) { s->dc_i[l] = si; s->dc_q[l] = sq; }
          else { s->dc_i[l] += 0.25f * (si - s->dc_i[l]); s->dc_q[l] += 0.25f * (sq - s->dc_q[l]); } }
        float di = s->dc_i[l], dq = s->dc_q[l];
        for (int j = 0; j < nb; j++) { hi[j] = 0.0f; hq[j] = 0.0f; }
        if (!center) {
            for (int t = 0; t < T; t++) {
                float g = (t & 1) ? -hb[t] : hb[t];
                const float *a = oi - t - 1, *b = oi + t, *c = oq - t - 1, *d = oq + t;
                for (int j = 0; j < nb; j++) { hi[j] += g * (a[j] - b[j]); hq[j] += g * (c[j] - d[j]); }
            }
            float lo = 0.0f, up = 0.0f;
            for (int j = 0; j < nb; j++) {
                float e = 0.5f * (ei[j] - di), q = 0.5f * (eq[j] - dq);
                nr[j] = e + hq[j]; ni[j] = q - hi[j];
                ur[j] = e - hq[j]; ui[j] = q + hi[j];
                lo += nr[j] * nr[j] + ni[j] * ni[j];
                up += ur[j] * ur[j] + ui[j] * ui[j];
            }
            plo += lo; pup += up; act += (lo + up) > 0.0f;
        } else {
            for (int t = 0; t < T; t++) {
                float g = hb[t];
                const float *a = oi - t - 1, *b = oi + t, *c = oq - t - 1, *d = oq + t;
                for (int j = 0; j < nb; j++) { hi[j] += g * (a[j] + b[j]); hq[j] += g * (c[j] + d[j]); }
            }
            float lo = 0.0f;
            for (int j = 0; j < nb; j++) {
                nr[j] = 0.5f * ei[j] + hi[j] - di; ni[j] = 0.5f * eq[j] + hq[j] - dq; ur[j] = 0.0f; ui[j] = 0.0f;
                lo += nr[j] * nr[j] + ni[j] * ni[j];
            }
            plo += lo; act += lo > 0.0f;
        }
        /* carrier side: lag-1 autocorrelation of the raw input, odd * conj(even) */
        { float r = 0.0f, im = 0.0f;
          for (int j = 0; j < nb; j++) {
              float a = ei[j] - di, b = eq[j] - dq, c = oi[j] - di, d = oq[j] - dq;
              r += c * a + d * b; im += d * a - c * b; }
          acr += r; aci += im; }
    }
    s->dc_init = 1;
    float pw = (plo + pup) / (float)(nb * (act ? act : 1));
    float rms = f_sqrt(pw);
    float pmain = s->side == FPV_SIDE_POS ? pup : plo, poth = s->side == FPV_SIDE_POS ? plo : pup;
    float ratio = center ? 0.0f : poth / (pmain + 1e-9f);
    /* LOW needs 6 blocks in a row (a V-sync line has no carrier, that is not a low gain state) */
    if (rms < cfg->low_rms) { if (s->n_pw == 0) s->low_cnt = 6; else if (s->low_cnt < 100) s->low_cnt++; } else s->low_cnt = 0;
    int state = s->low_cnt >= 6 ? FPV_ST_LOW
              : (rms < cfg->low_rms ? (s->state == FPV_ST_LOW ? FPV_ST_MID : s->state)
              : (ratio > cfg->fold_lo ? FPV_ST_HIGH : FPV_ST_MID));
    float w = 0.0f;
    if (!center && state != FPV_ST_LOW && cfg->fold) {
        w = cfg->fold == 2 ? 1.0f : (ratio - cfg->fold_lo) / (cfg->fold_hi - cfg->fold_lo);
        w = w < 0.0f ? 0.0f : (w > 1.0f ? 1.0f : w);
    }
    s->state = state; s->fold_w = w; s->blk_rms = rms; s->blk_ratio = ratio;
    s->sum_pw += pw; s->n_pw++; s->sum_up += poth; s->sum_lo += pmain; s->n_state[state]++;
    if (state != FPV_ST_LOW && cfg->side == FPV_SIDE_AUTO) {
        float nrm = 1.0f / (f_sqrt(acr * acr + aci * aci) + 1e-9f);
        s->ac_r += 0.05f * (acr * nrm - s->ac_r); s->ac_i += 0.05f * (aci * nrm - s->ac_i);
        float fc = fpv_atan2(s->ac_i, s->ac_r) * (2.0f * K_MHZ);
        int side = s->side;
        if (side == FPV_SIDE_CENTER) { if (fc < -2.3f) side = FPV_SIDE_NEG; else if (fc > 2.3f) side = FPV_SIDE_POS; }
        else if (fc > -1.5f && fc < 1.5f) side = FPV_SIDE_CENTER;
        else side = fc < 0.0f ? FPV_SIDE_NEG : FPV_SIDE_POS;
        s->side = side;
    }

    /* ---- discriminator product, lanes added ---- */
    float *pr = s->pr + s->p_have, *pi = s->pi + s->p_have;
    for (int j = 0; j < nb; j++) { pr[j] = 0.0f; pi[j] = 0.0f; }
    float n2r[FPV_NB + 1], n2i[FPV_NB + 1];
    float sgn = center ? 1.0f : -1.0f;
    for (int l = 0; l < lanes; l++) {
        const float *mr = (s->side == FPV_SIDE_POS ? s->ur[l] : s->nr[l]) + 3;
        const float *mi = (s->side == FPV_SIDE_POS ? s->ui[l] : s->ni[l]) + 3;
        const float *xr = (s->side == FPV_SIDE_POS ? s->nr[l] : s->ur[l]) + 3;
        const float *xi = (s->side == FPV_SIDE_POS ? s->ni[l] : s->ui[l]) + 3;
        if (state == FPV_ST_LOW && !center) {
            for (int j = -1; j < nb; j++) {
                n2r[j + 1] = 2.0f * mr[j - 1] - mr[j - 2] - mr[j];
                n2i[j + 1] = 2.0f * mi[j - 1] - mi[j - 2] - mi[j];
            }
        } else {
            for (int j = -1; j < nb; j++) { n2r[j + 1] = mr[j - 1]; n2i[j + 1] = mi[j - 1]; }
        }
        for (int j = 0; j < nb; j++) {
            pr[j] += sgn * (n2r[j + 1] * n2r[j] + n2i[j + 1] * n2i[j]);
            pi[j] += sgn * (n2i[j + 1] * n2r[j] - n2r[j + 1] * n2i[j]);
        }
        if (w > 0.0f) {
            float ws = -w;
            for (int j = 0; j < nb; j++) {
                float qr = xr[j - 1] * xr[j - 2] + xi[j - 1] * xi[j - 2];
                float qi = xi[j - 1] * xr[j - 2] - xr[j - 1] * xi[j - 2];
                pr[j] += ws * qr; pi[j] -= ws * qi;
            }
        }
        /* history for the next block */
        float *nr = s->nr[l], *ni = s->ni[l], *ur = s->ur[l], *ui = s->ui[l];
        for (int i = 0; i < 3; i++) { nr[i] = nr[nb + i]; ni[i] = ni[nb + i]; ur[i] = ur[nb + i]; ui[i] = ui[nb + i]; }
    }
    s->p_have += nb;
    fe_post(s, state, 0);
}

/* ---- post FIR (zero phase), atan2, amplitude ---- */
static void fe_post(fpv_t *s, int state, int ph)
{
    const fpv_cfg_t *cfg = &s->cfg;
    const float *pf; int M;
    if (state == FPV_ST_LOW) { pf = PF05; M = 16; }
    else if (cfg->post == 4) {
        if (s->pf_sel == 2) { pf = PF15; M = 8; } else if (s->pf_sel == 0) { pf = PF30; M = 4; } else { pf = PF26; M = 4; }
    }
    else if (cfg->post == 2 || (state == FPV_ST_HIGH && cfg->post == 3)) { pf = PF15; M = 8; }
    else if (cfg->post == 1 || cfg->post == 3) { pf = PF26; M = 4; }
    else { pf = PF30; M = 4; }
    int nout = s->p_have - 2 * FPV_MMAX;
    if (nout > 0) {
        P0;
        float yr[FPV_NB + 2 * FPV_MMAX], yi[FPV_NB + 2 * FPV_MMAX];
        const float *xr = s->pr + FPV_MMAX, *xi = s->pi + FPV_MMAX;
        if (ph && cfg->ph_lin) {
            if (M == 4) pf_lin(yr, xr, pf, 4, nout); else if (M == 8) pf_lin(yr, xr, pf, 8, nout); else pf_lin(yr, xr, pf, 16, nout);
        } else {
        for (int k = 0; k < nout; k++) { yr[k] = pf[0] * xr[k]; yi[k] = pf[0] * xi[k]; }
        for (int t = 1; t <= M; t++) {
            float c = pf[t];
            const float *a = xr - t, *b = xr + t, *e = xi - t, *g = xi + t;
            for (int k = 0; k < nout; k++) { yr[k] += c * (a[k] + b[k]); yi[k] += c * (e[k] + g[k]); }
        }
        }
        P1(2);
        lb_append(s, yr, yi, nout, state, ph ? s->pw + FPV_MMAX : 0, (ph && cfg->ph_lin && cfg->post == 4) ? xr : 0);
        P1(3);
        int keep = 2 * FPV_MMAX;
        for (int i = 0; i < keep; i++) { s->pr[i] = s->pr[nout + i]; s->pi[i] = s->pi[nout + i]; }
        if (ph) for (int i = 0; i < keep; i++) s->pw[i] = s->pw[nout + i];
        s->p_have = keep;
    }
}

/* convert n2 pairs of steps into the staging arrays */
static void fe_convert(fpv_t *s, const int16_t *iq, int n2)
{
    int lanes = s->cfg.lanes, st = 2 * lanes, base = s->st_have;
    for (int l = 0; l < lanes; l++) {
        const int16_t *p = iq + 2 * l;
        float *ei = s->e_i[l] + base, *eq = s->e_q[l] + base, *oi = s->o_i[l] + base, *oq = s->o_q[l] + base;
        for (int m = 0; m < n2; m++) {
            ei[m] = (float)p[2 * m * st]; eq[m] = (float)p[2 * m * st + 1];
            oi[m] = (float)p[(2 * m + 1) * st]; oq[m] = (float)p[(2 * m + 1) * st + 1];
        }
    }
    s->st_have += n2;
}

static void fe_run(fpv_t *s)
{
    int T = s->cfg.hilb_t, lanes = s->ph_mode ? 2 : s->cfg.lanes;
    int nb = s->st_have - 2 * T;
    if (nb <= 0) return;
    fe_block(s, nb);
    for (int l = 0; l < lanes; l++) {
        float *ei = s->e_i[l], *eq = s->e_q[l], *oi = s->o_i[l], *oq = s->o_q[l];
        for (int i = 0; i < 2 * T; i++) { ei[i] = ei[nb + i]; eq[i] = eq[nb + i]; oi[i] = oi[nb + i]; oq[i] = oq[nb + i]; }
    }
    s->st_have = 2 * T;
}

void fpv_feed(fpv_t *s, const int16_t *iq, uint32_t n)
{
    int lanes = s->cfg.lanes, st = 2 * lanes;
    int16_t pair[8];
    if (s->have_pend && n) {
        for (int i = 0; i < st; i++) { pair[i] = s->pend[i]; pair[st + i] = iq[i]; }
        s->have_pend = 0; iq += st; n--; s->in_count += 2;
        fe_convert(s, pair, 1);
        if (s->st_have >= FPV_NB + 2 * s->cfg.hilb_t) { fe_run(s); track(s, 0); }
    }
    while (n >= 2) {
        int room = FPV_NB + 2 * s->cfg.hilb_t - s->st_have;
        int n2 = (int)(n / 2); if (n2 > room) n2 = room;
        fe_convert(s, iq, n2);
        iq += 2 * n2 * st; n -= 2u * (uint32_t)n2; s->in_count += 2u * (uint64_t)n2;
        if (s->st_have >= FPV_NB + 2 * s->cfg.hilb_t) { fe_run(s); track(s, 0); }
    }
    if (n) { for (int i = 0; i < st; i++) s->pend[i] = iq[i]; s->have_pend = 1; }
}

/* The source dropped n input samples here and says so (a marked hole).  Time goes on: the H flywheel and the
 * field row stay valid, only the lines in the hole are missing.  The filters start again. */
void fpv_skip(fpv_t *s, uint32_t n)
{
    fe_run(s); track(s, 0);
    s->in_count += (uint64_t)n + (uint64_t)s->have_pend;
    s->st_have = 0; s->have_pend = 0; s->p_have = 0; s->nz_init = 0; s->dc_init = 0; s->ph_x1 = s->ph_x2 = -32; s->bl_n = 0;
    for (int l = 0; l < 2; l++)
        for (int i = 0; i < 3; i++) { s->nr[l][i] = 0; s->ni[l][i] = 0; s->ur[l][i] = 0; s->ui[l][i] = 0; }
    ch_reset(s, 0);
    s->lb_have = 0; s->lb_base = s->in_count / 2u;
    if (!s->locked) return;
    double gap = (double)s->lb_base + (double)(SYNC_R + 8) - s->pos;
    if (gap > 0.0) {
        int k = (int)(gap / s->L) + 1;
        s->pos += (double)k * s->L; s->line_no += (uint32_t)k; s->lines_since_vs += k;
        frow_add(s, k);
    }
    s->run_n = 0; s->pa_n = 0; s->bad_lines = 0; s->good_run = 0; s->jump = 2;
#ifdef FPV_TRACE
    fprintf(stderr, "skip n=%u line=%u frow=%d gap=%.0f\n", n, s->line_no, s->frow, gap);
#endif
}

/* The radio writer paused for n input samples somewhere in the next `win` input samples (not sample-exact place).
 * The line sync is found again by resync(); it uses n to keep the field row. */
void fpv_pause(fpv_t *s, uint32_t n, uint32_t win)
{
#ifdef FPV_TRACE
    fprintf(stderr, "pause n=%u in=%llu locked=%d pend=%.0f line=%u bad=%d pos2=%.0f\n", n, (unsigned long long)s->in_count, s->locked, s->pz_m, s->line_no, s->bad_lines, 2.0 * s->pos);
#endif
    if (!s->locked) return;
    s->pz_m += 0.5 * (double)n; s->pz_end = s->in_count + win;
}
static void pause_expire(fpv_t *s)
{
    /* no resync came: the pause was near a whole number of lines, the flywheel held.  Count the lines. */
    int k = (int)(s->pz_m / s->L + 0.5); uint64_t sh = (uint64_t)(s->pz_m + 0.5);
#ifdef FPV_TRACE
    fprintf(stderr, "pause-expire in=%llu pz=%.0f k=%d\n", (unsigned long long)s->in_count, s->pz_m, k);
#endif
    if (s->locked) {
        s->line_no += (uint32_t)k; s->lines_since_vs += k;
        s->lb_base += sh; s->in_count += 2u * sh; s->pos += (double)sh;
        frow_add(s, k);
        ch_reset(s, 0);
    }
    s->pz_m = 0.0; s->pz_exp++;
}

/* Phase stream in records (hookx, header mode): 64-byte header + samples.  Header words: 0 magic 0xf8a55a8f,
 * 1 sequence, 2 samples the radio dropped just before this record, 3 samples in this record.  Any chunk size. */
void fpv_rec_gap(fpv_t *s)
{
    s->rec_pos = 0u; s->rec_left = 0u;          /* a record cut by the end of the command is lost */
    s->rec_newburst = 1u;
}
#define REC_W(k) ((uint32_t)h[4 * (k)] | ((uint32_t)h[4 * (k) + 1] << 8) | ((uint32_t)h[4 * (k) + 2] << 16) | ((uint32_t)h[4 * (k) + 3] << 24))
void fpv_feed_f8rec(fpv_t *s, const uint8_t *p, uint32_t n)
{
    while (n) {
        if (s->rec_left == 0u) {
            uint32_t k = 64u - s->rec_pos; if (k > n) k = n;
            for (uint32_t i = 0; i < k; i++) s->rec_hdr[s->rec_pos + i] = p[i];
            s->rec_pos += k; p += k; n -= k;
            if (s->rec_pos < 64u) return;
            s->rec_pos = 0u;
            const uint8_t *h = s->rec_hdr;
            uint32_t magic = (uint32_t)h[0] | ((uint32_t)h[1] << 8) | ((uint32_t)h[2] << 16) | ((uint32_t)h[3] << 24);
            uint32_t skipped = (uint32_t)h[8] | ((uint32_t)h[9] << 8) | ((uint32_t)h[10] << 16) | ((uint32_t)h[11] << 24);
            uint32_t ns = (uint32_t)h[12] | ((uint32_t)h[13] << 8) | ((uint32_t)h[14] << 16) | ((uint32_t)h[15] << 24);
            if (magic != 0xf8a55a8fu || ns == 0u || ns > 65536u) { s->rec_bad++; return; }     /* lost the framing: drop the rest of this call */
            { uint32_t pk = (uint32_t)h[16] | ((uint32_t)h[17] << 8); s->rec_pk_sum += pk; s->rec_pk_n++; if (pk >= 1900u) s->rec_pk_clip++; }
            {   /* radio clock: sample k of the ring was written at cyc - (prod - k) * 40.625 cycles (prod, cons: h[7], h[10], in samples) */
                uint32_t prod = REC_W(7), cyc = REC_W(9), cons = REC_W(10);
                uint32_t t_start = cyc - (uint32_t)(((uint64_t)(prod - (cons - ns)) * 325u) / 8u);
                if (s->rec_newburst) {
                    uint32_t gc = t_start - s->rec_tend;
                    s->rec_newburst = 0u;
                    if (s->rec_t_ok && s->locked && gc < 0x60000000u) {
                        uint32_t gap = (uint32_t)(((uint64_t)gc * 8u + 162u) / 325u);
                        uint32_t pend = (uint32_t)(2.0 * s->pz_m + 0.5); s->pz_m = 0.0;
                        fpv_skip(s, gap + pend + skipped); s->rec_skipped += skipped; skipped = 0u;
                    } else {
                        uint32_t a = s->rec_pk_sum, b = s->rec_pk_n, c = s->rec_pk_clip;
                        fpv_reset(s); s->rec_pk_sum = a; s->rec_pk_n = b; s->rec_pk_clip = c;
                    }
                }
                s->rec_tend = cyc - (uint32_t)(((uint64_t)(prod - cons) * 325u) / 8u); s->rec_t_ok = 1u;
            }
            if (skipped) {
                /* a pause that still waits for its resync is in the past too: the time of both goes into the skip */
                uint32_t pend = (uint32_t)(2.0 * s->pz_m + 0.5); s->pz_m = 0.0;
                fpv_skip(s, skipped + pend); s->rec_skipped += skipped;
            }
            s->rec_left = ns; s->rec_ns = ns;
            for (int e = 0; e < 2; e++) {
                const uint8_t *q = h + 44 + 8 * e;
                s->rec_ev_off[e] = (uint32_t)q[0] | ((uint32_t)q[1] << 8) | ((uint32_t)q[2] << 16) | ((uint32_t)q[3] << 24);
                s->rec_ev_m[e] = (uint32_t)q[4] | ((uint32_t)q[5] << 8) | ((uint32_t)q[6] << 16) | ((uint32_t)q[7] << 24);
            }
            continue;
        }
        uint32_t k = s->rec_left < n ? s->rec_left : n, done = s->rec_ns - s->rec_left;
        for (int e = 0; e < 2; e++) {
            if (s->rec_ev_off[e] == 0xffffffffu || !s->rec_ev_m[e]) continue;
            if (s->rec_ev_off[e] <= done) { fpv_pause(s, s->rec_ev_m[e], 40000u); s->rec_ev_off[e] = 0xffffffffu; }
            else if (s->rec_ev_off[e] - done < k) k = s->rec_ev_off[e] - done;
        }
        fpv_feed_ph8(s, (const int8_t *)p, k);
        s->rec_left -= k; p += k; n -= k;
    }
}

void fpv_flush(fpv_t *s)
{
    fe_run(s);
    track(s, 1);
    hold_out(s);
}

/* ====================================================================== */
/* snapshot helper + field                                                */

static void cap_cb(void *user, const fpv_row_t *row)
{
    fpv_cap_t *c = (fpv_cap_t *)user;
    if (c->n >= FPV_MAXROWS) return;
    c->rows[c->n] = *row;
    if (row->vsync) { c->vs_idx = c->n - row->frow; }
    c->n_good += row->good;
    c->n++;
}

void fpv_decode_capture(fpv_t *s, const int16_t *iq, uint32_t n, fpv_cap_t *cap)
{
    fpv_row_cb cb0 = s->cb; void *u0 = s->user;
    cap->n = 0; cap->vs_idx = -1000; cap->n_good = 0; cap->vs_score = 0.0f;
    s->cb = cap_cb; s->user = cap;
    fpv_reset(s);
    fpv_feed(s, iq, n);
    fpv_flush(s);
    s->cb = cb0; s->user = u0;
    cap->rms = s->n_pw ? f_sqrt((float)(s->sum_pw / s->n_pw)) : 0.0f;
    cap->ratio = (float)(s->sum_up / (s->sum_lo + 1e-9));
    cap->state = s->n_state[1] >= s->n_state[0] && s->n_state[1] >= s->n_state[2] ? FPV_ST_MID
               : (s->n_state[2] >= s->n_state[0] ? FPV_ST_HIGH : FPV_ST_LOW);
    cap->is_pal = s->is_pal; cap->use_freq = s->use_freq; cap->L = (float)s->L; cap->blank = s->blank;
    cap->vs_score = cap->vs_idx >= 0 ? s->run_pk : 0.0f;
    fpv_color_fit(s, cap);
}

/* ---------------- colour lock ---------------- */
static inline void rot_small(float d, float *c, float *sn)      /* cos, sin of a small angle */
{
    float d2 = d * d;
    *c = 1.0f - d2 * (0.5f - d2 * (1.0f / 24.0f - d2 * (1.0f / 720.0f)));
    *sn = d * (1.0f - d2 * (1.0f / 6.0f - d2 * (1.0f / 120.0f)));
}
static int g_li[FPV_MAXROWS];

/* e, o: sums of the burst phasors of even and odd lines after the crystal offset fd is removed */
static float burst_sums(const fpv_cap_t *cap, float fd, int only_norm, float *e, float *o)
{
    float c, sn; rot_small(-6.2831853f * fd * 64e-6f, &c, &sn);
    float rr = 1.0f, ri = 0.0f; int li = 0;
    e[0] = e[1] = o[0] = o[1] = 0.0f;
    for (int r = 0; r < cap->n; r++) {
        const fpv_row_t *row = &cap->rows[r];
        while (li < g_li[r]) { float t = rr * c - ri * sn; ri = rr * sn + ri * c; rr = t; li++; }
        if (!row->bw || (only_norm && row->bw < 0)) continue;
        float w = (float)row->bw, xr = w * (row->br * rr - row->bi * ri), xi = w * (row->br * ri + row->bi * rr);
        if (g_li[r] & 1) { o[0] += xr; o[1] += xi; } else { e[0] += xr; e[1] += xi; }
    }
    return e[0] * e[0] + e[1] * e[1] + o[0] * o[0] + o[1] * o[1];
}

void fpv_color_fit(fpv_t *s, fpv_cap_t *cap)
{
    int n = cap->n;
    cap->c_ok = 0; cap->c_q = 0.0f; cap->c_fd = 0.0f; cap->c_amp = 0.0f; cap->c_norm = 0; cap->c_inv = 0; cap->c_s = 1;
    cap->c_rr = 1.0f; cap->c_ri = 0.0f;
    if (n < 16 || !s->cfg.color) return;
    /* line index of each row (rows can be missing after a lock loss) */
    double L2 = 2.0 * (double)cap->L;
    for (int r = 0; r < n; r++) g_li[r] = (int)((double)(cap->rows[r].t_end - cap->rows[0].t_end) / L2 + 0.5);
    /* which burst lines can be used: the inversion changes slowly down the field -> median of 9 lines */
    static float bm[FPV_MAXROWS]; static uint8_t us[FPV_MAXROWS];
    for (int r = 0; r < n; r++) {
        const fpv_row_t *row = &cap->rows[r];
        us[r] = row->has_c && row->good && !row->vsync && row->state != FPV_ST_LOW && row->gone < 0.1f && row->bump > -3.0f && row->bump < 3.0f;
    }
    int nu = 0; float pw = 0.0f;
    for (int r = 0; r < n; r++) {
        fpv_row_t *row = &cap->rows[r];
        row->bw = 0;
        if (!us[r]) continue;
        float v[9]; int k = 0;
        for (int j = r - 4; j <= r + 4; j++) if (j >= 0 && j < n) v[k++] = us[j] ? cap->rows[j].bump : 0.0f;
        bm[r] = fpv_select(v, k, k / 2);
        row->bw = bm[r] < s->cfg.bump_lo ? 1 : (bm[r] > s->cfg.bump_hi ? -1 : 0);
        if (row->bw) { nu++; pw += row->br * row->br + row->bi * row->bi; cap->c_norm += row->bw > 0; cap->c_inv += row->bw < 0; }
    }
    if (nu < 24) return;
    /* crystal offset: wide search until it is known, then near the known value */
    float f0 = -150.0f, f1 = 150.0f, best = -1.0f, bfd = 0.0f, e[2], o[2];
    if (s->c_fd_n >= 4) { f0 = s->c_fd - 16.0f; f1 = s->c_fd + 16.0f; }
    for (float fd = f0; fd <= f1 + 0.01f; fd += 2.0f) {
        float m = burst_sums(cap, fd, 0, e, o);
        if (m > best) { best = m; bfd = fd; }
    }
    burst_sums(cap, bfd, 0, e, o);
    float ae = f_sqrt(e[0] * e[0] + e[1] * e[1]), ao = f_sqrt(o[0] * o[0] + o[1] * o[1]);
    if (ae < 1e-9f || ao < 1e-9f) return;
    float cross = o[1] * e[0] - o[0] * e[1];                      /* imag(o * conj(e)) */
    float ortho = f_abs(cross) / (ae * ao);
    float mr = e[0] / ae + o[0] / ao, mi = e[1] / ae + o[1] / ao, mm = f_sqrt(mr * mr + mi * mi);
    if (mm < 1e-6f) return;
    cap->c_s = cross > 0.0f ? 1 : -1;                              /* odd lines lead by 90 deg: even lines carry +V */
    cap->c_rr = -mr / mm; cap->c_ri = -mi / mm;                    /* the burst is at 180 +- 45 deg: +U is opposite */
    cap->c_fd = bfd;
    cap->c_q = 1.4142f * f_sqrt(best / (float)nu) / (f_sqrt(pw / (float)nu) * f_sqrt((float)nu) + 1e-12f);   /* 1 = clean burst */
    float amp = (ae + ao) / (float)nu;
    /* burst amplitude sets the saturation. Only mid-gain captures with enough normal lines are trusted
     * (inverted lines and clipped captures are not linear); the others use the remembered value. */
    int mid = s->n_state[FPV_ST_MID] >= s->n_state[FPV_ST_LOW] && s->n_state[FPV_ST_MID] >= s->n_state[FPV_ST_HIGH];
    if (cap->c_norm >= 48 && mid) {
        float en[2], on[2]; burst_sums(cap, bfd, 1, en, on);
        amp = (f_sqrt(en[0] * en[0] + en[1] * en[1]) + f_sqrt(on[0] * on[0] + on[1] * on[1])) / (float)cap->c_norm;
        s->c_amp = s->c_amp > 0.0f ? s->c_amp + 0.2f * (amp - s->c_amp) : amp;
    }
    cap->c_amp = s->c_amp > 0.0f ? s->c_amp : amp;
    cap->c_ok = ortho > 0.85f && cap->c_q > (s->c_fd_n >= 4 ? 0.28f : 0.35f) && cap->c_amp > 1e-4f;
    if (cap->c_ok) {
        if (s->c_fd_n == 0) s->c_fd = bfd; else s->c_fd += 0.2f * (bfd - s->c_fd);
        if (s->c_fd_n < 100) s->c_fd_n++;
    }
}

static int color_raw(const fpv_cap_t *cap, int r, float *u, float *v)
{
    const fpv_row_t *row = &cap->rows[r];
    if (!row->has_c || !row->good || row->state == FPV_ST_LOW) return 0;
    int li = (int)((double)(row->t_end - cap->rows[0].t_end) / (2.0 * (double)cap->L) + 0.5);
    float c, sn; rot_small(6.2831853f * cap->c_fd * 64e-6f, &c, &sn);
    float rr = cap->c_rr, ri = cap->c_ri;
    for (int k = 0; k < li; k++) { float t = rr * c - ri * sn; ri = rr * sn + ri * c; rr = t; }
    float g = CH_GAIN / cap->c_amp, gs = ((li & 1) ? -cap->c_s : cap->c_s) * g;
    for (int i = 0; i < FPV_CW; i++) {
        u[i] = g * (row->cr[i] * rr + row->ci[i] * ri);
        v[i] = gs * (row->ci[i] * rr - row->cr[i] * ri);
    }
    return 1;
}

int fpv_color_row(const fpv_cap_t *cap, int r, float *u, float *v)
{
    static float u0[FPV_CW], v0[FPV_CW];
    if (!cap->c_ok || r < 0 || r >= cap->n || !color_raw(cap, r, u, v)) return 0;
    if (r > 0 && cap->rows[r].t_end - cap->rows[r - 1].t_end < (uint64_t)(3.0 * cap->L) && color_raw(cap, r - 1, u0, v0))
        for (int i = 0; i < FPV_CW; i++) { u[i] = 0.5f * (u[i] + u0[i]); v[i] = 0.5f * (v[i] + v0[i]); }
    return 1;
}

void fpv_field_init(fpv_field_t *f)
{
    for (int i = 0; i < FPV_NFMAX; i++) { f->nc[i] = 0; f->seqc[i] = 0; }
    for (int i = 0; i < FPV_NFMAX; i++) { f->have[i] = 0; f->seq[i] = 0; f->q[i] = 0.0f; }
    f->nf = 312; f->cap_seq = 0; f->hi = 0.0f; f->last_corr = 0.0f; f->last_off = 0;
}

#define CW (FPV_W / 4)
static float g_ci[FPV_MAXROWS * CW];
static float g_cf[FPV_NFMAX * CW];
static float g_ei[FPV_MAXROWS], g_ef[FPV_NFMAX];

static void dec_row(const float *src, float *dst, float *energy)
{
    float m = 0.0f, e = 0.0f;
    for (int i = 0; i < CW; i++) { dst[i] = src[4 * i]; m += dst[i]; }
    m *= 1.0f / CW;
    for (int i = 0; i < CW; i++) { dst[i] -= m; e += dst[i] * dst[i]; }
    *energy = e;
}

int fpv_field_add(fpv_field_t *f, const fpv_cap_t *cap, float persist)
{
    int nf = cap->is_pal ? 312 : 262, n = cap->n, off;
    if (n < 8 || cap->n_good < 8) return 0;
    if (nf != f->nf) { fpv_field_init(f); f->nf = nf; }
    if (n > nf) n = nf;
    if (cap->vs_idx > -1000) off = ((-cap->vs_idx) % nf + nf) % nf;
    else {
        int nhave = 0;
        for (int r = 0; r < nf; r++) nhave += f->have[r];
        if (nhave < 30) return 0;
        for (int r = 0; r < n; r++) dec_row(cap->rows[r].pix, g_ci + r * CW, &g_ei[r]);
        for (int r = 0; r < nf; r++) if (f->have[r]) dec_row(f->f + r * FPV_W, g_cf + r * CW, &g_ef[r]);
        float best = -1.0f; int boff = 0;
        for (int t = 0; t < nf; t++) {
            float sab = 0.0f, saa = 0.0f, sbb = 0.0f; int cnt = 0;
            for (int r = 0; r < n; r++) {
                int fr = r + t; if (fr >= nf) fr -= nf;
                if (!f->have[fr] || !cap->rows[r].good) continue;
                const float *a = g_ci + r * CW, *b = g_cf + fr * CW;
                float sum = 0.0f;
                for (int i = 0; i < CW; i++) sum += a[i] * b[i];
                sab += sum; saa += g_ei[r]; sbb += g_ef[fr]; cnt++;
            }
            if (cnt < 30) continue;
            float cc = sab / f_sqrt(saa * sbb + 1e-9f);
            if (cc > best) { best = cc; boff = t; }
        }
        f->last_corr = best; f->last_off = boff;
        if (best <= 0.6f) return 0;
        off = boff;
    }
    f->cap_seq++;
    int wrote = 0;
    for (int r = 0; r < n; r++) {
        const fpv_row_t *row = &cap->rows[r];
        if (!row->good || row->q <= 0.0f) continue;
        int fr = (r + off) % nf;
        float *d = f->f + fr * FPV_W;
        const float *sp = row->pix;
        float qold = 0.0f;
        if (f->have[fr]) {
            uint32_t age = f->cap_seq - f->seq[fr];
            qold = f->q[fr] * persist;
            for (uint32_t k = 1; k < age && k < 8; k++) qold *= 0.6f;
        }
        float al = row->q / (row->q + qold);
        if (al > 0.999f) for (int i = 0; i < FPV_W; i++) d[i] = sp[i];
        else { float u = 1.0f - al; for (int i = 0; i < FPV_W; i++) d[i] = u * d[i] + al * sp[i]; }
        f->q[fr] = row->q > qold ? row->q : qold;
        f->have[fr] = 1; f->seq[fr] = f->cap_seq; wrote++;
        if (cap->c_ok) {
            static float u[FPV_CW], v[FPV_CW];
            int nc = f->nc[fr];
            if (nc && f->cap_seq - f->seqc[fr] > 6) nc = 0;                   /* old colour: start again */
            /* colour only from mid-gain rows: in the high state the bright parts are clipped and their chroma is junk */
            if (row->state == FPV_ST_MID && fpv_color_row(cap, r, u, v)) {
                float ac = nc == 0 ? 1.0f : (nc >= 3 ? 0.25f : 1.0f / (float)(nc + 1)), g = CH_GAIN / cap->c_amp;
                float *fu = f->fu + fr * FPV_CW, *fv = f->fv + fr * FPV_CW, *fx = f->fx + fr * FPV_CW;
                g *= g;
                for (int i = 0; i < FPV_CW; i++) {
                    fu[i] += ac * (u[i] - fu[i]); fv[i] += ac * (v[i] - fv[i]); fx[i] += ac * (g * row->cx[i] - fx[i]);
                }
                if (nc == 0) for (int i = 0; i < FPV_CW; i++) { fu[i] = u[i]; fv[i] = v[i]; fx[i] = g * row->cx[i]; }
                f->nc[fr] = (uint8_t)(nc < 4 ? nc + 1 : 4); f->seqc[fr] = f->cap_seq;
            }
        }
    }
    return wrote;
}

/* ---------------- stream -> field ----------------
 * Rows go to the field as they come.  After a hole the field row is not known until the next V-sync: those rows
 * wait, and go to their place when the V-sync comes. */
void fpv_sfield_init(fpv_sfield_t *sf)
{
    fpv_field_init(&sf->fld); sf->np = 0; sf->fields = 0; sf->rows_field = 0; sf->rows_last = 0; sf->rows_lost = 0;
    sf->c_n = 0; sf->c_head = 0; sf->c_nb = 0; sf->c_have_prev = 0; sf->c_have_p = 0; sf->c_li = 0;
    sf->c_fd = 0.0f; sf->c_fd_n = 0; sf->c_amp = 0.0f; sf->c_ok = 0; sf->c_s = 1; sf->c_q = 0.0f; sf->c_rr = 1.0f; sf->c_ri = 0.0f;
    sf->c_rows = 0; sf->bump_lo = 0.25f; sf->bump_hi = 0.6f;
}

/* Causal colour lock for the stream: the same fit as fpv_color_fit, on the bursts of the last FPV_SC_SPAN lines,
 * with the phase reference at the current line.  e, o: sums for even and odd lines. */
static float sc_sums(const fpv_sfield_t *sf, float fd, float *e, float *o, int *nu, float *pw)
{
    float c, sn; rot_small(6.2831853f * fd * 64e-6f, &c, &sn);
    float tr[FPV_SC_SPAN + 1], ti[FPV_SC_SPAN + 1];            /* e^{+j w d}: a burst d lines ago, brought to now */
    tr[0] = 1.0f; ti[0] = 0.0f;
    for (int d = 1; d <= FPV_SC_SPAN; d++) { tr[d] = tr[d - 1] * c - ti[d - 1] * sn; ti[d] = tr[d - 1] * sn + ti[d - 1] * c; }
    e[0] = e[1] = o[0] = o[1] = 0.0f; *nu = 0; *pw = 0.0f;
    for (int k = 0; k < sf->c_n; k++) {
        int d = (int)(sf->c_li - sf->c_bl[k]);
        if (d < 0 || d > FPV_SC_SPAN) continue;
        float xr = sf->c_br[k] * tr[d] - sf->c_bi[k] * ti[d], xi = sf->c_br[k] * ti[d] + sf->c_bi[k] * tr[d];
        if (sf->c_bl[k] & 1) { o[0] += xr; o[1] += xi; } else { e[0] += xr; e[1] += xi; }
        (*nu)++; *pw += sf->c_br[k] * sf->c_br[k] + sf->c_bi[k] * sf->c_bi[k];
    }
    return e[0] * e[0] + e[1] * e[1] + o[0] * o[0] + o[1] * o[1];
}

/* r: copy of the row.  On return has_c = 2 and cr, ci, cx = U, V (white = 1), junk power; or has_c = 0. */
static void sc_row(fpv_sfield_t *sf, fpv_row_t *r)
{
    if (r->jump || !sf->c_have_prev || r->t_end - sf->c_t_prev > 983u * FPV_SC_SPAN) {
        sf->c_n = 0; sf->c_head = 0; sf->c_nb = 0; sf->c_have_p = 0; sf->c_ok = 0;
    } else sf->c_li += (int64_t)((double)(r->t_end - sf->c_t_prev) * (1.0 / 983.04) + 0.5);
    int step1 = sf->c_have_prev && !r->jump && r->t_end - sf->c_t_prev < 1475u;
    sf->c_t_prev = r->t_end; sf->c_have_prev = 1;
    int us = r->has_c && r->good && !r->vsync && r->gone < 0.1f && r->bump > -3.0f && r->bump < 3.0f;
    /* burst use: the inversion changes slowly down the field -> median of the last 9 lines */
    if (sf->c_nb < 9) sf->c_bump[sf->c_nb++] = us ? r->bump : 0.0f;
    else { for (int i = 0; i < 8; i++) sf->c_bump[i] = sf->c_bump[i + 1]; sf->c_bump[8] = us ? r->bump : 0.0f; }
    if (us) {
        float v[9]; for (int i = 0; i < sf->c_nb; i++) v[i] = sf->c_bump[i];
        float bm = fpv_select(v, sf->c_nb, sf->c_nb / 2);
        int bw = bm < sf->bump_lo ? 1 : (bm > sf->bump_hi ? -1 : 0);
        if (bw) {
            int k = sf->c_head; sf->c_head = (k + 1) % FPV_SC_W; if (sf->c_n < FPV_SC_W) sf->c_n++;
            sf->c_br[k] = (float)bw * r->br; sf->c_bi[k] = (float)bw * r->bi; sf->c_bl[k] = sf->c_li;
        }
    }
    float e[2], o[2], pw = 0.0f, best = -1.0f, bfd = sf->c_fd; int nu = 0;
    if (sf->c_n >= 16) {
        if (sf->c_fd_n < 4) {                                   /* crystal offset not known: wide search, every 8th line */
            if ((r->line_no & 7u) == 0)
                for (float fd = -150.0f; fd <= 150.01f; fd += 2.0f) { float m = sc_sums(sf, fd, e, o, &nu, &pw); if (m > best) { best = m; bfd = fd; } }
        } else {
            for (int t = -1; t <= 1; t++) { float fd = sf->c_fd + 2.0f * (float)t, m = sc_sums(sf, fd, e, o, &nu, &pw); if (m > best) { best = m; bfd = fd; } }
        }
    }
    if (sf->c_n < 16) sf->c_ok = 0;
    if (best > 0.0f) {
        float fdu = sf->c_fd_n < 4 ? bfd : sf->c_fd + 0.1f * (bfd - sf->c_fd);
        best = sc_sums(sf, fdu, e, o, &nu, &pw);
        float ae = f_sqrt(e[0] * e[0] + e[1] * e[1]), ao = f_sqrt(o[0] * o[0] + o[1] * o[1]);
        sf->c_ok = 0;
        if (nu >= 16 && ae > 1e-9f && ao > 1e-9f) {
            float cross = o[1] * e[0] - o[0] * e[1], ortho = f_abs(cross) / (ae * ao);
            float mr = e[0] / ae + o[0] / ao, mi = e[1] / ae + o[1] / ao, mm = f_sqrt(mr * mr + mi * mi);
            float q = 1.4142f * f_sqrt(best / (float)nu) / (f_sqrt(pw / (float)nu) * f_sqrt((float)nu) + 1e-12f);
            float amp = (ae + ao) / (float)nu;
            sf->c_q = q;
            if (mm > 1e-6f && ortho > 0.85f && q > (sf->c_fd_n >= 4 ? 0.28f : 0.35f) && amp > 1e-4f) {
                sf->c_ok = 1; sf->c_s = cross > 0.0f ? 1 : -1; sf->c_rr = -mr / mm; sf->c_ri = -mi / mm;
                /* The burst level of the VTX does not change.  The fit reads LOW when lines are missing or the drift is not
                 * settled (the sum is less coherent), never high: follow up fast, down very slowly.  With one speed the
                 * colour gain went up and down by 2 to 4 times from field to field (strong, weak, strong). */
                sf->c_amp = sf->c_amp > 0.0f ? sf->c_amp + (amp > sf->c_amp ? 0.05f : 0.0003f) * (amp - sf->c_amp) : amp;
                sf->c_fd = fdu; if (sf->c_fd_n < 100) sf->c_fd_n++;
            }
        }
    } else if (sf->c_ok && sf->c_fd_n >= 4) {
        /* no new fit on this line (cannot happen when locked) */
    }
    int have = 0;
    if (sf->c_ok && r->has_c && r->good && !r->vsync) {
        float g = CH_GAIN / sf->c_amp, gs = ((sf->c_li & 1) ? -sf->c_s : sf->c_s) * g, rr = sf->c_rr, ri = sf->c_ri, g2 = g * g;
        float u[FPV_CW], v[FPV_CW];
        for (int i = 0; i < FPV_CW; i++) {
            u[i] = g * (r->cr[i] * rr + r->ci[i] * ri);
            v[i] = gs * (r->ci[i] * rr - r->cr[i] * ri);
        }
        if (sf->c_have_p && step1)
            for (int i = 0; i < FPV_CW; i++) { r->cr[i] = 0.5f * (u[i] + sf->c_pu[i]); r->ci[i] = 0.5f * (v[i] + sf->c_pv[i]); }
        else for (int i = 0; i < FPV_CW; i++) { r->cr[i] = u[i]; r->ci[i] = v[i]; }
        for (int i = 0; i < FPV_CW; i++) { sf->c_pu[i] = u[i]; sf->c_pv[i] = v[i]; r->cx[i] *= g2; }
        have = 1; sf->c_rows++;
    }
    sf->c_have_p = have; r->has_c = have ? 2 : 0;
}

static void sfield_put(fpv_sfield_t *sf, int fr, const fpv_row_t *row)
{
    fpv_field_t *f = &sf->fld;
    if (fr < 0 || fr >= f->nf || !row->good) return;
    float *d = f->f + fr * FPV_W;
    for (int i = 0; i < FPV_W; i++) d[i] = row->pix[i];
    f->have[fr] = 1; f->q[fr] = row->q; f->seq[fr] = sf->fields; sf->rows_field++;
    if (row->has_c == 2) {
        float *fu = f->fu + fr * FPV_CW, *fv = f->fv + fr * FPV_CW, *fx = f->fx + fr * FPV_CW;
        const float a0 = fpv_tune.ctc;
        if (a0 < 1.0f && f->nc[fr] && sf->fields - f->seqc[fr] <= 2u) {
            /* Chroma average over fields (v0.3): in noise the colour of one field is mostly junk; the eye does not see
             * a short colour lag as it sees a luma lag.  Where the colour changed more than the noise (motion) the new
             * field gets all the weight.  fx follows the junk power that is left after the average. */
            for (int i = 0; i < FPV_CW; i++) {
                float du = row->cr[i] - fu[i], dv = row->ci[i] - fv[i], d2 = du * du + dv * dv, nx = row->cx[i];
                float a = d2 / (fpv_tune.cmot * nx + 1e-9f);
                a = a < a0 ? a0 : (a > 1.0f ? 1.0f : a);
                fu[i] += a * du; fv[i] += a * dv; fx[i] = nx * (a / (2.0f - a));
            }
        } else
        for (int i = 0; i < FPV_CW; i++) { fu[i] = row->cr[i]; fv[i] = row->ci[i]; fx[i] = row->cx[i]; }
        f->nc[fr] = 1; f->seqc[fr] = sf->fields;
    }
}

int fpv_sfield_row(fpv_sfield_t *sf, const fpv_row_t *row_in)
{
    static fpv_row_t rc;
    fpv_field_t *f = &sf->fld;
    const fpv_row_t *row = row_in;
    if (row_in->has_c) { rc = *row_in; sc_row(sf, &rc); row = &rc; }
    if (row->jump == 1) { sf->rows_lost += (uint32_t)sf->np; sf->np = 0; }
    if (row->frow < 0) {
        if (sf->np == FPV_NFMAX) {                 /* too long with no V-sync: drop the oldest half */
            for (int i = 0; i < FPV_NFMAX / 2; i++) sf->pend[i] = sf->pend[i + FPV_NFMAX / 2];
            sf->np = FPV_NFMAX / 2; sf->rows_lost += FPV_NFMAX / 2;
        }
        sf->pend[sf->np++] = *row;
        return 0;
    }
    if (sf->np) {
        for (int i = 0; i < sf->np; i++) {
            int fr = row->frow - (int)(row->line_no - sf->pend[i].line_no);
            sfield_put(sf, ((fr % f->nf) + f->nf) % f->nf, &sf->pend[i]);
        }
        sf->np = 0;
    }
    sfield_put(sf, row->frow, row);
    if (row->vsync) { sf->fields++; f->cap_seq = sf->fields; sf->rows_last = sf->rows_field; sf->rows_field = 0; return 1; }
    return 0;
}

/* test help: a stream with no V-sync.  Put the rows that wait at field rows 24, 25, ... */
int fpv_sfield_flush(fpv_sfield_t *sf)
{
    int n = sf->np;
    for (int i = 0; i < n; i++) sfield_put(sf, 24 + i, &sf->pend[i]);
    sf->np = 0;
    return n;
}

float fpv_field_white(const fpv_field_t *f)
{
    static uint32_t hist[2048];
    for (int i = 0; i < 2048; i++) hist[i] = 0;
    uint32_t tot = 0;
    for (int r = 0; r < f->nf; r++) {
        if (!f->have[r]) continue;
        const float *s = f->f + r * FPV_W;
        for (int i = 0; i < FPV_W; i += 2) {
            int b = (int)((s[i] + 2.0f) * 204.8f);
            b = b < 0 ? 0 : (b > 2047 ? 2047 : b);
            hist[b]++;
        }
        tot += FPV_W / 2;
    }
    if (!tot) return 1.0f;
    uint32_t lim = (uint32_t)((double)tot * 0.001), acc = 0;
    int b = 2047;
    for (; b > 0; b--) { acc += hist[b]; if (acc > lim) break; }
    float hi = (float)b / 204.8f - 2.0f;
    return hi < 0.2f ? 0.2f : hi;
}

static void field_vis(const fpv_field_t *f, int *v0, int *rows)
{
    *v0 = f->nf >= 300 ? 21 : 18;
    *rows = f->nf - 3 - *v0;
}

int fpv_field_gray(const fpv_field_t *f, uint8_t *dst, float lo, float hi)
{
    int v0, rows; field_vis(f, &v0, &rows);
    float k = 255.0f / (hi - lo);
    for (int r = 0; r < rows; r++) {
        const float *s = f->f + (v0 + r) * FPV_W;
        for (int i = 0; i < FPV_W; i++) {
            float v = f->have[v0 + r] ? (s[i] - lo) * k : 0.0f;
            dst[r * FPV_W + i] = (uint8_t)(v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v));
        }
    }
    return rows;
}

/* colour planes after noise control: 4-line average (cancels luma cross-colour), [1 2 1] along the line,
 * then keep only what is above the junk measured in the control band */
static float g_pu[FPV_NFMAX * FPV_CW], g_pv[FPV_NFMAX * FPV_CW];
static uint8_t g_pc[FPV_NFMAX];
/* colour planes of field rows [r_lo, r_hi] (the drawing of a band of rows needs only those) */
static void color_planes_rng(const fpv_field_t *f, float beta, int r_lo, int r_hi)
{
    static float u[FPV_CW], v[FPV_CW], x[FPV_CW];
    if (r_lo < 0) r_lo = 0;
    if (r_hi > f->nf - 1) r_hi = f->nf - 1;
    for (int r = r_lo; r <= r_hi; r++) {
        int k = 0;
        for (int i = 0; i < FPV_CW; i++) { u[i] = 0.0f; v[i] = 0.0f; x[i] = 0.0f; }
        for (int j = r - 1; j <= r + 2; j++) {
            if (j < 0 || j >= f->nf || !f->nc[j] || f->cap_seq - f->seqc[j] > 6) continue;
            const float *a = f->fu + j * FPV_CW, *b = f->fv + j * FPV_CW, *c = f->fx + j * FPV_CW;
            float wn = 1.0f / (float)f->nc[j];
            for (int i = 0; i < FPV_CW; i++) { u[i] += a[i]; v[i] += b[i]; x[i] += c[i] * wn; }
            k++;
        }
        g_pc[r] = (uint8_t)(k >= 2);
        if (k < 2) continue;
        float ik = 1.0f / (float)k, jk = ik / ((float)k * 1.5f);      /* junk power left after the average */
        float *pu = g_pu + r * FPV_CW, *pv = g_pv + r * FPV_CW;
        int wide = 0;
        if (fpv_tune.cwide) {
            /* noisy row (junk above a quarter of the colour power): smooth wider along the line */
            float sm = 0.0f, sx = 0.0f;
            for (int i = 0; i < FPV_CW; i++) { sm += u[i] * u[i] + v[i] * v[i]; sx += x[i]; }
            wide = sx * jk > 0.25f * sm * ik * ik;
        }
        for (int i = 0; i < FPV_CW; i++) {
            int a = i > 0 ? i - 1 : i, b = i < FPV_CW - 1 ? i + 1 : i;
            float uu, vv, xx;
            if (wide) {
                int a2 = i > 1 ? i - 2 : a, b2 = i < FPV_CW - 2 ? i + 2 : b;
                uu = (u[a2] + 2.0f * u[a] + 3.0f * u[i] + 2.0f * u[b] + u[b2]) * (1.0f / 9.0f) * ik;
                vv = (v[a2] + 2.0f * v[a] + 3.0f * v[i] + 2.0f * v[b] + v[b2]) * (1.0f / 9.0f) * ik;
                xx = (x[a2] + 2.0f * x[a] + 3.0f * x[i] + 2.0f * x[b] + x[b2]) * (1.0f / 9.0f) * jk * 0.6f;   /* 0.6: junk left after the wider mean */
            } else {
                uu = (0.25f * (u[a] + u[b]) + 0.5f * u[i]) * ik; vv = (0.25f * (v[a] + v[b]) + 0.5f * v[i]) * ik;
                xx = (0.25f * (x[a] + x[b]) + 0.5f * x[i]) * jk;
            }
            float m2 = uu * uu + vv * vv, g;
            if (fpv_tune.cgate) g = m2 / (m2 + beta * beta * xx + 1e-12f);        /* soft (Wiener) gate: v0.3 */
            else { float m = f_sqrt(m2); g = (m - beta * f_sqrt(xx)) / (m + 1e-6f); g = g < 0.0f ? 0.0f : g; }
            pu[i] = uu * g; pv[i] = vv * g;
        }
    }
}

void fpv_field_blit(const fpv_field_t *f, uint32_t *argb, int w, int h, int stride_px,
                    float lo, float hi, int box43)
{
    fpv_field_blit_color(f, argb, w, h, stride_px, lo, hi, box43, 0.0f);
}

/* Chroma weight by brightness (v0.3, the halo).  With the video near the edge of the radio filter (--centre) the colour
 * of dark and middle pixels comes from one side band only; in bright pixels the other side band comes back inside the
 * filter and the colour is up to 2 times too strong (model: an/dgain.py, "sharp FIR").  The burst (blank level) sets
 * the gain, so the dark part is right.  w[v] = 1 / gain, with the old highlight cut made softer.
 * v = 0 .. 255 after lo/hi; the blank level is at about v = 18, white at 255. */
static float g_yw[256]; static int g_yw_mode = -1;
static void yw_table(void)
{
    if (g_yw_mode == fpv_tune.ygain) return;
    g_yw_mode = fpv_tune.ygain;
    static const float LV[6] = { 0.0f, 0.6f, 0.7f, 0.8f, 0.9f, 1.0f }, GN[6] = { 1.0f, 1.0f, 1.13f, 1.46f, 1.82f, 1.98f };
    for (int v = 0; v < 256; v++) {
        float w;
        if (fpv_tune.ygain) {
            float L = ((float)v - 18.0f) * (1.0f / 237.0f), g = 1.0f;
            if (L > 0.6f) { int k = 1; while (k < 5 && L > LV[k + 1]) k++; float t = (L - LV[k]) / (LV[k + 1] - LV[k]); t = t > 1.0f ? 1.0f : t; g = GN[k] + (GN[k + 1] - GN[k]) * t; }
            float hl = (244.0f - (float)v) * (1.0f / 40.0f);                 /* near white the hue is not right: fade out */
            hl = hl > 1.0f ? 1.0f : (hl < 0.0f ? 0.0f : hl);
            w = hl / g;
        } else {
            float hl = (234.6f - (float)v) * (1.0f / 30.6f);                 /* v0.2: no colour in the highlights */
            w = hl < 0.0f ? 0.0f : (hl > 1.0f ? 1.0f : hl);
        }
        g_yw[v] = w;
    }
}

/* canvas row y -> the two field rows it is made from (a = first, the second is a + 1) */
static int blit_row_a(const fpv_field_t *f, int h, int y)
{
    int v0, rows; field_vis(f, &v0, &rows);
    float p = ((float)y + 0.5f) * (float)rows / (float)h - 0.5f;
    if (p < 0.0f) p = 0.0f;
    if (p > (float)(rows - 1)) p = (float)(rows - 1);
    int r0 = (int)p; if (r0 > rows - 2) r0 = rows - 2;
    return v0 + r0;
}

/* Canvas rows [0, result) can be drawn when the field rows up to last_row are in: a canvas row uses field rows a and
 * a + 1, and their colour uses the rows up to a + 3. */
int fpv_field_ready_y(const fpv_field_t *f, int h, int last_row)
{
    int y = 0;
    while (y < h && blit_row_a(f, h, y) + 3 <= last_row) y++;
    return y;
}

void fpv_field_blit_color(const fpv_field_t *f, uint32_t *argb, int w, int h, int stride_px,
                          float lo, float hi, int box43, float sat)
{
    fpv_field_blit_color_rows(f, argb, w, h, stride_px, lo, hi, box43, sat, 0, h);
}

/* Same as fpv_field_blit_color, but only the canvas rows [y0, y1): the picture can be drawn while the field comes in
 * (less delay: a row is on the screen ~1 ms after it came from the radio, not at the end of the field). */
void fpv_field_blit_color_rows(const fpv_field_t *f, uint32_t *argb, int w, int h, int stride_px,
                               float lo, float hi, int box43, float sat, int y0, int y1)
{
    static float cu[FPV_W], cv[FPV_W];
    static int   cxi[2048]; static float cxf[2048];
    static int   tab_ow = -1;
    if (y0 < 0) y0 = 0;
    if (y1 > h) y1 = h;
    if (y0 >= y1) return;
    int color = sat > 0.0f;
    yw_table();
    if (color) color_planes_rng(f, fpv_tune.cbeta, blit_row_a(f, h, y0), blit_row_a(f, h, y1 - 1) + 1);

    int v0, rows; field_vis(f, &v0, &rows);
    int ow = w, ox = 0;
    if (box43) { ow = (h * 4) / 3; if (ow > w) ow = w; ox = (w - ow) / 2; }
    float k = 255.0f / (hi - lo);
    static float line[FPV_W];
    static int   sx[2048];
    static float sf[2048];
    if (ow > 2048) ow = 2048;
    if (ow != tab_ow) {                       /* the tables depend only on the width: make them once */
        tab_ow = ow;
        for (int x = 0; x < ow; x++) {
            float p = ((float)x + 0.5f) * (float)FPV_W / (float)ow - 0.5f;
            if (p < 0.0f) p = 0.0f;
            if (p > (float)(FPV_W - 1)) p = (float)(FPV_W - 1);
            int i = (int)p; if (i > FPV_W - 2) i = FPV_W - 2;
            sx[x] = i; sf[x] = p - (float)i;
            float pc = p * (float)(FPV_CW - 1) / (float)(FPV_W - 1); int ic = (int)pc; if (ic > FPV_CW - 2) ic = FPV_CW - 2;
            cxi[x] = ic; cxf[x] = pc - (float)ic;
        }
    }
    for (int y = y0; y < y1; y++) {
        uint32_t *d = argb + y * stride_px;
        for (int x = 0; x < ox; x++) d[x] = 0xff000000u;
        for (int x = ox + ow; x < w; x++) d[x] = 0xff000000u;
        float p = ((float)y + 0.5f) * (float)rows / (float)h - 0.5f;
        if (p < 0.0f) p = 0.0f;
        if (p > (float)(rows - 1)) p = (float)(rows - 1);
        int r0 = (int)p; if (r0 > rows - 2) r0 = rows - 2;
        float fy = p - (float)r0;
        int a = v0 + r0, b = a + 1;
        int ha = f->have[a], hb = f->have[b];
        if (!ha && !hb) continue;      /* no row here: keep what is on the screen (a dark band for one frame is a blink) */
        const float *sa = f->f + (ha ? a : b) * FPV_W, *sb = f->f + (hb ? b : a) * FPV_W;
        int ca = color ? (g_pc[a] ? a : (g_pc[b] ? b : -1)) : -1, cb = color ? (g_pc[b] ? b : ca) : -1;
        if (ca < 0 && ow == FPV_W) {
            /* gray, full width: one pixel of the field = one pixel of the screen (no table, the compiler makes vector code) */
            uint32_t *restrict o = d + ox; const float *restrict pa = sa, *restrict pb = sb;
            for (int i = 0; i < FPV_W; i++) {
                float v = (pa[i] + (pb[i] - pa[i]) * fy - lo) * k;
                v = v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v);
                o[i] = 0xff000000u | ((uint32_t)(int32_t)v * 0x010101u);
            }
            continue;
        }
        for (int i = 0; i < FPV_W; i++) line[i] = (sa[i] + (sb[i] - sa[i]) * fy - lo) * k;
        if (color && ca >= 0) {
            const float *ua = g_pu + ca * FPV_CW, *ub = g_pu + cb * FPV_CW, *va = g_pv + ca * FPV_CW, *vb = g_pv + cb * FPV_CW;
            float ks = 255.0f * sat;
            for (int i = 0; i < FPV_CW; i++) { cu[i] = (ua[i] + (ub[i] - ua[i]) * fy) * ks; cv[i] = (va[i] + (vb[i] - va[i]) * fy) * ks; }
            if (ow == FPV_W) {
                /* full width: first the chroma to 640 samples (table), then one pass with no table (vector code) */
                static float cu6[FPV_W], cv6[FPV_W];
                for (int x = 0; x < FPV_W; x++) {
                    int c = cxi[x]; float cf = cxf[x];
                    cu6[x] = cu[c] + (cu[c + 1] - cu[c]) * cf; cv6[x] = cv[c] + (cv[c + 1] - cv[c]) * cf;
                }
                uint32_t *restrict o = d + ox; const float *restrict pa = sa, *restrict pb = sb, *restrict qu = cu6, *restrict qv = cv6;
                for (int x = 0; x < FPV_W; x++) {
                    float v = (pa[x] + (pb[x] - pa[x]) * fy - lo) * k;
                    v = v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v);
                    float hl = g_yw[(int)v];                                 /* colour weight by brightness */
                    float uu = qu[x] * hl, vv = qv[x] * hl;
                    float R = v + 1.140f * vv, G = v - 0.395f * uu - 0.581f * vv, B = v + 2.032f * uu;
                    R = R < 0.0f ? 0.0f : (R > 255.0f ? 255.0f : R); G = G < 0.0f ? 0.0f : (G > 255.0f ? 255.0f : G); B = B < 0.0f ? 0.0f : (B > 255.0f ? 255.0f : B);
                    o[x] = 0xff000000u | ((uint32_t)(int32_t)R << 16) | ((uint32_t)(int32_t)G << 8) | (uint32_t)(int32_t)B;
                }
                continue;
            }
            for (int x = 0; x < ow; x++) {
                float v = line[sx[x]] + (line[sx[x] + 1] - line[sx[x]]) * sf[x];
                v = v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v);
                float hl = g_yw[(int)v];                                 /* colour weight by brightness */
                float uu = (cu[cxi[x]] + (cu[cxi[x] + 1] - cu[cxi[x]]) * cxf[x]) * hl;
                float vv = (cv[cxi[x]] + (cv[cxi[x] + 1] - cv[cxi[x]]) * cxf[x]) * hl;
                float R = v + 1.140f * vv, G = v - 0.395f * uu - 0.581f * vv, B = v + 2.032f * uu;
                R = R < 0.0f ? 0.0f : (R > 255.0f ? 255.0f : R); G = G < 0.0f ? 0.0f : (G > 255.0f ? 255.0f : G); B = B < 0.0f ? 0.0f : (B > 255.0f ? 255.0f : B);
                d[ox + x] = 0xff000000u | ((uint32_t)R << 16) | ((uint32_t)G << 8) | (uint32_t)B;
            }
            continue;
        }
        for (int x = 0; x < ow; x++) {
            float v = line[sx[x]] + (line[sx[x] + 1] - line[sx[x]]) * sf[x];
            v = v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v);
            uint32_t g = (uint32_t)v;
            d[ox + x] = 0xff000000u | (g << 16) | (g << 8) | g;
        }
    }
}
