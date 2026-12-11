/* SPDX-License-Identifier: AGPL-3.0-or-later
 * paldec.c — weak-signal FM-CVBS snapshot decoder (see paldec.h).
 * Freestanding C99: no libc, no libm.  Build with -fno-math-errno.
 */
#include "paldec.h"

#define FS_HZ      15360000.0
#define RAD2MHZ    2.4446199f        /* fs / (2*pi) / 1e6 */
#define FIR_HALF   20
#define CHUNK      512

/* firwin(21, 3 MHz, fs) convolved with itself (= filtfilt), centre + 20 taps */
static const float FIR41[41] = {
    5.493686328e-07f,5.382660572e-06f,1.698358394e-05f,5.107840138e-06f,-8.725000892e-05f,-1.747329924e-04f,
    1.031730660e-04f,8.193321863e-04f,7.148320615e-04f,-2.040214280e-03f,-5.961791175e-03f,-4.217664969e-03f,
    7.819050926e-03f,1.978835787e-02f,9.033729281e-03f,-3.024069539e-02f,-5.937960732e-02f,-1.551648152e-02f,
    1.209303890e-01f,2.815715065e-01f,3.536200867e-01f,2.815715065e-01f,1.209303890e-01f,-1.551648152e-02f,
    -5.937960732e-02f,-3.024069539e-02f,9.033729281e-03f,1.978835787e-02f,7.819050926e-03f,-4.217664969e-03f,
    -5.961791175e-03f,-2.040214280e-03f,7.148320615e-04f,8.193321863e-04f,1.031730660e-04f,-1.747329924e-04f,
    -8.725000892e-05f,5.107840138e-06f,1.698358394e-05f,5.382660572e-06f,5.493686328e-07f };
/* iirnotch(2.066 MHz, Q=12, fs) */
#define NB0  9.6597083443e-01f
#define NB1 -1.2821150478e+00f
#define NB2  9.6597083443e-01f
#define NA1 -1.2821150478e+00f
#define NA2  9.3194166886e-01f

static float g_pr[PD_MAXN + 2 * FIR_HALF + 8];
static float g_pi[PD_MAXN + 2 * FIR_HALF + 8];
static float g_d[PD_MAXN + 8];
static float g_a[PD_MAXN + 8];
static float g_R[PD_MAXROWS * PD_MAXW0];
static float g_A[PD_MAXROWS * PD_MAXW0];
static float g_scr[PD_MAXN / 4 + 4096];

static inline float f_abs(float x) { return __builtin_fabsf(x); }
static inline float f_sqrt(float x) { return __builtin_sqrtf(x); }

static inline float pd_atan2(float y, float x)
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

/* k-th smallest (0-based), reorders v */
static float pd_select(float *v, int n, int k)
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
static float pd_median(float *v, int n)
{
    if (n <= 0) return 0.0f;
    float m = pd_select(v, n, n / 2);
    if ((n & 1) == 0) {
        float m2 = v[0];
        for (int i = 1; i < n / 2; i++) if (v[i] > m2) m2 = v[i];
        m = 0.5f * (m + m2);
    }
    return m;
}

void pd_cfg_default(pd_cfg_t *c)
{
    c->min_rms = 6.0f; c->blank_max = -3.0f; c->rho_max = 0.08f;
    c->blend = 0.5f; c->good_amp = 0.4f; c->force_std = 0;
}

