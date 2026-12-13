/* Host unit test for mod_sdr_view (header validation + 2x centered blit geometry). */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <assert.h>

#define ODJI_SDR_VIEW_TEST
#include "sdr_view.c"

void sv_blit_rows(uint32_t *dst_fb, int dst_w, int dst_h, const uint32_t *src_px, int src_w, int src_h, int y0, int y1);
int main(void)
{
    sv_canvas_hdr_t h;
    memset(&h, 0, sizeof h);
    h.magic = SV_CANVAS_MAGIC;
    h.w = SV_CANVAS_W;
    h.h = SV_CANVAS_H;
    h.mode = 1;
    size_t full_sz = sizeof(h) + (size_t)SV_CANVAS_W * SV_CANVAS_H * 4u;
    assert(sv_validate_canvas(&h, full_sz) == 1);
    assert(sv_validate_canvas(&h, full_sz - 4) == 0);
    h.magic = 0x12345678u;
    assert(sv_validate_canvas(&h, full_sz) == 0);

    uint32_t *fb = calloc((size_t)SV_FRAME_W * SV_FRAME_H, 4u);
    uint32_t *src = calloc((size_t)SV_CANVAS_W * SV_CANVAS_H, 4u);
    assert(fb && src);
    src[0] = 0xff112233u;
    src[SV_CANVAS_W * SV_CANVAS_H - 1] = 0xffaabbccu;

    sv_blit_2x_centered(fb, SV_FRAME_W, SV_FRAME_H, src, (int)SV_CANVAS_W, (int)SV_CANVAS_H);
    /* 3x full screen (640x360 -> 1920x1080, no border): each pixel is a 3x3 block */
    for (int dy = 0; dy < 3; dy++) for (int dx = 0; dx < 3; dx++) {
        assert(fb[dy * SV_FRAME_W + dx] == 0xff112233u);
        assert(fb[(1077 + dy) * SV_FRAME_W + 1917 + dx] == 0xffaabbccu);
    }
    assert(fb[3] == 0u);
    /* v0.2: copying the rows in bands gives the same frame as one full copy */
    {
        uint32_t *fb2 = calloc((size_t)SV_FRAME_W * SV_FRAME_H, 4u);
        assert(fb2);
        for (int i = 0; i < (int)(SV_CANVAS_W * SV_CANVAS_H); i++) src[i] = 0xff000000u | (uint32_t)(i * 2654435761u >> 8);
        sv_blit_2x_centered(fb, SV_FRAME_W, SV_FRAME_H, src, (int)SV_CANVAS_W, (int)SV_CANVAS_H);
        for (int y = 0; y < (int)SV_CANVAS_H; y += 13)
            sv_blit_rows(fb2, SV_FRAME_W, SV_FRAME_H, src, (int)SV_CANVAS_W, (int)SV_CANVAS_H, y, y + 13);
        assert(memcmp(fb, fb2, (size_t)SV_FRAME_W * SV_FRAME_H * 4u) == 0);
        free(fb2);
    }
    memset(fb, 0, (size_t)SV_FRAME_W * SV_FRAME_H * 4u);


    free(src);
    free(fb);
    printf("sdr-view host test: PASS\n");
    return 0;
}
