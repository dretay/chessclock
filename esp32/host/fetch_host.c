/* The fetchers (apps/countdown/c/fetch.c) by themselves: fetch TYPE APP_DIR OUT_DIR, into files as the Python's. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fetch.h"
#include "kit_port.h"

static const char *out, *app_dir;
static char *slurp(const char *dir, const char *name, size_t *len)
{
    char path[1200]; snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); const size_t n = (size_t)ftell(f); rewind(f);
    char *b = malloc(n + 1); b[fread(b, 1, n, f)] = 0; fclose(f);
    if (len) *len = n;
    return b;
}
char *cdf_load(const char *name) { return slurp(out, name, NULL); }
bool cdf_save(const char *name, const char *text, size_t len)
{
    char path[1200]; snprintf(path, sizeof path, "%s/%s", out, name);
    FILE *f = fopen(path, "wb"); if (!f) return false;
    const bool ok = fwrite(text, 1, len, f) == len; fclose(f); return ok;
}
void cdf_keep(void) {}
const void *cdf_sea(size_t *size) { static char *b; static size_t n; if (!b) b = slurp(app_dir, "map/sea.bin", &n); *size = n; return b; }
void cdf_pause(double secs) { if (getenv("NET")) kp_sleep(secs); }

int main(int argc, char **argv)
{
    if (argc < 4) return 2;
    app_dir = argv[2]; out = argv[3];
    char *t = slurp(app_dir, "app.json", NULL); double next = 0;
    cdf_plan("", k_json_parse(t), NULL);
    const int r = cdf_fetch(argv[1], &next);
    printf("status %d, next %.0f\n", r, next);
    return r;
}