/* line period + sync phase from the per-column mean over all lines (every 4th sample) */
static float hsync_fit(const float *x, int n, float L0, float *out_L, float *out_ph)
{
    static float prof[256], sm[256], tmp[256];
    int nc = ((int)L0 + 3) / 4;
    float best = -1e30f, bL = L0, bph = 0.0f;
    for (int li = 0; li < 60; li++) {
        double L = (double)L0 - 0.6 + 0.02 * li;
        int nl = (int)(n / L) - 1;
        if (nl < 4) return 0.0f;
        for (int c = 0; c < nc; c++) prof[c] = 0.0f;
        for (int r = 0; r < nl; r++) {
            const float *p = x + (int)(r * L);
            for (int c = 0; c < nc; c++) prof[c] += p[4 * c];
        }
        float inv = 1.0f / (float)nl, s = 0.0f;
        for (int c = 0; c < nc; c++) prof[c] *= inv;
        /* uniform filter, 18 wide, wrap: window i-9 .. i+8 */
        for (int j = -9; j <= 8; j++) s += prof[(j + nc) % nc];
        int amin = 0; float vmin = 1e30f;
        for (int c = 0; c < nc; c++) {
            sm[c] = s * (1.0f / 18.0f);
            if (sm[c] < vmin) { vmin = sm[c]; amin = c; }
            s += prof[(c + 9) % nc] - prof[(c - 9 + nc) % nc];
            tmp[c] = sm[c];
        }
        float cst = pd_median(tmp, nc) - vmin;
        if (cst > best) { best = cst; bL = (float)L; bph = 4.0f * (float)amin; }
    }
    *out_L = bL; *out_ph = bph;
    return best;
}

static void raster(const float *x, double L, double ph, int W0, int nrows, float *out)
{
    float step = (float)(L / W0);
    for (int r = 0; r < nrows; r++) {
        double base = ph + r * L;
        int bi = (int)base;
        float bf = (float)(base - bi);
        const float *p = x + bi;
        float *o = out + r * PD_MAXW0;
        for (int c = 0; c < W0; c++) {
            float pos = bf + (float)c * step;
            int i = (int)pos;
            float f = pos - (float)i;
            o[c] = p[i] + (p[i + 1] - p[i]) * f;
        }
    }
}

