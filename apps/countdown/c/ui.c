/* See ui.h. */
#include "ui.h"
#include <stdio.h>
#include <string.h>
#include "vacfx.h"

int ui_u8len(const char *s) { const unsigned char c = (unsigned char)*s; return c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1; }

int ui_sid(const char *font, const char *s, int n)
{
    char key[200]; snprintf(key, sizeof key, "%s|%.*s", font, n < 0 ? (int)strlen(s) : n, s);
    return vfx_ui_find(key);
}

/* the pieces of s (whole if pre-drawn, else a character at a time), drawn at x if draw; its width */
static int pieces(const char *font, const char *s, int x, int base, int color, int alpha, bool fallback, bool draw)
{
    int k = ui_sid(font, s, -1);
    if (k >= 0) { if (draw) vfx_ui_text(k, x, base, color, alpha); return vfx_ui_metric(k, 4); }
    const int x0 = x;
    for (; *s; s += ui_u8len(s)) {
        k = ui_sid(font, s, ui_u8len(s));
        if (k < 0 && fallback) k = ui_sid(font, "?", -1);
        if (draw) vfx_ui_text(k, x, base, color, alpha);
        x += vfx_ui_metric(k, 4);
    }
    return x - x0;
}
int ui_width(const char *font, const char *s, bool fallback) { return pieces(font, s, 0, 0, 0, 0, fallback, false); }
static int put(const char *font, const char *s, int x, int base, int color, int align, int alpha, bool fallback)
{
    const int w = ui_width(font, s, fallback);
    x = align == AR ? x - w : align == AM ? x - w / 2 : x;
    pieces(font, s, x, base, color, alpha, fallback, true);
    return w;
}
int ui_text(const char *font, const char *s, int x, int base, int color, int align, int alpha) { return put(font, s, x, base, color, align, alpha, false); }
int ui_draw(const char *font, const char *s, int x, int base, int color, int align) { return put(font, s, x, base, color, align, 255, true); }

static size_t trimmed(const char *s, size_t n, const char *trim) { while (n && strchr(trim, s[n - 1])) n--; return n; }
void ui_fit(const char *font, const char *s, int w, char *out, size_t cap, const char *trim)
{
    snprintf(out, cap, "%s", s);
    if (ui_width(font, out, true) <= w) return;
    if (!trim) trim = "";
    char tmp[300];
    size_t n = strlen(out);
    for (;;) {                                                     /* (Python: while s and width(s + "...") > w) */
        snprintf(tmp, sizeof tmp, "%.*s...", (int)trimmed(out, n, trim), out);
        if (!n || ui_width(font, tmp, true) <= w) break;
        n--;
        while (n && ((unsigned char)out[n] & 0xC0) == 0x80) n--;   /* (a character, not a byte) */
        out[n] = 0;
    }
    n = trimmed(out, n, *trim ? trim : " ");
    snprintf(tmp, sizeof tmp, "%.*s...", (int)n, out); snprintf(out, cap, "%s", tmp);
}

void ui_plain(const char *s, char *out, size_t cap)
{
    static const char LATIN1[] = "AAAAAA CEEEEIIII NOOOOO OUUUUY  aaaaaa ceeeeiiii nooooo ouuuuy y";   /* U+00C0..U+00FF */
    size_t o = 0;
    while (*s && o + 4 < cap) {
        const unsigned char *u = (const unsigned char *)s; int n = ui_u8len(s); unsigned cp = u[0];
        if (n == 2 && u[1]) cp = ((u[0] & 0x1Fu) << 6) | (u[1] & 0x3Fu);
        else if (n == 3 && u[1] && u[2]) cp = ((u[0] & 0x0Fu) << 12) | ((u[1] & 0x3Fu) << 6) | (u[2] & 0x3Fu);
        const char *rep = NULL; char one[2] = { 0, 0 };
        if (cp >= 32 && cp < 127) { one[0] = (char)cp; rep = one; }
        else if (cp == 0x2018 || cp == 0x2019) rep = "'";
        else if (cp == 0x201C || cp == 0x201D) rep = "\"";
        else if (cp == 0x2013 || cp == 0x2014) rep = "-";
        else if (cp == 0x2026) rep = "...";
        else if (cp == 0xA0) rep = " ";
        else if (cp == 0xB0 || cp == 0x2032 || cp == 0xB7) { memcpy(out + o, s, (size_t)n); o += (size_t)n; }   /* (the fonts have these) */
        else if (cp >= 0xC0 && cp <= 0xFF && LATIN1[cp - 0xC0] != ' ') { one[0] = LATIN1[cp - 0xC0]; rep = one; }
        if (rep) { size_t L = strlen(rep); if (o + L < cap) { memcpy(out + o, rep, L); o += L; } }
        s += n;
    }
    out[o] = 0;
}
