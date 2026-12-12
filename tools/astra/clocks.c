/* SPDX-License-Identifier: AGPL-3.0-or-later
 * Offline only. Compare the real F8 parser with a hypothetical command
 * boundary before each record, independently, starting from identical state.
 * Input: one full-size bw4 command per file, without rearm.
 * Run without arguments for synthetic clocks and reader publication tests. */
#include "fpv.h"
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { MAGIC_F8 = 0xf8a55a8fu, BW4_NS = 65472, PER_MS = 15360 };
static fpv_t live, split, reference;

typedef struct {
    uint64_t last;
    unsigned rows;
    int frow;
} End;

static void observe(void *out, const fpv_row_t *row)
{
    End *end = out;
    end->last = row->t_end;
    end->frow = row->frow;
    end->rows++;
}

static void init(End *end)
{
    fpv_cfg_t cfg;
    fpv_cfg_default(&cfg);
    cfg.ph_lin = cfg.ph_hold = cfg.ph_wide = cfg.color = 1;
    cfg.post = 4;
    memset(&live, 0, sizeof live);
    fpv_init(&live, &cfg, observe, end);
}

static uint32_t word(const uint8_t *p, int i)
{
    p += 4 * i;
    return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void set_word(uint8_t *p, int i, uint32_t value)
{
    for (int b = 0; b < 4; b++) p[4*i + b] = (uint8_t)(value >> (8*b));
}

/* Insert the same known 15 ms hole two ways. In the reference the hole
 * is explicitly marked. In the trial it must be inferred from the clock. */
static int compare_gap(uint8_t *record, unsigned n, End *a, End *b)
{
    uint32_t clock = word(record, 9), skip = word(record, 2);
    const uint32_t gap = 15 * PER_MS;
    if (skip > UINT32_MAX - gap) return -1;
    reference = split = live;
    reference.user = a;
    split.user = b;
    set_word(record, 9, clock + gap / 8 * 325);
    set_word(record, 2, skip + gap);
    fpv_feed_f8rec(&reference, record, n);
    set_word(record, 2, skip);
    fpv_rec_gap(&split);
    fpv_feed_f8rec(&split, record, n);
    set_word(record, 9, clock);
    return split.epoch != reference.epoch;
}

static int replay(const char *path, unsigned chunk)
{
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return 1; }
    uint8_t record[64 + BW4_NS];
    unsigned gap_reset = 0, gap_missing = 0, gap_shift = 0, gap_changed = 0;
    unsigned count = 0, resets = 0, missing = 0, shifted = 0, changed = 0, residual = 0;
    uint32_t prev_clock = 0, prev_lag = 0;
    uint64_t payload = 0;
    End a, b;
    init(&a);
    for (;;) {
        size_t size = fread(record, 1, 64, f);
        if (!size && feof(f) && !ferror(f)) break;
        if (size != 64 || word(record, 0) != MAGIC_F8) goto invalid;
        uint32_t ns = word(record, 3), seq = word(record, 1);
        if (ns != BW4_NS || word(record, 15) || seq != count ||
            fread(record + 64, 1, ns, f) != ns) goto invalid;
        uint32_t clock = word(record, 9), lag = word(record, 7) - word(record, 10);
        a = b = (End){0};
        if (count) {
            int64_t elapsed = ((uint64_t)(clock - prev_clock) * 8 + 162) / 325;
            int64_t span = (int64_t)ns + word(record, 2) + word(record, 12) + word(record, 14);
            int64_t error = elapsed - ((int64_t)lag - prev_lag) - span;
            if (llabs(error) > PER_MS) residual++;
            End ref = {0}, trial = {0};
            int reset = compare_gap(record, ns + 64, &ref, &trial);
            if (reset < 0) goto invalid;
            if (reset) gap_reset++;
            else if (!ref.rows || !trial.rows) gap_missing++;
            else {
                if (ref.frow != trial.frow) gap_changed++;
                if (ref.last + PER_MS < trial.last || trial.last + PER_MS < ref.last) gap_shift++;
            }
            split = live;
            split.user = &b;
            fpv_rec_gap(&split);
            fpv_feed_f8rec(&split, record, ns + 64);
        }
        for (unsigned i = 0; i < ns + 64; ) {
            unsigned n = ns + 64 - i;
            if (n > chunk) n = chunk;
            fpv_feed_f8rec(&live, record + i, n);
            i += n;
        }
        if (live.rec_left || live.rec_pos || live.rec_bad) goto invalid;
        if (count) {
            if (split.epoch != live.epoch) resets++;
            else if (!a.rows || !b.rows) missing++;
            else {
                if (a.frow != b.frow) changed++;
                if (a.last + PER_MS < b.last || b.last + PER_MS < a.last) shifted++;
            }
        }
        prev_clock = clock;
        prev_lag = lag;
        payload += ns;
        count++;
    }
    if (count < 2) goto invalid;
    fclose(f);
    printf("%s payload=%" PRIu64 " splits=%u residual_gt_1ms=%u resets=%u "
           "no_rows=%u comparable=%u last_row_gt_1ms=%u last_frow_diff=%u\n",
           strrchr(path, '/') ? strrchr(path, '/') + 1 : path, payload, count-1,
           residual, resets, missing, count-1-resets-missing, shifted, changed);
    printf("  15ms resets=%u no_rows=%u comparable=%u last_row_gt_1ms=%u last_frow_diff=%u\n",
           gap_reset, gap_missing, count-1-gap_reset-gap_missing, gap_shift, gap_changed);
    return 0;
invalid:
    fprintf(stderr, "Expected complete bw4 F8 without rearm after %u complete records\n", count);
    fclose(f);
    return 1;
}

