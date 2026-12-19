#include "assets.h"
#include "kit_port.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "miniz.h"                                      /* (the chip's ROM has its inflate) */
static bool inflate_to(void *d, size_t n, const void *s, size_t m)
{
    tinfl_decompressor *t = malloc(sizeof *t);          /* (11 KB: not on the stack) */
    if (!t) return false;
    tinfl_init(t);
    size_t in = m, out = n;
    const tinfl_status r = tinfl_decompress(t, s, &in, d, d, &out, TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_COMPUTE_ADLER32 | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
    free(t);
    return r == TINFL_STATUS_DONE && out == n;
}
#include "jpeg_decoder.h"
static bool unjpeg(void *d, size_t n, const void *s, size_t m)
{
    esp_jpeg_image_cfg_t c = { .indata = (uint8_t *)s, .indata_size = (uint32_t)m, .outbuf = d, .outbuf_size = (uint32_t)n, .out_format = JPEG_IMAGE_FORMAT_RGB888 };
    esp_jpeg_image_output_t out;
    return esp_jpeg_decode(&c, &out) == ESP_OK && (size_t)out.width * out.height * 3 == n;
}
#else
#include <jpeglib.h>
#include <zlib.h>
static bool unjpeg(void *d, size_t n, const void *s, size_t m)
{
    struct jpeg_decompress_struct j; struct jpeg_error_mgr e;       /* (a damaged one ends the program: this is the check) */
    j.err = jpeg_std_error(&e); jpeg_create_decompress(&j);
    jpeg_mem_src(&j, s, (unsigned long)m); jpeg_read_header(&j, TRUE); j.out_color_space = JCS_RGB; jpeg_start_decompress(&j);
    const size_t row = (size_t)j.output_width * 3;
    const bool ok = row * j.output_height == n;
    while (ok && j.output_scanline < j.output_height) { JSAMPROW r = (uint8_t *)d + row * j.output_scanline; jpeg_read_scanlines(&j, &r, 1); }
    jpeg_abort_decompress(&j); jpeg_destroy_decompress(&j);
    return ok;
}
static bool inflate_to(void *d, size_t n, const void *s, size_t m)
{
    uLongf out = n;
    return uncompress(d, &out, s, m) == Z_OK && out == n;
}
#endif

static const asset_header_t *all;

void assets_init(const void *at, size_t room)
{
    const asset_header_t *h = at;
    all = h && !memcmp(h->magic, "ASF2", 4) && h->size <= room && h->count <= 1024 ? h : NULL;
    if (!all) printf("assets: none in flash (tools/flash.sh writes them): no scenes, no pictures on the Apps page\n");
}
static const asset_entry_t *find(const char *name)
{
    for (uint32_t i = 0; all && i < all->count; i++) {
        const asset_entry_t *e = &all->entries[i];
        if (!strncmp(e->name, name, sizeof e->name) && e->offset <= all->size && e->packed <= all->size - e->offset) return e;
    }
    return NULL;
}
void assets_id(char out[65])
{
    out[0] = 0;
    for (int i = 0; all && i < 32; i++) snprintf(out + 2 * i, 3, "%02x", all->id[i]);
}
bool assets_have(const char *name) { return find(name) != NULL; }
void *assets_load(const char *name, size_t *size)
{
    if (size) *size = 0;
    const asset_entry_t *e = find(name);
    void *p = e ? malloc(e->size) : NULL;
    if (!p) return NULL;
    if (!(e->how == ASSET_JPEG ? unjpeg : inflate_to)(p, e->size, (const uint8_t *)all + e->offset, e->packed)) { printf("assets: %s is damaged\n", name); free(p); return NULL; }
    if (size) *size = e->size;
    return p;
}

/* ---- for the kit (kit/kit_port.h) */
void *kp_asset_load(const char *name, size_t *size) { return assets_load(name, size); }
const void *kp_asset(const char *name, size_t *size)
{
    static struct { char name[40]; void *p; size_t n; } kept[8];
    if (size) *size = 0;
    for (int i = 0; i < 8; i++) {
        if (!kept[i].p) {
            kept[i].p = assets_load(name, &kept[i].n);
            if (!kept[i].p) { printf("assets: no %s\n", name); return NULL; }
            snprintf(kept[i].name, sizeof kept[i].name, "%s", name);
        }
        if (!strcmp(kept[i].name, name)) { if (size) *size = kept[i].n; return kept[i].p; }
    }
    return NULL;
}
