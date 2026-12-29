/* Updates (main/release.c) on this Mac, the flash two files:
 *   update find CATALOG_URL BOARD              what it has for it
 *   update install CATALOG_URL BOARD DIR ID    DIR/slot.bin, and DIR/pics.bin: the pictures with that id (an app's pack,
 *                                              build-v3/assets_id.h), over what's there (CUT=N: the power goes after N sectors)
 *   update valid PICS                          whether the pictures in that file would be used, and their id
 *   update band CUE [preview]                  the advertisement, in hex
 * KEYS: the trusted keys' file. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "assets.h"
#include "band.h"
#include "release.h"

#define SLOT 0x380000
#define PICS 0x870000
static const char *dir; static FILE *slot, *pics; static size_t slot_size, slot_at; static int sectors, cut = -1;
static char *slurp(const char *path, size_t *n)
{
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); const size_t len = (size_t)ftell(f); rewind(f);
    char *b = malloc(len + 1); b[fread(b, 1, len, f)] = 0; fclose(f);
    if (n) *n = len;
    return b;
}
static FILE *in_dir(const char *name, const char *mode) { char p[1200]; snprintf(p, sizeof p, "%s/%s", dir, name); return fopen(p, mode); }
const char *release_keys(void) { static char *k; if (!k) k = slurp(getenv("KEYS"), NULL); return k ? k : ""; }
bool slot_begin(size_t size) { slot_size = size; slot_at = 0; return size <= SLOT && (slot = in_dir("slot.part", "wb")); }
bool slot_write(const void *d, size_t n) { slot_at += n; return fwrite(d, 1, n, slot) == n; }
bool slot_end(void) { fclose(slot); char a[1200], b[1200]; snprintf(a, sizeof a, "%s/slot.part", dir); snprintf(b, sizeof b, "%s/slot.bin", dir); return slot_at == slot_size && !rename(a, b); }
void slot_abort(void) { fclose(slot); char a[1200]; snprintf(a, sizeof a, "%s/slot.part", dir); unlink(a); }
size_t pics_room(void) { return PICS; }
bool pics_write(size_t at, const void *d, size_t n)
{
    if (at % 4096 || n != 4096) { fprintf(stderr, "not a sector: %zu, %zu\n", at, n); abort(); }
    if (cut >= 0 && sectors++ == cut) { printf("the power goes\n"); fclose(pics); exit(3); }
    return !fseek(pics, (long)at, SEEK_SET) && fwrite(d, 1, n, pics) == n;
}

int main(int argc, char **argv)
{
    char err[120] = ""; release_t r;
    if (argc >= 3 && !strcmp(argv[1], "band")) {
        uint8_t d[31]; const size_t n = band_advertisement(argv[2], argc > 3, d);
        for (size_t i = 0; i < n; i++) printf("%02x", d[i]);
        printf("\n"); return !n;
    }
    if (argc >= 3 && !strcmp(argv[1], "valid")) {
        size_t n; char id[65], *b = slurp(argv[2], &n);
        assets_init(b, n); assets_id(id); printf("%s\n", id[0] ? id : "none"); return !id[0];
    }
    if (argc < 4) return 2;
    if (!release_find(argv[2], argv[3], &r, err, sizeof err)) { printf("no: %s\n", err); return 1; }
    printf("%s\n", r.version);
    if (strcmp(argv[1], "install")) return 0;
    dir = argv[4];
    if (getenv("CUT")) cut = atoi(getenv("CUT"));
    if (!release_install(&r, argv[3], NULL, err, sizeof err)) { printf("no: %s\n", err); return 1; }
    if (argc < 6) return 2;
    char url[400]; long long size;
    if (!release_pack(argv[2], argv[5], url, sizeof url, &size, err, sizeof err)) { printf("no: %s\n", err); return 1; }
    pics = in_dir("pics.bin", "r+b");
    const bool ok = release_pictures(argv[5], url, size, NULL, err, sizeof err);
    fclose(pics);
    printf("%s\n", ok ? "installed" : err);
    return !ok;
}