int pd_decode(const int16_t *iq, uint32_t n_in, const pd_cfg_t *cfg, pd_cap_t *o)
{
    o->status = PD_SHORT; o->n_rows = 0; o->n_good = 0; o->vs_score = 0.0f; o->vs_row = 0;
    o->rho = 1.0f; o->amp = 0.0f; o->rms = 0.0f; o->blank = 0.0f; o->L = 0.0f; o->ph = 0.0f;
    o->mode_freq = 0; o->is_pal = 1; o->hi = 1.0f;
    if (n_in > PD_MAXN) n_in = PD_MAXN;
    if (n_in < 20000u) return o->status;
    int n = (int)n_in, np = n - 1;

    /* ---- per lane: DC, power, impropriety, complex product (MRC) ---- */
    float *pr = g_pr + FIR_HALF, *pi = g_pi + FIR_HALF;
    for (int k = -FIR_HALF; k < 0; k++) { pr[k] = 0.0f; pi[k] = 0.0f; }
    for (int k = np; k < np + FIR_HALF + 8; k++) { pr[k] = 0.0f; pi[k] = 0.0f; }
    for (int k = 0; k < np; k++) { pr[k] = 0.0f; pi[k] = 0.0f; }
    double pw_all = 0.0; float rho = 0.0f; int lanes = 0;
    for (int ln = 0; ln < 2; ln++) {
        const int16_t *s = iq + 2 * ln;
        int64_t si = 0, sq = 0; int nz = 0;
        for (int k = 0; k < n; k++) { int a = s[4 * k], b = s[4 * k + 1]; si += a; sq += b; nz |= a | b; }
        if (!nz) continue;
        lanes++;
        float mi = (float)((double)si / n), mq = (float)((double)sq / n);
        double pw = 0.0, zr = 0.0, zi = 0.0;
        for (int k0 = 0; k0 < n; k0 += 4096) {
            int k1 = k0 + 4096 < n ? k0 + 4096 : n;
            float a_pw = 0.0f, a_zr = 0.0f, a_zi = 0.0f;
            for (int k = k0; k < k1; k++) {
                float i0 = (float)s[4 * k] - mi, q0 = (float)s[4 * k + 1] - mq;
                a_pw += i0 * i0 + q0 * q0; a_zr += i0 * i0 - q0 * q0; a_zi += 2.0f * i0 * q0;
            }
            pw += a_pw; zr += a_zr; zi += a_zi;
        }
        for (int k = 0; k < np; k++) {
            float i0 = (float)s[4 * k] - mi, q0 = (float)s[4 * k + 1] - mq;
            float i1 = (float)s[4 * k + 4] - mi, q1 = (float)s[4 * k + 5] - mq;
            pr[k] += i1 * i0 + q1 * q0;
            pi[k] += q1 * i0 - i1 * q0;
        }
        float rr = f_sqrt((float)(zr * zr + zi * zi)) / ((float)pw + 1e-9f);
        if (rr > rho) rho = rr;
        pw_all += pw / n;
    }
    o->rho = lanes ? rho : 1.0f;
    o->rms = f_sqrt((float)pw_all);
    if (!lanes || o->rms < cfg->min_rms) { o->status = PD_WEAK; return o->status; }

    /* ---- zero-phase 3 MHz LPF on the product, then angle + amplitude ---- */
    for (int k0 = 0; k0 < np; k0 += CHUNK) {
        int m = np - k0 < CHUNK ? np - k0 : CHUNK;
        float yr[CHUNK], yi[CHUNK];
        const float *xr = pr + k0, *xi = pi + k0;
        for (int k = 0; k < m; k++) { yr[k] = FIR41[FIR_HALF] * xr[k]; yi[k] = FIR41[FIR_HALF] * xi[k]; }
        for (int j = 1; j <= FIR_HALF; j++) {
            float c = FIR41[FIR_HALF - j];
            for (int k = 0; k < m; k++) {
                yr[k] += c * (xr[k - j] + xr[k + j]);
                yi[k] += c * (xi[k - j] + xi[k + j]);
            }
        }
        for (int k = 0; k < m; k++) {
            g_d[k0 + k] = pd_atan2(yi[k], yr[k]) * RAD2MHZ;
            g_a[k0 + k] = f_sqrt(f_sqrt(yr[k] * yr[k] + yi[k] * yi[k]));
        }
    }
    /* ---- 2.066 MHz notch, forward + backward ---- */
    {
        float c = g_d[0], s2 = (NB2 - NA2) * c, s1 = (NB1 - NA1) * c + s2;
        for (int k = 0; k < np; k++) {
            float x = g_d[k], y = NB0 * x + s1;
            s1 = NB1 * x - NA1 * y + s2; s2 = NB2 * x - NA2 * y; g_d[k] = y;
        }
        c = g_d[np - 1]; s2 = (NB2 - NA2) * c; s1 = (NB1 - NA1) * c + s2;
        for (int k = np - 1; k >= 0; k--) {
            float x = g_d[k], y = NB0 * x + s1;
            s1 = NB1 * x - NA1 * y + s2; s2 = NB2 * x - NA2 * y; g_d[k] = y;
        }
    }
    g_d[np] = g_d[np - 1]; g_a[np] = g_a[np - 1];

    /* ---- standard: PAL or NTSC from the line-lag autocorrelation ---- */
    float L0 = 983.04f;
    o->is_pal = 1;
    if (cfg->force_std == 2) o->is_pal = 0;
    else if (cfg->force_std == 0) {
        double mean = 0.0;
        for (int k0 = 0; k0 < np; k0 += 4096) {
            int k1 = k0 + 4096 < np ? k0 + 4096 : np; float a = 0.0f;
            for (int k = k0; k < k1; k++) a += g_d[k];
            mean += a;
        }
        float mu = (float)(mean / np);
        double cp = 0.0, cn = 0.0;
        for (int k0 = 0; k0 < np - 983; k0 += 4096) {
            int k1 = k0 + 4096 < np - 983 ? k0 + 4096 : np - 983; float a = 0.0f, b = 0.0f;
            for (int k = k0; k < k1; k++) {
                float x = g_d[k] - mu;
                a += x * (g_d[k + 983] - mu); b += x * (g_d[k + 976] - mu);
            }
            cp += a; cn += b;
        }
        /* python compares dot over slightly different lengths; same thing in practice */
        o->is_pal = cp >= cn;
    }
    if (!o->is_pal) L0 = (float)(FS_HZ / 15734.264);

    /* ---- amplitude median (subsampled) ---- */
    int nm = 0;
    for (int k = 0; k < np; k += 8) g_scr[nm++] = g_a[k];
    float amed = pd_median(g_scr, nm);
    o->amp = amed;

    /* ---- H-sync ---- */
    float L, ph;
    float c = hsync_fit(g_a, np, L0, &L, &ph);
    if (c / (amed + 1e-9f) < 0.3f) { c = hsync_fit(g_d, np, L0, &L, &ph); o->mode_freq = 1; }
    if (c == 0.0f) return o->status;
    {
        double p = (double)ph - 36.0;
        while (p < 0.0) p += L;
        while (p >= L) p -= L;
        ph = (float)p;
    }
    int W0 = (int)(L0 + 0.5f);
    int nrows = (int)(((double)np - 2.0 - ph) / L);
    if (nrows > PD_MAXROWS) nrows = PD_MAXROWS;
    if (nrows < 8) return o->status;
    o->L = L; o->ph = ph; o->n_rows = nrows;
    raster(g_d, L, ph, W0, nrows, g_R);
    raster(g_a, L, ph, W0, nrows, g_A);

    /* ---- V-sync row: the line where the carrier is gone ---- */
    float rowamp[PD_MAXROWS], rtmp[PD_MAXROWS];
    {
        int c0 = (int)(0.12f * W0), c1 = (int)(0.95f * W0), m = c1 - c0;
        const float *src = o->mode_freq ? g_R : g_A;
        float gmin = 0.0f;
        if (o->mode_freq) {
            gmin = 1e30f;
            for (int r = 0; r < nrows; r++)
                for (int x = c0; x < c1; x++) { float v = src[r * PD_MAXW0 + x]; if (v < gmin) gmin = v; }
        }
        int rmin = 0;
        for (int r = 0; r < nrows; r++) {
            for (int x = 0; x < m; x++) g_scr[x] = src[r * PD_MAXW0 + c0 + x];
            rowamp[r] = pd_median(g_scr, m) - gmin;
            rtmp[r] = rowamp[r];
            if (rowamp[r] < rowamp[rmin]) rmin = r;
        }
        float ref = pd_median(rtmp, nrows);
        o->vs_row = rmin;
        o->vs_score = (ref - rowamp[rmin]) / (ref + 1e-9f);
        int ng = 0;
        for (int r = 0; r < nrows; r++) {
            int g = o->mode_freq ? 1 : (rowamp[r] >= cfg->good_amp * ref);
            if (o->vs_score > 0.5f && r == rmin) g = 0;
            o->good[r] = (uint8_t)g; ng += g;
        }
        o->n_good = ng;
    }

    /* ---- blank level, active picture ---- */
    {
        int b0 = (int)(6.0e-6 * FS_HZ), b1 = (int)(9.5e-6 * FS_HZ), m = 0;
        for (int r = 0; r < nrows; r++)
            for (int x = b0; x < b1; x++) g_scr[m++] = g_R[r * PD_MAXW0 + x];
        o->blank = pd_median(g_scr, m);
    }
    if (!o->mode_freq && o->blank > cfg->blank_max) { o->status = PD_NOCARRIER; return o->status; }
    {
        float x0 = (float)(10.2e-6 * FS_HZ), span = (float)(52.0e-6 * FS_HZ);
        float k = (float)W0 / L, blank = o->blank;
        static int   xi[PD_W];
        static float xf[PD_W];
        for (int i = 0; i < PD_W; i++) {
            float xs = (x0 + span * (float)i / (float)(PD_W - 1)) * k;
            if (xs > (float)(W0 - 1)) xs = (float)(W0 - 1);
            int ii = (int)xs; if (ii > W0 - 2) ii = W0 - 2;
            xi[i] = ii; xf[i] = xs - (float)ii;
        }
        static uint32_t hist[2048];
        for (int i = 0; i < 2048; i++) hist[i] = 0;
        for (int r = 0; r < nrows; r++) {
            const float *s = g_R + r * PD_MAXW0;
            float *d = o->img + r * PD_W;
            for (int i = 0; i < PD_W; i++) {
                float v = s[xi[i]] + (s[xi[i] + 1] - s[xi[i]]) * xf[i] - blank;
                d[i] = v;
                int b = (int)((v + 2.0f) * 204.8f);
                b = b < 0 ? 0 : (b > 2047 ? 2047 : b);
                hist[b]++;
            }
        }
        uint32_t tot = (uint32_t)nrows * PD_W, lim = (uint32_t)((double)tot * 0.002), acc = 0;
        int b = 2047;
        for (; b > 0; b--) { acc += hist[b]; if (acc > lim) break; }
        o->hi = (float)b / 204.8f - 2.0f;
    }
    o->status = PD_OK;
    return o->status;
}

