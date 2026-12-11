/*
 * mod_sdr_view — Companion live RF Spectrum / Waterfall / Analog Video overlay
 * and hardware button launcher for ODJI Analog SDR on DJI Goggles N3.
 *
 * Works alongside mod_analog_menu.so and mod_display_hook.so with ZERO hook
 * collision:
 *   - NEVER overwrites odji_display_hook_set_pre_push (reserved for analog-menu).
 *   - Discovers exact 1920x1080 ARGB8888 dmabuf surfaces via /proc/self/maps
 *     (same safety check as analog-menu v0.3.0) and blits /data/local/tmp/odji/sdr-canvas.bin
 *     (640x360 live RF spectrum + waterfall + Raceband scanner + FM baseband scope
 *     produced by s2_sdr_daemon) when ANALOG/SCAN mode is active and analog-on is absent.
 *   - Restores original pixels cleanly whenever switching back to DIGITAL mode
 *     or when analog-on opens.
 *   - Reads raw /dev/input/event0 & event3 for a hardware long-press BACK (>1.2 s)
 *     shortcut that toggles /data/local/tmp/odji/analog-on directly from the goggles.
 *
 * License: MIT. Original code for OpenDJI.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <unistd.h>
#include <fcntl.h>
#include <time.h>
#include <pthread.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <dlfcn.h>

#include "../../api.h"

#define SV_FRAME_W      1920
#define SV_FRAME_H      1080
#define SV_FRAME_BYTES  ((size_t)SV_FRAME_W * SV_FRAME_H * 4u)
#define SV_MAX_SURF     8

#define SV_CANVAS_MAGIC 0x5244534fu /* "OSDR" */
#define SV_CANVAS_W     640u
#define SV_CANVAS_H     360u

#ifndef SV_DIR
#define SV_DIR          "/data/local/tmp/odji"
#endif
#define SV_CANVAS_PATH  SV_DIR "/sdr-canvas.bin"
#define SV_ANALOG_ON    SV_DIR "/analog-on"
#define SV_DISABLE_FLAG SV_DIR "/sdr-view-off"
#define SV_LOG_PATH     SV_DIR "/sdr-view.log"
/* v0.2: the daemon keeps the canvas in RAM (/dev is tmpfs); the file on /data is the old place */
#define SV_CANVAS_DEV   "/dev/odji/sdr-canvas.bin"
#define SV_STATS_PATH   SV_DIR "/sdr-view.stats"
#define SV_ROWS_MAGIC   0x524f5753u   /* hdr.reserved[4]: reserved[2] = field id << 16 | rows done; copy only new rows */

typedef struct {
    uint32_t magic;
    uint32_t w;
    uint32_t h;
    uint32_t seq;
    uint32_t mode;        /* 0=digital, 1=analog, 2=scanning */
    uint32_t freq_mhz;
    int32_t  signal_db;
    uint32_t ant_sel;
    uint32_t hsync_score;
    uint32_t reserved[7];
} sv_canvas_hdr_t;

/* Pure 2x centered upscale blit (640x360 -> 1280x720 at x=320, y=180) into 1920x1080 ARGB.
 * Also exported for host unit testing. */
void sv_blit_2x_centered(uint32_t *dst_fb, int dst_w, int dst_h,
                         const uint32_t *src_px, int src_w, int src_h)
{
    /* PH: integer 3x fullscreen (640x360 -> 1920x1080), no border */
    int k = 3;
    if (!dst_fb || !src_px || dst_w < src_w * k || dst_h < src_h * k) return;
    int ox = (dst_w - src_w * k) / 2;
    int oy = (dst_h - src_h * k) / 2;
    for (int y = 0; y < src_h; y++) {
        const uint32_t *srow = src_px + (size_t)y * (size_t)src_w;
        uint32_t *d0 = dst_fb + (size_t)(oy + y * k) * (size_t)dst_w + ox;
        for (int x = 0; x < src_w; x++) {
            uint32_t p = srow[x];
            d0[x * 3] = p; d0[x * 3 + 1] = p; d0[x * 3 + 2] = p;
        }
        d0 = dst_fb + (size_t)(oy + y * k) * (size_t)dst_w + ox;
        for (int r = 1; r < k; r++) {
            uint32_t *dr = d0 + (size_t)r * (size_t)dst_w;
            for (int x = 0; x < src_w * k; x++) dr[x] = d0[x];
        }
    }
}