/* Count legal sequentially consistent schedules. W publishes the last bytes,
 * D publishes completion, w and d are the consumer loads. */
static int stale_tail(int done_first)
{
    int stale = 0;
    for (int W = 0; W < 3; W++) {
        for (int D = W + 1; D < 4; D++) {
            int first = 0, last = 3;
            while (first == W || first == D) first++;
            while (last == W || last == D) last--;
            int w = done_first ? last : first, d = done_first ? first : last;
            stale += w < W && d > D;
        }
    }
    return stale;
}

/* Check the assigned start time before downstream resync. Keep a locked prefix and construct the next
 * completion time from a known gap, skip, internal pause and producer lag.
 * One step is 325/8 cycles. Values are divisible by 8 for exact fixtures. */
static uint32_t bridge(uint32_t gap, uint32_t skip, uint32_t pause, unsigned stride)
{
    End end = {0};
    init(&end);
    live.locked = 1;
    live.rec_t_ok = 1;
    live.rec_tend = UINT32_MAX - 200;
    fpv_rec_gap(&live);
    uint32_t ns = 8192, lag = 2048;
    uint32_t h[16] = {MAGIC_F8, 0, skip, ns};
    h[7] = stride * (ns + lag);
    h[10] = stride * ns;
    h[9] = live.rec_tend + (gap + skip + ns + pause + lag) / 8 * 325;
    h[11] = ns / 2;
    h[12] = pause;
    uint8_t bytes[64];
    for (unsigned i = 0; i < sizeof bytes; i++)
        bytes[i] = (uint8_t)(h[i/4] >> (8 * (i%4)));
    for (unsigned i = 0; i < sizeof bytes; i++) fpv_feed_f8rec(&live, bytes+i, 1);
    return (uint32_t)live.in_count;
}

int main(int argc, char **argv)
{
    if (argc == 1) {
        const unsigned gap = 15 * PER_MS;
        unsigned clean = bridge(gap, 0, 0, 1);
        unsigned skip = bridge(gap, 4096, 0, 1);
        unsigned pause = bridge(gap, 0, 6 * PER_MS, 1);
        unsigned wide = bridge(gap, 0, 0, 2);
        printf("gap steps expected=%u actual=%u skip_extra=%d pause_extra=%d bw5_extra=%d "
               "stale_schedules=%d/6 done_first=%d/6\n", gap, clean,
               (int)skip-(int)gap-4096, (int)pause-(int)gap, (int)wide-(int)gap,
               stale_tail(0), stale_tail(1));
        /* Diagnostic extras quantify current behaviour, not golden values. */
        return clean != gap || stale_tail(0) != 1 || stale_tail(1) != 0;
    }
    int status = 0;
    for (int i = 1; i < argc; i++) status |= replay(argv[i], 1024);
    return status;
}