/* ------------------------------------------------------------------------- */

void pd_field_init(pd_field_t *f)
{
    for (int i = 0; i < PD_NFMAX; i++) { f->have[i] = 0; f->row_seq[i] = 0; }
    f->nf = 312; f->is_pal = 1; f->seq = 0; f->hi = 0.0f; f->last_corr = 0.0f; f->last_off = 0;
}

#define CW (PD_W / 4)
static float g_ci[PD_MAXROWS * CW];
static float g_cf[PD_NFMAX * CW];
static float g_ei[PD_MAXROWS], g_ef[PD_NFMAX];

static void dec_row(const float *src, float *dst, float *energy)
{
    float m = 0.0f, e = 0.0f;
    for (int i = 0; i < CW; i++) { dst[i] = src[4 * i]; m += dst[i]; }
    m *= 1.0f / CW;
    for (int i = 0; i < CW; i++) { dst[i] -= m; e += dst[i] * dst[i]; }
    *energy = e;
}

int pd_field_add(pd_field_t *f, const pd_cap_t *o, const pd_cfg_t *cfg)
{
    if (o->status != PD_OK || o->rho > cfg->rho_max) return 0;
    int nf = o->is_pal ? 312 : 262;
    if (nf != f->nf) { pd_field_init(f); f->nf = nf; f->is_pal = o->is_pal; }
    int n = o->n_rows, off;
    if (n > nf) n = nf;
    if (o->vs_score > 0.5f) {
        off = (nf - (o->vs_row % nf)) % nf;
    } else {
        /* no V-sync in this capture: find the row offset by correlation with the field */
        int nhave = 0;
        for (int r = 0; r < nf; r++) nhave += f->have[r];
        if (nhave < 30) return 0;
        for (int r = 0; r < n; r++) dec_row(o->img + r * PD_W, g_ci + r * CW, &g_ei[r]);
        for (int r = 0; r < nf; r++) if (f->have[r]) dec_row(f->f + r * PD_W, g_cf + r * CW, &g_ef[r]);
        float best = -1.0f; int boff = 0;
        for (int t = 0; t < nf; t++) {
            float sab = 0.0f, saa = 0.0f, sbb = 0.0f; int cnt = 0;
            for (int r = 0; r < n; r++) {
                int fr = r + t; if (fr >= nf) fr -= nf;
                if (!f->have[fr] || !o->good[r]) continue;
                const float *a = g_ci + r * CW, *b = g_cf + fr * CW;
                float s = 0.0f;
                for (int i = 0; i < CW; i++) s += a[i] * b[i];
                sab += s; saa += g_ei[r]; sbb += g_ef[fr]; cnt++;
            }
            if (cnt < 30) continue;
            float cc = sab / f_sqrt(saa * sbb + 1e-9f);
            if (cc > best) { best = cc; boff = t; }
        }
        f->last_corr = best; f->last_off = boff;
        if (best <= 0.6f) return 0;
        off = boff;
    }
    f->seq++;
    int wrote = 0;
    float w = cfg->blend;
    for (int r = 0; r < n; r++) {
        if (!o->good[r]) continue;
        int fr = (r + off) % nf;
        const float *s = o->img + r * PD_W;
        float *d = f->f + fr * PD_W;
        if (f->have[fr] && w < 1.0f) {
            float u = 1.0f - w;
            for (int i = 0; i < PD_W; i++) d[i] = u * d[i] + w * s[i];
        } else {
            for (int i = 0; i < PD_W; i++) d[i] = s[i];
        }
        f->have[fr] = 1; f->row_seq[fr] = f->seq; wrote++;
    }
    return wrote;
}

