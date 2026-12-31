// Shared by both hosts: a border around text that was drawn as one color with coverage in its alpha.
#ifndef BOBS_OUTLINE_H
#define BOBS_OUTLINE_H
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#define OUTLINE_MAX 24u

// Straight-alpha BGRA. `px` needs `r` empty pixels on every side for the border to fit. rgba is 0xRRGGBBAA.
static void text_outline(uint8_t *px, int w, int h, uint32_t r, uint32_t rgba) {
    uint32_t la = rgba & 255;
    if (!r || !la || w <= 0 || h <= 0) return;
    if (r > OUTLINE_MAX) r = OUTLINE_MAX;
    uint8_t *a = malloc((size_t)w * (size_t)h); int span[2 * OUTLINE_MAX + 1], ir = (int)r;
    if (!a) return;
    for (size_t i = 0; i < (size_t)w * (size_t)h; i++) a[i] = px[i * 4 + 3];
    for (int dy = -ir; dy <= ir; dy++) { int x = ir; while (x * x + dy * dy > ir * ir + ir) x--; span[dy + ir] = x; }
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        uint8_t *d = px + ((size_t)y * (size_t)w + (size_t)x) * 4, most = 0;
        if (d[3] == 255) continue;
        for (int dy = -ir; dy <= ir && most < 255; dy++) {
            int yy = y + dy, x0 = x - span[dy + ir], x1 = x + span[dy + ir];
            if (yy < 0 || yy >= h) continue;
            if (x0 < 0) x0 = 0;
            if (x1 >= w) x1 = w - 1;
            for (const uint8_t *s = a + (size_t)yy * (size_t)w + x0, *e = a + (size_t)yy * (size_t)w + x1; s <= e; s++) if (*s > most) most = *s;
        }
        if (!most) continue;
        // The letters lie over the border.
        uint32_t top = d[3], low = most * la / 255 * (255 - top) / 255, all = top + low;
        if (!all) continue;
        const uint8_t line[3] = { (uint8_t)(rgba >> 8), (uint8_t)(rgba >> 16), (uint8_t)(rgba >> 24) };
        for (int k = 0; k < 3; k++) d[k] = (uint8_t)((d[k] * top + line[k] * low) / all);
        d[3] = (uint8_t)all;
    }
    free(a);
}
#endif