/* Same 3x copy, only the canvas rows [y0, y1). */
void sv_blit_rows(uint32_t *dst_fb, int dst_w, int dst_h,
                  const uint32_t *src_px, int src_w, int src_h, int y0, int y1)
{
    int k = 3;
    if (!dst_fb || !src_px || dst_w < src_w * k || dst_h < src_h * k) return;
    if (y0 < 0) y0 = 0;
    if (y1 > src_h) y1 = src_h;
    int ox = (dst_w - src_w * k) / 2;
    int oy = (dst_h - src_h * k) / 2;
    /* the screen buffer is slow memory (not cached): make the wide row in a cached buffer, then only write
     * (3 straight copies); never read the screen buffer back */
    static uint32_t wide[2048 * 3];
    if (src_w > 2048) return;
    for (int y = y0; y < y1; y++) {
        const uint32_t *srow = src_px + (size_t)y * (size_t)src_w;
        for (int x = 0; x < src_w; x++) {
            uint32_t p = srow[x];
            wide[x * 3] = p; wide[x * 3 + 1] = p; wide[x * 3 + 2] = p;
        }
        uint32_t *d0 = dst_fb + (size_t)(oy + y * k) * (size_t)dst_w + ox;
        for (int r = 0; r < k; r++) memcpy(d0 + (size_t)r * (size_t)dst_w, wide, (size_t)src_w * k * 4u);
    }
}

int sv_validate_canvas(const sv_canvas_hdr_t *h, size_t file_size)
{
    if (!h || h->magic != SV_CANVAS_MAGIC) return 0;
    if (h->w != SV_CANVAS_W || h->h != SV_CANVAS_H) return 0;
    size_t need = sizeof(*h) + (size_t)h->w * (size_t)h->h * 4u;
    return file_size >= need ? 1 : 0;
}

#ifndef ODJI_SDR_VIEW_TEST

static volatile int g_run = 0;
static pthread_t g_worker;
static uint32_t *g_surfs[SV_MAX_SURF];
static int g_nsurf = 0;
static int (*g_repush)(void) = NULL;

static struct {
    sv_canvas_hdr_t hdr;
    uint32_t pixels[SV_CANVAS_W * SV_CANVAS_H];
} g_canvas;

static void sv_log(const char *fmt, ...)
{
    FILE *f = fopen(SV_LOG_PATH, "a");
    if (!f) return;
    va_list ap;
    va_start(ap, fmt);
    fprintf(f, "[sdr-view] ");
    vfprintf(f, fmt, ap);
    fputc('\n', f);
    va_end(ap);
    fclose(f);
}

static long sv_now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000000L + ts.tv_nsec / 1000L;
}
static long sv_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000L + ts.tv_nsec / 1000000L;
}

static int sv_file_exists(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0;
}

/* Discover exact 1920x1080 rw-s dmabuf mappings (matches analog-menu v0.3.0 safety rule) */
static int sv_find_surfaces(void)
{
    FILE *f = fopen("/proc/self/maps", "r");
    if (!f) return 0;
    g_nsurf = 0;
    char line[512];
    while (fgets(line, sizeof line, f) && g_nsurf < SV_MAX_SURF) {
        if (!strstr(line, "dmabuf") && !strstr(line, "ion") && !strstr(line, "gralloc"))
            continue;
        unsigned long lo = 0, hi = 0;
        char perms[8] = {0};
        if (sscanf(line, "%lx-%lx %7s", &lo, &hi, perms) != 3) continue;
        if (perms[0] != 'r' || perms[1] != 'w') continue;
        size_t sz = (size_t)(hi - lo);
        if (sz != SV_FRAME_BYTES) continue; /* exact 1920x1080x4 only! */
        g_surfs[g_nsurf++] = (uint32_t *)(uintptr_t)lo;
    }
    fclose(f);
    return g_nsurf;
}

