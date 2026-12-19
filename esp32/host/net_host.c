/* The network, on this Mac: kp_http_get reads pages kept in a folder (NET_PAGES: each by the SHA-1 of its URL, as
 * host/record.py keeps them), else fetches them with curl if NET=1, else there's no network. */
#include <CommonCrypto/CommonDigest.h>
#include <curl/curl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit_port.h"
#include "release.h"

typedef struct { char *p; size_t n; } body_t;
static bool keep(void *to, const uint8_t *d, size_t n)
{
    body_t *b = to; b->p = realloc(b->p, b->n + n + 1);
    memcpy(b->p + b->n, d, n); b->n += n; b->p[b->n] = 0; return true;
}
typedef struct { http_got got; void *to; } sink_t;
static size_t on_body(char *d, size_t a, size_t n, void *to) { sink_t *s = to; return s->got(s->to, (const uint8_t *)d, a * n) ? a * n : 0; }
bool http_stream(const char *url, const char *user_agent, http_got got, void *to, char *err, int err_size)
{
    sink_t s = { got, to };
    CURL *c = curl_easy_init();
    curl_easy_setopt(c, CURLOPT_URL, url); curl_easy_setopt(c, CURLOPT_USERAGENT, user_agent); curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 1L);
    curl_easy_setopt(c, CURLOPT_FAILONERROR, 1L); curl_easy_setopt(c, CURLOPT_TIMEOUT, 300L); curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, on_body); curl_easy_setopt(c, CURLOPT_WRITEDATA, &s);
    const CURLcode r = curl_easy_perform(c); curl_easy_cleanup(c);
    if (r) snprintf(err, (size_t)err_size, "%s", curl_easy_strerror(r));
    return r == CURLE_OK;
}
char *kp_http_get(const char *url, const char *user_agent, size_t *len, char *err, int err_size)
{
    body_t b = { 0 };
    if (len) *len = 0;
    const char *dir = getenv("NET_PAGES");
    if (dir) {
        unsigned char h[20]; CC_SHA1(url, (CC_LONG)strlen(url), h);
        char path[1200]; int o = snprintf(path, sizeof path, "%s/", dir);
        for (int i = 0; i < 20; i++) o += snprintf(path + o, sizeof path - (size_t)o, "%02x", h[i]);
        FILE *f = fopen(path, "rb");
        if (!f) { snprintf(err, (size_t)err_size, "no page for %s", url); return NULL; }
        fseek(f, 0, SEEK_END); b.n = (size_t)ftell(f); rewind(f);
        b.p = malloc(b.n + 1); b.n = fread(b.p, 1, b.n, f); b.p[b.n] = 0; fclose(f);
    } else if (getenv("NET")) {
        if (!http_stream(url, user_agent, keep, &b, err, err_size)) { free(b.p); return NULL; }
    } else { snprintf(err, (size_t)err_size, "no network"); return NULL; }
    if (len) *len = b.n;
    return b.p;
}
