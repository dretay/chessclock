#include "release.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "assets.h"
#include "kit.h"
#include "kit_port.h"
#include "monocypher-ed25519.h"

#define AGENT "licheepi-app-catalog"
#define SECTOR 4096
#define WHY(...) why(err, err_size, __VA_ARGS__)
static bool why(char *err, int err_size, const char *fmt, ...)      /* always false */
{
    va_list a; va_start(a, fmt); vsnprintf(err, (size_t)err_size, fmt, a); va_end(a);
    return false;
}

/* ---- signed statements */
typedef struct { char id[33], version[33], kind[17], board[33]; long long size; uint8_t sha512[64], key[8]; } statement_t;

static int nibble(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static bool unhex(const char *s, uint8_t *out, size_t n)         /* exactly n bytes of it, then not hex */
{
    for (size_t i = 0; i < n; i++) {
        const int a = nibble(s[2 * i]), b = a < 0 ? -1 : nibble(s[2 * i + 1]);
        if (b < 0) return false;
        out[i] = (uint8_t)(a << 4 | b);
    }
    return nibble(s[2 * n]) < 0;
}
static bool trusted(const uint8_t sig[64], const uint8_t key[8], const char *text, size_t n)
{
    for (const char *p = release_keys(); p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
        uint8_t pub[32];
        if (unhex(p, pub, 32) && !memcmp(pub, key, 8) && !crypto_ed25519_check(sig, pub, (const uint8_t *)text, n)) return true;
    }
    return false;
}
/* a statement, its signature good: nothing in it is believed (or kept) before that */
static bool statement(const char *text, size_t len, statement_t *st, char *err, int err_size)
{
    memset(st, 0, sizeof *st);
    if (len > 4096 || strlen(text) != len || strncmp(text, "licheepi-module 1\n", 18)) return WHY("not a signed statement");
    const char *s = strstr(text, "\nsig "); uint8_t sig[64];
    if (!s || !unhex(s + 5, sig, 64) || strcmp(s + 5 + 128, "\n")) return WHY("no signature");
    const char *k = strstr(text, "\nkey ");
    if (!k || k > s || !unhex(k + 5, st->key, 8)) return WHY("no signing key");
    if (!trusted(sig, st->key, text, (size_t)(s + 1 - text))) return WHY("not signed by a key trusted here");
    int have = 0;
    for (const char *p = text; p <= s; p = strchr(p, '\n') + 1) {
        const int n = (int)strcspn(p, "\n"); char line[200];
        if (n >= (int)sizeof line) continue;
        snprintf(line, sizeof line, "%.*s", n, p);
#define FIELD(name, to) if (!strncmp(line, name " ", sizeof name) && strlen(line + sizeof name) < sizeof to) strcpy(to, line + sizeof name)
        FIELD("id", st->id); else FIELD("version", st->version); else FIELD("kind", st->kind); else FIELD("board", st->board);
        else if (!strncmp(line, "size ", 5)) { st->size = strtoll(line + 5, NULL, 10); have |= 1; }
        else if (!strncmp(line, "sha512 ", 7) && unhex(line + 7, st->sha512, 64)) have |= 2;
    }
    return have == 3 || WHY("a line is missing from the statement");
}

int release_compare(const char *a, const char *b)
{
    while (*a || *b) {
        char *ea, *eb; const long x = strtol(a, &ea, 10), y = strtol(b, &eb, 10);
        if (x != y) return x < y ? -1 : 1;
        if (ea == a && eb == b) return strcmp(a, b);             /* (not numbers) */
        a = *ea == '.' ? ea + 1 : ea; b = *eb == '.' ? eb + 1 : eb;
    }
    return 0;
}

/* ---- the catalog */
static bool text(const kjson *o, const char *key, char *out, size_t cap)
{
    const char *s = k_json_str(k_json_get(o, key), "");
    return *s && strlen(s) < cap && snprintf(out, cap, "%s", s) > 0;
}
static kjson *signed_catalog(const char *url, char **text_out, char *err, int err_size)    /* NULL: why in err */
{
    char sig_url[420]; size_t n = 0, m = 0; statement_t st; kjson *j = NULL;
    snprintf(sig_url, sizeof sig_url, "%s.sig", url);
    char *cat = kp_http_get(url, AGENT, &n, err, err_size), *sig = cat ? kp_http_get(sig_url, AGENT, &m, err, err_size) : NULL;
    if (sig && statement(sig, m, &st, err, err_size)) {
        uint8_t h[64]; crypto_sha512(h, (const uint8_t *)cat, n);
        if (strcmp(st.id, "catalog") || (long long)n != st.size || memcmp(h, st.sha512, 64)) WHY("the catalog isn't the one that was signed");
        else if (!(j = k_json_parse(cat))) WHY("the catalog is damaged");
    }
    free(sig);
    if (j) *text_out = cat; else free(cat);
    return j;
}
bool release_find(const char *url, const char *board, release_t *r, char *err, int err_size)
{
    char *cat; bool ok = false;
    memset(r, 0, sizeof *r);
    kjson *j = signed_catalog(url, &cat, err, err_size);
    if (!j) return false;
    const kjson *b = k_json_get(k_json_get(j, "bases"), board);
    if (!b) WHY("nothing's been published for this board yet");
    else if (!text(b, "version", r->version, sizeof r->version) || !text(b, "url", r->url, sizeof r->url) || !text(b, "sig", r->sig, sizeof r->sig)) WHY("the catalog's entry is incomplete");
    else { r->size = (long long)k_json_num(k_json_get(b, "size"), 0); ok = true; }
    k_json_free(j); free(cat);
    return ok;
}
bool release_pack(const char *catalog_url, const char *id, char *url, int url_size, long long *size, char *err, int err_size)
{
    char *cat; bool ok = false;
    kjson *j = signed_catalog(catalog_url, &cat, err, err_size);
    if (!j) return false;
    const kjson *p = k_json_get(k_json_get(j, "pictures"), id);
    if (!p) WHY("these pictures haven't been published yet");
    else if (!text(p, "url", url, (size_t)url_size)) WHY("the catalog's entry is incomplete");
    else { *size = (long long)k_json_num(k_json_get(p, "size"), 0); ok = true; }
    k_json_free(j); free(cat);
    return ok;
}

/* ---- the firmware */
typedef struct { crypto_sha512_ctx hash; long long size, done; void (*percent)(int); int shown; uint8_t first[SECTOR], sector[SECTOR]; bool broken; } load_t;

static void progress(load_t *l)
{
    const int p = (int)(l->done * 100 / (l->size ? l->size : 1));
    if (p != l->shown && l->percent) l->percent(l->shown = p);
}
static bool to_slot(void *to, const uint8_t *data, size_t n)
{
    load_t *l = to;
    if (l->done + (long long)n > l->size) return false;
    if (!slot_write(data, n)) { l->broken = true; return false; }
    crypto_sha512_update(&l->hash, data, n); l->done += (long long)n;
    progress(l);
    return true;
}
bool release_install(const release_t *r, const char *board, void (*percent)(int), char *err, int err_size)
{
    size_t n; statement_t st;
    char *sig = kp_http_get(r->sig, AGENT, &n, err, err_size);
    if (!sig) return false;
    const bool good = statement(sig, n, &st, err, err_size);
    free(sig);
    if (!good) return false;
    if (strcmp(st.id, "base") || strcmp(st.kind, "base") || strcmp(st.board, board)) return WHY("it's for another board (%s)", st.board);
    if (strcmp(st.version, r->version)) return WHY("it's version %s, not %s", st.version, r->version);
    load_t *l = calloc(1, sizeof *l);
    if (!l) return WHY("no memory");
    l->size = st.size; l->percent = percent; l->shown = -1; crypto_sha512_init(&l->hash);
    bool ok = st.size > 0 && slot_begin((size_t)st.size);
    if (!ok) WHY("it doesn't fit");
    else {
        ok = http_stream(r->url, AGENT, to_slot, l, err, err_size);
        uint8_t h[64]; crypto_sha512_final(&l->hash, h);
        if (l->broken) ok = WHY("couldn't write it to flash");
        else if (ok && (l->done != l->size || memcmp(h, st.sha512, 64))) ok = WHY("what came isn't what was signed");
        if (!ok) slot_abort();
        else if (!slot_end()) ok = WHY("the new firmware isn't good");
    }
    free(l);
    return ok;
}

/* ---- the pictures: a sector at a time, the first (with the id) kept back till the rest is there and right */
static bool flush(load_t *l, size_t n)                   /* the sector that ends at done: n bytes of it */
{
    const size_t at = (size_t)l->done - n;
    memset(l->sector + n, 0xFF, SECTOR - n);
    if (at) return pics_write(at, l->sector, SECTOR);
    memcpy(l->first, l->sector, SECTOR);                 /* (and what's in flash made invalid, before the rest is) */
    memset(l->sector, 0, SECTOR);
    return pics_write(0, l->sector, SECTOR);
}
static bool to_pics(void *to, const uint8_t *data, size_t n)
{
    load_t *l = to;
    if (l->done + (long long)n > l->size) return false;
    while (n) {
        const size_t in = (size_t)(l->done % SECTOR), k = n < SECTOR - in ? n : SECTOR - in;
        memcpy(l->sector + in, data, k);
        /* (the hash is of all but the id) */
        for (size_t i = 0; i < k;) {
            const size_t at = (size_t)l->done + i, id = offsetof(asset_header_t, id);
            const size_t end = at < id ? id : at < id + 32 ? id + 32 : (size_t)l->done + k, m = (end < (size_t)l->done + k ? end : (size_t)l->done + k) - at;
            if (at < id || at >= id + 32) crypto_sha512_update(&l->hash, data + i, m);
            i += m;
        }
        l->done += (long long)k; data += k; n -= k;
        if (l->done % SECTOR == 0 && !flush(l, SECTOR)) { l->broken = true; return false; }
    }
    progress(l);
    return true;
}
bool release_pictures(const char *id, const char *url, long long size, void (*percent)(int), char *err, int err_size)
{
    uint8_t want[32], h[64];
    if (!unhex(id, want, 32) || size < SECTOR || size > (long long)pics_room()) return WHY("the pictures don't fit");
    load_t *l = calloc(1, sizeof *l);
    if (!l) return WHY("no memory");
    l->size = size; l->percent = percent; l->shown = -1; crypto_sha512_init(&l->hash);
    bool ok = http_stream(url, AGENT, to_pics, l, err, err_size);
    if (ok && l->done == size && size % SECTOR) l->broken = !flush(l, (size_t)(size % SECTOR));
    crypto_sha512_final(&l->hash, h);
    if (l->broken) ok = WHY("couldn't write them to flash");
    else if (ok && (l->done != size || memcmp(h, want, 32) || memcmp(l->first + offsetof(asset_header_t, id), want, 32))) ok = WHY("what came isn't right");
    if (ok && !pics_write(0, l->first, SECTOR)) ok = WHY("couldn't write them to flash");
    free(l);
    return ok;
}
