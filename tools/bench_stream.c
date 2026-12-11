/* bench_stream.c -- time cvbs_stream_feed alone (no-op line callback) on a .ph file.
 * usage: bench_stream in.ph [reps] [fs_hz]
 * Prints the best ns/sample over reps passes and a checksum of all luma so two builds can be compared. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "cvbs_stream.h"
#include "stream_ph.h"

static uint64_t g_sum, g_lines;
static void on_line(void *ctx, int row, int field, const uint8_t *luma, uint64_t sync_index, uint32_t flags)
{
    (void)ctx; (void)row; (void)field; (void)sync_index; (void)flags;
    g_sum += luma[0] + luma[320] + luma[639];
    g_lines++;
}

static uint64_t now_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: %s in.ph [reps] [fs_hz]\n", argv[0]); return 1; }
    int reps = argc > 2 ? atoi(argv[2]) : 5;
    uint32_t fs = argc > 3 ? (uint32_t)strtoul(argv[3], 0, 10) : 15360000u;
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    uint8_t *buf = malloc((size_t)sz);
    if (!buf || fread(buf, 1, (size_t)sz, f) != (size_t)sz) { fprintf(stderr, "read failed\n"); return 1; }
    fclose(f);

    static cvbs_stream_t st;
    uint64_t best = UINT64_MAX, samples = 0;
    for (int r = 0; r < reps; r++) {
        g_sum = 0; g_lines = 0; samples = 0;
        cvbs_stream_init(&st, fs, on_line, 0);
        uint64_t t0 = now_ns();
        for (long off = 0; off + (long)sizeof(ph_hdr_t) <= sz;) {
            ph_hdr_t h;
            memcpy(&h, buf + off, sizeof h);
            if (h.magic != PH_MAGIC) { fprintf(stderr, "bad magic at %ld\n", off); return 1; }
            cvbs_stream_feed(&st, (const int8_t *)(buf + off + sizeof h), h.n, h.sample_index);
            samples += h.n;
            off += (long)sizeof h + (long)h.n;
        }
        uint64_t dt = now_ns() - t0;
        if (dt < best) best = dt;
    }
    printf("%s: %llu samples, %llu lines, best %.3f ns/sample (%.1fx real time), checksum %llu\n", argv[1],
           (unsigned long long)samples, (unsigned long long)g_lines, (double)best / (double)samples,
           (1e9 / (double)fs) / ((double)best / (double)samples), (unsigned long long)g_sum);
    return 0;
}
