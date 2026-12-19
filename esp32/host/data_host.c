/* fetching.h on this Mac: the screens' data from a folder (DATA: none, no data). */
#include <stdio.h>
#include <stdlib.h>
#include "fetching.h"
static FILE *file(const char *name)
{
    const char *d = getenv("DATA"); char path[1200];
    if (!d) return NULL;
    snprintf(path, sizeof path, "%s/%s", d, name);
    return fopen(path, "rb");
}
bool data_have(const char *name) { FILE *f = file(name); if (f) fclose(f); return f != NULL; }
char *data_read(const char *name, long *len)
{
    FILE *f = file(name); if (!f) return NULL;
    fseek(f, 0, SEEK_END); const long n = ftell(f); rewind(f);
    char *b = malloc((size_t)n + 1); b[fread(b, 1, (size_t)n, f)] = 0; fclose(f);
    if (len) *len = n;
    return b;
}
void fetching_plan(const char *lines) { printf("fetches: %s", lines); }