static int sv_read_canvas(void)
{
    int fd = open(SV_CANVAS_PATH, O_RDONLY);
    if (fd < 0) return -1;
    size_t got = 0;
    size_t need = sizeof(g_canvas);
    uint8_t *dst = (uint8_t *)&g_canvas;
    while (got < need) {
        ssize_t n = read(fd, dst + got, need - got);
        if (n <= 0) break;
        got += (size_t)n;
    }
    close(fd);
    if (!sv_validate_canvas(&g_canvas.hdr, got)) return -1;
    return 0;
}

/* Shared canvas (daemon fpvd): the daemon draws straight into a shared mapping of sdr-canvas.bin.
 * hdr.reserved[0] is its commit counter: 0 = old daemon (file rewritten for each frame, use read()),
 * odd = the daemon is drawing, even = frame complete.  No file read and no copy for each frame. */
typedef struct {
    sv_canvas_hdr_t hdr;
    uint32_t pixels[SV_CANVAS_W * SV_CANVAS_H];
} sv_canvas_t;
static const volatile sv_canvas_t *g_map = NULL;
static ino_t g_map_ino = 0;
static dev_t g_map_dev = 0;

static void sv_map_close(void)
{
    if (g_map) munmap((void *)(uintptr_t)g_map, sizeof(sv_canvas_t));
    g_map = NULL; g_map_ino = 0; g_map_dev = 0;
}

/* (re)map the canvas file if it is a new file.  Returns 1 when a shared canvas is mapped. */
static int sv_map_check(void)
{
    struct stat st;
    const char *path = SV_CANVAS_DEV;
    if (stat(path, &st) != 0 || (size_t)st.st_size < sizeof(sv_canvas_t)) {
        path = SV_CANVAS_PATH;
        if (stat(path, &st) != 0 || (size_t)st.st_size < sizeof(sv_canvas_t)) { sv_map_close(); return 0; }
    }
    if (g_map && st.st_ino == g_map_ino && st.st_dev == g_map_dev) return g_map->hdr.reserved[0] != 0u;
    sv_map_close();
    int fd = open(path, O_RDONLY);
    if (fd < 0) return 0;
    void *p = mmap(NULL, sizeof(sv_canvas_t), PROT_READ, MAP_SHARED, fd, 0);
    close(fd);
    if (p == MAP_FAILED) return 0;
    g_map = (const volatile sv_canvas_t *)p; g_map_ino = st.st_ino; g_map_dev = st.st_dev;
    sv_log("canvas: %s", path);
    return g_map->hdr.reserved[0] != 0u;
}

/* Minimal raw Linux input_event struct for long-press BACK (>1.2 s) toggle of analog-on */
struct sv_input_event {
    long tv_sec;
    long tv_usec;
    uint16_t type;
    uint16_t code;
    int32_t value;
};

