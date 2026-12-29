/* kit: words in DejaVu Sans (kit/fonts/dejavu.c), measured and placed as Pillow's basic layout does on the board:
 * whole-pixel advances (FreeType's hinted ones), the old 'kern' table's kerning as Pillow has it (see kern64), the ascent
 * and descent rounded up. */
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "third_party/stb_truetype.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

extern const unsigned char kit_font_regular[], kit_font_bold[];

struct kfont { const stbtt_fontinfo *info; float scale; int size, asc, desc, a_top; bool bold; };

static stbtt_fontinfo faces[2];
static bool faces_ok[2];
#define FONTS 64                                 /* (a finer page's too: k_text's bigger ones) */
static struct kfont fonts[FONTS];
static int nfonts;

kfont *k_font(int size, bool bold)
{
    for (int i = 0; i < nfonts; i++) if (fonts[i].size == size && fonts[i].bold == bold) return &fonts[i];
    if (!faces_ok[bold]) {
        const unsigned char *data = bold ? kit_font_bold : kit_font_regular;
        stbtt_InitFont(&faces[bold], data, stbtt_GetFontOffsetForIndex(data, 0));
        faces_ok[bold] = true;
    }
    struct kfont *f = nfonts < FONTS ? &fonts[nfonts++] : &fonts[FONTS - 1];
    f->info = &faces[bold]; f->size = size; f->bold = bold;
    f->scale = stbtt_ScaleForMappingEmToPixels(f->info, (float)size);
    int asc, desc, gap;
    stbtt_GetFontVMetrics(f->info, &asc, &desc, &gap);
    f->asc = (int)ceilf(asc * f->scale); f->desc = (int)ceilf(-desc * f->scale);
    return f;
}

int k_ascent(const kfont *f) { return f->asc; }

/* the next character of UTF-8 text (0 at the end) */
static int next_char(const char **s)
{
    const unsigned char *p = (const unsigned char *)*s;
    int c = *p;
    if (!c) return 0;
    int n = c < 0x80 ? 1 : c < 0xE0 ? 2 : c < 0xF0 ? 3 : 4;
    if (n > 1) { c &= 0x3F >> (n - 1); for (int i = 1; i < n && p[i]; i++) c = c << 6 | (p[i] & 0x3F); }
    *s += n;
    return c;
}

static int advance(const kfont *f, int glyph)                 /* (as FreeType: in 64ths first, then whole pixels, halves up) */
{
    int adv, lsb; stbtt_GetGlyphHMetrics(f->info, glyph, &adv, &lsb);
    return (int)floorf((lroundf(adv * f->scale * 64) + 32) / 64.0f);
}
/* Pillow's basic layout (the board's Pillow 11, and 13 on the Mac) rounds a pair's kerning to whole pixels and then adds
   that number as 64ths of a pixel (its units mixed up): a word measures a 64th shorter for each kerned pair, and its
   letters are drawn where they'd be without kerning. So here: kerning in 64ths, in the measure only. */
static int kern64(const kfont *f, int a, int b)
{
    if (!a || !b) return 0;
    /* as FreeType's FT_Get_Kerning (FT_KERNING_DEFAULT): in 64ths, scaled down below 25 px (so hinting doesn't bend
       small words), then to whole pixels, halves up */
    int units = stbtt_GetGlyphKernAdvance(f->info, a, b);
    if (!units) return 0;
    int upm = (int)lroundf(f->size / f->scale);                  /* (units per em) */
    int64_t xs = ((int64_t)f->size * 64 * 65536 + upm / 2) / upm;   /* (FreeType's x_scale: 16.16, from 26.6 / units) */
    int64_t p = (int64_t)units * xs, v = (p + (p < 0 ? -32768 : 32768)) / 65536;   /* (FT_MulFix: 26.6) */
    if (f->size < 25) { int64_t q = v * f->size; v = (q + (q < 0 ? -12 : 12)) / 25; }   /* (FT_MulDiv) */
    return (int)((v + 32) >> 6);
}

float k_textlength(const kfont *f, const char *s)
{
    int w = 0, k = 0, prev = 0, c;
    while ((c = next_char(&s))) {
        int g = stbtt_FindGlyphIndex(f->info, c);
        k += kern64(f, prev, g); w += advance(f, g);
        prev = g;
    }
    return (float)w + k / 64.0f;
}