float pd_field_white(const pd_field_t *f)
{
    static uint32_t hist[2048];
    for (int i = 0; i < 2048; i++) hist[i] = 0;
    uint32_t tot = 0;
    for (int r = 0; r < f->nf; r++) {
        if (!f->have[r]) continue;
        const float *s = f->f + r * PD_W;
        for (int i = 0; i < PD_W; i += 2) {
            int b = (int)((s[i] + 2.0f) * 204.8f);
            b = b < 0 ? 0 : (b > 2047 ? 2047 : b);
            hist[b]++;
        }
        tot += PD_W / 2;
    }
    if (!tot) return 1.0f;
    uint32_t lim = (uint32_t)((double)tot * 0.001), acc = 0;
    int b = 2047;
    for (; b > 0; b--) { acc += hist[b]; if (acc > lim) break; }
    float hi = (float)b / 204.8f - 2.0f;
    return hi < 0.2f ? 0.2f : hi;
}

static void field_vis(const pd_field_t *f, int *v0, int *rows)
{
    *v0 = f->nf == 312 ? 21 : 18;
    *rows = f->nf - 3 - *v0;
}

int pd_field_gray(const pd_field_t *f, uint8_t *dst, float lo, float hi)
{
    int v0, rows; field_vis(f, &v0, &rows);
    float k = 255.0f / (hi - lo);
    for (int r = 0; r < rows; r++) {
        const float *s = f->f + (v0 + r) * PD_W;
        for (int i = 0; i < PD_W; i++) {
            float v = f->have[v0 + r] ? (s[i] - lo) * k : 0.0f;
            dst[r * PD_W + i] = (uint8_t)(v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v));
        }
    }
    return rows;
}