static void sv_poll_back_longpress(int *fds, int nfds, long *down_ms, int *triggered)
{
    for (int i = 0; i < nfds; i++) {
        if (fds[i] < 0) continue;
        struct sv_input_event ev;
        while (read(fds[i], &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
            if (ev.type != 1u) continue; /* EV_KEY */
            /* N3 BACK button reports KEY_ESC (1) or KEY_BACK (158) */
            if (ev.code == 1u || ev.code == 158u) {
                if (ev.value == 1) {
                    *down_ms = sv_now_ms();
                    *triggered = 0;
                } else if (ev.value == 0) {
                    *down_ms = 0;
                    *triggered = 0;
                }
            }
        }
    }
    if (*down_ms > 0 && !*triggered && (sv_now_ms() - *down_ms) >= 1200L) {
        *triggered = 1;
        if (sv_file_exists(SV_ANALOG_ON)) {
            unlink(SV_ANALOG_ON);
            sv_log("long-press BACK -> closed analog-on");
        } else {
            int fd = open(SV_ANALOG_ON, O_WRONLY | O_CREAT | O_TRUNC, 0666);
            if (fd >= 0) close(fd);
            sv_log("long-press BACK -> opened analog-on");
        }
    }
}

static void *sv_worker_main(void *arg)
{
    (void)arg;
    sleep(3); /* allow dji_glasses + display-hook to settle */
    g_repush = (int (*)(void))dlsym(RTLD_DEFAULT, "odji_display_hook_repush");
    int ns = sv_find_surfaces();
    sv_log("online: surfaces=%d repush=%p", ns, (void *)g_repush);

    int evfds[2];
    evfds[0] = open("/dev/input/event0", O_RDONLY | O_NONBLOCK);
    evfds[1] = open("/dev/input/event3", O_RDONLY | O_NONBLOCK);
    long back_down = 0;
    int back_trig = 0;
    /* PH: 4 ms tick.  Shared canvas: draw as soon as the daemon commits a frame (and at least each 100 ms,
     * the UI can paint over the surface).  Old daemon: read the file each 100 ms as before. */
    int shared = 0, paused = 0;
    uint32_t last_commit = 0, last_fy = 0, last_y = 0;
    long st_t = 0, st_n = 0, st_rows = 0, st_blit = 0, st_blit_max = 0, st_push = 0, st_age = 0, st_age_n = 0, st_age_max = 0;
    long t_flags = 0, t_map = 0, t_draw = 0, t_scan = 0;

    while (g_run) {
        long now = sv_now_ms();
        if (now - t_flags >= 60) {
            t_flags = now;
            sv_poll_back_longpress(evfds, 2, &back_down, &back_trig);
            paused = sv_file_exists(SV_DISABLE_FLAG) || sv_file_exists(SV_ANALOG_ON);
        }
        if (paused) { usleep(60000); continue; }
        if (g_nsurf == 0 && now - t_scan >= 2000) { t_scan = now; sv_find_surfaces(); }
        if (now - t_map >= 250) { t_map = now; shared = sv_map_check(); }

        if (g_nsurf > 0 && shared && g_map) {
            uint32_t c = g_map->hdr.reserved[0];
            int rows_mode = g_map->hdr.reserved[4] == SV_ROWS_MAGIC;
            if (rows_mode) {
                /* v0.2: the daemon publishes bands of rows while the field comes in.  Copy only the new rows:
                 * same field -> [last_y, y); new field -> the tail of the last one [last_y, 360) and [0, y). */
                uint32_t fy = g_map->hdr.reserved[2];
                uint32_t fid = fy >> 16, y = fy & 0xffffu;
                if (y > SV_CANVAS_H) y = SV_CANVAS_H;
                int full = now - t_draw >= 100;               /* the UI can paint over the surface: all rows now and then */
                if (fy != last_fy || full) {
                    sv_canvas_hdr_t h;
                    memcpy(&h, (const void *)&g_map->hdr, sizeof h);
                    if (sv_validate_canvas(&h, sizeof(sv_canvas_t)) && (h.mode == 1u || h.mode == 2u)) {
                        long t0 = sv_now_us();
                        int a0 = 0, a1 = 0, b0 = 0, b1 = 0;
                        uint32_t lfid = last_fy >> 16;
                        if (!full && fid == lfid && y >= last_y) { a0 = (int)last_y; a1 = (int)y; }
                        else if (!full && fid == ((lfid + 1u) & 0xffffu)) { a0 = (int)last_y; a1 = SV_CANVAS_H; b0 = 0; b1 = (int)y; }
                        else { a0 = 0; a1 = SV_CANVAS_H; }
                        for (int i = 0; i < g_nsurf; i++) {
                            if (a1 > a0) sv_blit_rows(g_surfs[i], SV_FRAME_W, SV_FRAME_H, (const uint32_t *)g_map->pixels,
                                                      (int)SV_CANVAS_W, (int)SV_CANVAS_H, a0, a1);
                            if (b1 > b0) sv_blit_rows(g_surfs[i], SV_FRAME_W, SV_FRAME_H, (const uint32_t *)g_map->pixels,
                                                      (int)SV_CANVAS_W, (int)SV_CANVAS_H, b0, b1);
                        }
                        long t1 = sv_now_us();
                        if (g_repush) g_repush();
                        long t2 = sv_now_us();
                        st_n++; st_rows += (a1 - a0) + (b1 - b0); st_blit += t1 - t0; st_push += t2 - t1;
                        if (t1 - t0 > st_blit_max) st_blit_max = t1 - t0;
                        uint32_t age = (uint32_t)t2 - h.reserved[1];
                        if (age < 1000000u) { st_age += age; st_age_n++; if ((long)age > st_age_max) st_age_max = age; }
                        last_fy = fy; last_y = y; t_draw = now;
                    }
                }
            } else
            if (!(c & 1u) && (c != last_commit || now - t_draw >= 100)) {
                sv_canvas_hdr_t h;
                memcpy(&h, (const void *)&g_map->hdr, sizeof h);
                if (sv_validate_canvas(&h, sizeof(sv_canvas_t)) && (h.mode == 1u || h.mode == 2u)) {
                    for (int i = 0; i < g_nsurf; i++) {
                        sv_blit_2x_centered(g_surfs[i], SV_FRAME_W, SV_FRAME_H,
                                            (const uint32_t *)g_map->pixels, (int)SV_CANVAS_W, (int)SV_CANVAS_H);
                    }
                    if (g_repush) g_repush();
                }
                last_commit = c; t_draw = now;
            }
            if (now - st_t >= 2000) {                      /* small stats file, rewritten (it does not grow) */
                FILE *sf = fopen(SV_STATS_PATH, "w");
                if (sf) {
                    fprintf(sf, "surfaces=%d copies=%ld rows=%ld copy_us=%ld/%ld push_us=%ld age_us=%ld/%ld per_s=%ld\n",
                            g_nsurf, st_n, st_rows, st_n ? st_blit / st_n : 0, st_blit_max, st_n ? st_push / st_n : 0,
                            st_age_n ? st_age / st_age_n : 0, st_age_max, st_n * 1000 / (now - st_t));
                    fclose(sf);
                }
                st_t = now; st_n = 0; st_rows = 0; st_blit = 0; st_blit_max = 0; st_push = 0; st_age = 0; st_age_n = 0; st_age_max = 0;
            }
        } else if (g_nsurf > 0 && !shared && now - t_draw >= 100) {
            t_draw = now;
            if (sv_read_canvas() == 0 && (g_canvas.hdr.mode == 1u || g_canvas.hdr.mode == 2u)) {
                for (int i = 0; i < g_nsurf; i++) {
                    sv_blit_2x_centered(g_surfs[i], SV_FRAME_W, SV_FRAME_H,
                                        g_canvas.pixels, (int)SV_CANVAS_W, (int)SV_CANVAS_H);
                }
                if (g_repush) g_repush();
            }
        }
        usleep(shared && g_map && g_map->hdr.reserved[4] == SV_ROWS_MAGIC ? 2000 : 4000);
    }
    sv_map_close();
    if (evfds[0] >= 0) close(evfds[0]);
    if (evfds[1] >= 0) close(evfds[1]);
    return NULL;
}

static int sv_is_ui(void)
{
    char comm[32] = {0};
    FILE *f = fopen("/proc/self/comm", "r");
    if (!f) return 0;
    if (!fgets(comm, sizeof comm, f)) comm[0] = 0;
    fclose(f);
    return strstr(comm, "dji_glasses") != NULL;
}

static int sv_init(void)
{
    if (!sv_is_ui()) return 0;
    g_run = 1;
    if (pthread_create(&g_worker, NULL, sv_worker_main, NULL) != 0) {
        g_run = 0;
        return -1;
    }
    return 0;
}

static void sv_exit(void)
{
    if (g_run) {
        g_run = 0;
        pthread_join(g_worker, NULL);
    }
}

static const odji_mod_t g_mod = {
    .name        = "sdr-view",
    .version     = "0.1.0",
    .api_version = ODJI_MOD_API_VERSION,
    .init        = sv_init,
    .exit        = sv_exit,
    .register_menu = NULL,
};

ODJI_MOD_API_EXPORT const odji_mod_t *odji_mod_entry(void)
{
    return &g_mod;
}

#endif /* ODJI_SDR_VIEW_TEST */
