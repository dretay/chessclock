/* A newer firmware, from the same signed catalog as the frame's apps (apps/system/catalog.py, tools/publish.py here): the
 * part that isn't the ESP32's, checked on the Mac by tools/check_update.sh. The catalog, and the firmware, each have a
 * statement signed by a key in trusted.keys (its format: package/modinstall/src/modinstall.c); the pictures that go with a
 * firmware are known by their id (assets.h), which the catalog says and the firmware has built in. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct { char version[33], url[400], sig[400]; long long size; } release_t;

/* the catalog's firmware for BOARD. False, and why: no answer, not signed, none for this board... */
bool release_find(const char *catalog_url, const char *board, release_t *r, char *err, int err_size);
int release_compare(const char *a, const char *b);      /* versions: < 0, 0, > 0 */
/* downloads it into the other slot, checks it (the statement first), and has it start next time. Nothing's changed if false */
bool release_install(const release_t *r, const char *board, void (*percent)(int), char *err, int err_size);
/* where the pictures with that id are (the catalog's "pictures": {ID: {"app", "size", "url"}}, every one ever published:
   a firmware asks for its own, however old) */
bool release_pack(const char *catalog_url, const char *id, char *url, int url_size, long long *size, char *err, int err_size);
/* the pictures over the ones there: from the first byte written until it's true, there are none that are valid */
bool release_pictures(const char *id, const char *url, long long size, void (*percent)(int), char *err, int err_size);

/* ---- what it needs: update.c, host/update_host.c */
typedef bool (*http_got)(void *to, const uint8_t *data, size_t n);      /* false: stop */
bool http_stream(const char *url, const char *user_agent, http_got got, void *to, char *err, int err_size);
const char *release_keys(void);                          /* trusted.keys, its text */
bool slot_begin(size_t size);                            /* the firmware's slot that isn't running */
bool slot_write(const void *data, size_t n);
bool slot_end(void);                                     /* all of it's there, and good: started next time */
void slot_abort(void);
size_t pics_room(void);
bool pics_write(size_t at, const void *data, size_t n);  /* at: a multiple of 4096, in order but for the first, which is last */