void pd_field_blit(const pd_field_t *f, uint32_t *argb, int w, int h, int stride_px,
                   float lo, float hi, int box43)
{
    int v0, rows; field_vis(f, &v0, &rows);
    int ow = w, ox = 0;
    if (box43) { ow = (h * 4) / 3; if (ow > w) ow = w; ox = (w - ow) / 2; }
    float k = 255.0f / (hi - lo);
    static float line[PD_W];
    static int   sx[2048];
    static float sf[2048];
    if (ow > 2048) ow = 2048;
    for (int x = 0; x < ow; x++) {
        float p = ((float)x + 0.5f) * (float)PD_W / (float)ow - 0.5f;
        if (p < 0.0f) p = 0.0f;
        if (p > (float)(PD_W - 1)) p = (float)(PD_W - 1);
        int i = (int)p; if (i > PD_W - 2) i = PD_W - 2;
        sx[x] = i; sf[x] = p - (float)i;
    }
    for (int y = 0; y < h; y++) {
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
        if (!ha && !hb) {
            for (int x = 0; x < ow; x++) d[ox + x] = 0xff101418u;
            continue;
        }
        const float *sa = f->f + (ha ? a : b) * PD_W, *sb = f->f + (hb ? b : a) * PD_W;
        for (int i = 0; i < PD_W; i++) line[i] = (sa[i] + (sb[i] - sa[i]) * fy - lo) * k;
        for (int x = 0; x < ow; x++) {
            float v = line[sx[x]] + (line[sx[x] + 1] - line[sx[x]]) * sf[x];
            v = v < 0.0f ? 0.0f : (v > 255.0f ? 255.0f : v);
            uint32_t g = (uint32_t)v;
            d[ox + x] = 0xff000000u | (g << 16) | (g << 8) | g;
        }
    }
}
