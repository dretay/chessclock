#ifdef KIDS_JPEG
#include "art.h"
#include "src/libs/tjpgd/tjpgd.h"
#include <stdlib.h>

typedef struct {
    uint32_t *dest;
    int stride;
    const uint8_t *src;
    size_t left;
} Art;

static size_t read_data(JDEC *jd, uint8_t *buf, size_t n) {
    Art *a = jd->device;
    if (n > a->left) n = a->left;
    if (buf) memcpy(buf, a->src, n);
    a->src += n;
    a->left -= n;
    return n;
}

static int draw_tile(JDEC *jd, void *pixels, JRECT *area) {
    Art *a = jd->device;
    const uint8_t *p = pixels;  // LVGL's TJpgDec produces BGR triples
    for (int y = area->top; y <= area->bottom; y++) {
        uint32_t *row = a->dest + y * a->stride;
        for (int x = area->left; x <= area->right; x++, p += 3)
            row[x] = (p[2] << 16) | (p[1] << 8) | p[0];
    }
    return 1;
}

int kids_decode(uint32_t *dest, int stride, int w, int h, const uint8_t *src, int size) {
    if (!dest || !src || size <= 0 || stride < w) return -1;
    Art art = { dest, stride, src, (size_t)size };
    JDEC jd;
    void *pool = malloc(8192);
    if (!pool) return -1;
    int ok = jd_prepare(&jd, read_data, pool, 8192, &art) == JDR_OK &&
             jd.width == w && jd.height == h && jd_decomp(&jd, draw_tile, 0) == JDR_OK;
    free(pool);
    return ok ? 0 : -1;
}
#endif
