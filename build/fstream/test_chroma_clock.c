/* SPDX-License-Identifier: AGPL-3.0-or-later
 * The same line shifted by whole ring turns must give the same colour.
 * Seed sample positions directly so hours of decoder time take milliseconds. */
#include "fpv.h"
#include <assert.h>
#include <stdio.h>

static fpv_t s;

static fpv_row_t pending(double sample)
{
    fpv_row_t r = {0};
    r.c_t0 = sample * 8.0;
    r.c_pend = 1;
    r.c_epoch = s.ch_epoch;
    return r;
}

static void check_line(double sample)
{
    /* Use the same ring slots and fractional phase early in the stream. */
    uint64_t turn = (uint64_t)sample / FPV_CRING;
    double local = sample - (double)(turn * FPV_CRING);
    fpv_row_t ref = pending(local), r = pending(sample);
    s.ch_base = 0;
    s.ch_count = (uint64_t)local + 256;
    assert(fpv_row_color(&s, &ref) == 1);
    s.ch_count = (uint64_t)sample + 256;
    assert(fpv_row_color(&s, &r) == 1);
    assert(r.has_c && !r.c_pend);
    assert(r.br == ref.br && r.bi == ref.bi && r.bump == ref.bump);
    for (int i = 0; i < FPV_CW; i++) {
        assert(r.cr[i] == ref.cr[i]);
        assert(r.ci[i] == ref.ci[i]);
        assert(r.cx[i] == ref.cx[i]);
    }
}

int main(void)
{
    for (int i = 0; i < FPV_CRING; i++) {
        s.c_r[i] = (float)(i % 53);
        s.c_i[i] = (float)(i % 47);
        s.c_x[i] = (float)(i % 41);
        s.c_d[i] = (float)(i % 37);
    }
    const uint64_t boundary = 1ULL << 31;
    const unsigned seconds[] = {0, 1118, 1119, 3600, 7200};
    for (int async = 0; async <= 1; async++) {
        s.cfg.ch_async = async;
        for (unsigned i = 0; i < sizeof seconds / sizeof seconds[0]; i++)
            check_line(seconds[i] * 1920000.0 + 1024);
        for (int i = -128; i <= 128; i++) {
            check_line((double)boundary + i + 0.125);
            check_line(2.0 * boundary + i + 0.625);
        }

        /* Availability and reset checks still depend on absolute time. */
        fpv_row_t r = pending(boundary);
        s.ch_count = boundary + 32;
        assert(fpv_row_color(&s, &r) == -1 && r.c_pend);
        s.ch_count += FPV_CRING;
        assert(fpv_row_color(&s, &r) == 0 && !r.c_pend);
        r = pending(boundary);
        s.ch_count = boundary + 256;
        s.ch_base = boundary + 16;
        assert(fpv_row_color(&s, &r) == 0 && !r.c_pend);
        r = pending(boundary + 32);
        r.c_epoch++;
        assert(fpv_row_color(&s, &r) == -1 && r.c_pend);
        s.ch_epoch += 2;
        assert(fpv_row_color(&s, &r) == 0 && !r.c_pend);
    }
    puts("Chroma clock: PASS");
    return 0;
}
