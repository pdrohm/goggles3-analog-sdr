/* Host test of the shared canvas protocol (daemon fpvd <-> mod sdr-view).  Run: sh test_shared.sh
 * A writer process draws frames the way the daemon does (commit counter odd while it draws).
 * The reader uses the code of the mod.  Checks: no torn frame, delay from commit to seen, old-daemon fallback. */
#include <assert.h>
#include <signal.h>
#include <sys/wait.h>
#include "sdr_view.c"

static double now_ms(void){ struct timespec t; clock_gettime(CLOCK_MONOTONIC,&t); return t.tv_sec*1e3+t.tv_nsec/1e6; }
static void hdr_init(sv_canvas_hdr_t *h){ memset(h,0,sizeof *h); h->magic=SV_CANVAS_MAGIC; h->w=SV_CANVAS_W; h->h=SV_CANVAS_H; h->mode=1; }

int main(void)
{
    enum { NF = 300 };
    unlink(SV_CANVAS_PATH);
    assert(sv_map_check() == 0);                       /* no file: not shared */
    /* old daemon: whole file written, reserved[0] = 0 -> read() path */
    { static sv_canvas_t c; hdr_init(&c.hdr); c.hdr.seq = 7; FILE *f = fopen(SV_CANVAS_PATH, "wb"); fwrite(&c, sizeof c, 1, f); fclose(f);
      assert(sv_map_check() == 0); assert(sv_read_canvas() == 0 && g_canvas.hdr.seq == 7); }
    unlink(SV_CANVAS_PATH);
    int fd = open(SV_CANVAS_PATH, O_RDWR | O_CREAT, 0644); assert(fd >= 0);
    assert(ftruncate(fd, sizeof(sv_canvas_t)) == 0);
    volatile sv_canvas_t *w = mmap(NULL, sizeof(sv_canvas_t), PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0); assert(w != MAP_FAILED);
    pid_t pid = fork();
    if (pid == 0) {                                    /* writer = daemon */
        usleep(100000);
        for (uint32_t f = 1; f <= NF; f++) {
            w->hdr.reserved[0] |= 1u; __sync_synchronize();
            sv_canvas_hdr_t h; hdr_init(&h); h.seq = f; h.reserved[0] = w->hdr.reserved[0];
            memcpy((void *)&w->hdr, &h, sizeof h);
            for (uint32_t i = 0; i < SV_CANVAS_W * SV_CANVAS_H; i++) w->pixels[i] = 0xff000000u | f;
            struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
            w->hdr.reserved[1] = (uint32_t)(t.tv_sec * 1000000LL + t.tv_nsec / 1000);   /* commit time, test only */
            w->hdr.reserved[0]++; __sync_synchronize();
            usleep(3000 + (f % 5) * 2000);             /* 3 to 11 ms between frames */
        }
        _exit(0);
    }
    /* reader = mod */
    static uint32_t copy[SV_CANVAS_W * SV_CANVAS_H];
    uint32_t last = 0; int seen = 0, torn = 0, shared = 0; double dsum = 0, dmax = 0, t_end = now_ms() + 6000, t_map = 0;
    while (now_ms() < t_end && last < (uint32_t)NF * 2) {
        double now = now_ms();
        if (now - t_map >= 250) { t_map = now; shared = sv_map_check(); }
        if (shared && g_map) {
            uint32_t c = g_map->hdr.reserved[0];
            if (!(c & 1u) && c != last) {
                memcpy(copy, (const void *)g_map->pixels, sizeof copy);          /* = the blit */
                struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
                uint32_t us = (uint32_t)(t.tv_sec * 1000000LL + t.tv_nsec / 1000);
                if (g_map->hdr.reserved[0] == c) {                                 /* the daemon did not start a new frame */
                    for (uint32_t i = 1; i < SV_CANVAS_W * SV_CANVAS_H; i++) if (copy[i] != copy[0]) { torn++; break; }
                    double d = (double)(uint32_t)(us - g_map->hdr.reserved[1]) / 1000.0; dsum += d; if (d > dmax) dmax = d;
                    seen++;
                }
                last = c;
            }
        }
        usleep(4000);
    }
    int st; waitpid(pid, &st, 0);
    printf("shared canvas: frames written %d, seen %d, torn %d, delay commit->seen mean %.1f ms max %.1f ms\n", NF, seen, torn, seen ? dsum / seen : 0.0, dmax);
    assert(seen > NF / 2 && torn == 0);
    /* daemon restarts with the old file protocol (new inode): reader must leave the shared mode */
    { static sv_canvas_t c; hdr_init(&c.hdr); c.hdr.seq = 9; FILE *f = fopen(SV_CANVAS_PATH ".tmp", "wb"); fwrite(&c, sizeof c, 1, f); fclose(f);
      rename(SV_CANVAS_PATH ".tmp", SV_CANVAS_PATH); assert(sv_map_check() == 0); assert(sv_read_canvas() == 0 && g_canvas.hdr.seq == 9); }
    sv_map_close(); unlink(SV_CANVAS_PATH);
    printf("PASS\n");
    return 0;
}