static void blend(kimg *im, int x, int y, uint32_t c, int cov)
{
    y -= im->oy;                                                  /* (a strip: its own rows) */
    if (x < 0 || y < 0 || x >= im->w || y >= im->h || !cov) return;
    if (im->px) { uint32_t *p = &im->px[(size_t)y * im->stride + x]; *p = cov >= 255 ? c : k_mix(*p, c, cov / 255.0f); }
    else { uint8_t *p = &im->a[(size_t)y * im->stride + x]; *p = (uint8_t)(*p + ((int)(c & 255) - *p) * cov / 255); }
}

void k_text(kimg *im, float x, float y, const char *s, const kfont *f, uint32_t c, const char *anchor)
{
    if (im->s > 0 && im->s != 1) {                       /* (a finer picture: the font that much bigger, in its place) */
        kimg p = *im; p.s = 0;
        k_text(&p, x * im->s, y * im->s, s, k_font((int)lroundf(f->size * im->s), f->bold), c, anchor); return;
    }
    char h = anchor && anchor[0] ? anchor[0] : 'l', v = anchor && anchor[1] ? anchor[1] : 'a';
    if (h == 'm') x -= k_textlength(f, s) / 2;
    else if (h == 'r') x -= k_textlength(f, s);
    float base = v == 's' ? y : v == 'm' ? y + (f->asc - f->desc) / 2.0f : v == 'd' ? y - f->desc : y + f->asc;
    if (v == 't') {                                      /* (top: the top of the tallest glyph's ink at y) */
        int top = 0, c; const char *q = s;
        while ((c = next_char(&q))) {
            int x0, y0, x1, y1;
            stbtt_GetGlyphBitmapBox(f->info, stbtt_FindGlyphIndex(f->info, c), f->scale, f->scale, &x0, &y0, &x1, &y1);
            if (x1 > x0 && y0 < top) top = y0;
        }
        base = y - top;
    }
    int pen = (int)lroundf(x), by = (int)lroundf(base), ch;
    static unsigned char buf[160 * 160];                 /* (a glyph up to 160 px: the chess clock's digits and pieces) */
    while ((ch = next_char(&s))) {
        int g = stbtt_FindGlyphIndex(f->info, ch);                /* (no kerning in where letters go: see kern64) */
        int x0, y0, x1, y1;
        stbtt_GetGlyphBitmapBox(f->info, g, f->scale, f->scale, &x0, &y0, &x1, &y1);
        int w = x1 - x0, hh = y1 - y0;
        if (w > 0 && hh > 0 && w * hh <= (int)sizeof buf) {
            stbtt_MakeGlyphBitmap(f->info, buf, w, hh, w, f->scale, f->scale, g);
            for (int j = 0; j < hh; j++) for (int i = 0; i < w; i++) blend(im, pen + x0 + i, by + y0 + j, c, buf[j * w + i]);
        }
        pen += advance(f, g);
    }
}

void k_text_lines(kimg *im, float x, float y, char lines[][96], int n, const kfont *f, uint32_t c, int spacing)
{
    /* (Pillow's multiline_text: lines the height of an "A" plus spacing apart, the block centred on y) */
    int x0, y0, x1, y1, g = stbtt_FindGlyphIndex(f->info, 'A');
    stbtt_GetGlyphBitmapBox(f->info, g, f->scale, f->scale, &x0, &y0, &x1, &y1);
    float pitch = f->asc + y1 + spacing;                         /* (the A's bottom, from the top of the line: asc + its baseline offset) */
    float top = y - (n - 1) * pitch / 2;
    for (int i = 0; i < n; i++) k_text(im, x, top + i * pitch, lines[i], f, c, "mm");
}

int k_wrap(const char *text, const kfont *f, float width, char lines[][96], int max)
{
    int n = 0; char line[96] = "", word[96];
    const char *p = text;
    for (;;) {
        while (*p == ' ') p++;
        if (!*p) break;
        int k = 0;
        while (*p && *p != ' ' && k < 95) word[k++] = *p++;
        word[k] = 0;
        char t[200];
        if (line[0]) { strcpy(t, line); strcat(t, " "); strcat(t, word); } else strcpy(t, word);
        if (line[0] && k_textlength(f, t) > width) {
            if (n < max) strcpy(lines[n], line);
            n++; strcpy(line, word);
        } else { strncpy(line, t, 95); line[95] = 0; }
    }
    if (line[0]) { if (n < max) strcpy(lines[n], line); n++; }
    return n < max ? n : max;
}
