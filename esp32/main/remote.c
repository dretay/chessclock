#include "remote.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static pthread_mutex_t lock;
static struct { bool down; int x, y; double since, until, heard; } touch;      /* until: a tap quicker than the app looks is held */
static char *live; static size_t live_n; static long long live_ns;

void remote_begin(void) { pthread_mutex_init(&lock, NULL); }
bool remote_lines(char *text, double now)
{
    bool any = false;
    pthread_mutex_lock(&lock);
    for (char *p = text, *next; p && *p; p = next) {
        next = strchr(p, '\n'); if (next) *next++ = 0;
        char kind[5]; int x, y, n = 0;
        if (sscanf(p, "%4s %d %d %n", kind, &x, &y, &n) != 3 || p[n] || x < 0 || x > 799 || y < 0 || y > 479) continue;
        if (!strcmp(kind, "down")) { touch.down = true; touch.since = now; }
        else if (!strcmp(kind, "up")) { if (touch.down) { touch.down = false; touch.until = touch.since + 0.12 > now ? touch.since + 0.12 : now; } }
        else if (strcmp(kind, "move")) continue;
        touch.x = x; touch.y = y; touch.heard = now; any = true;
    }
    pthread_mutex_unlock(&lock);
    return any;
}
bool remote_touch(int *x, int *y, double now)
{
    pthread_mutex_lock(&lock);
    if (touch.down && now - touch.heard > 15) touch.down = false;              /* (its "up" was lost) */
    const bool on = touch.down || now < touch.until;
    if (on) { *x = touch.x; *y = touch.y; }
    pthread_mutex_unlock(&lock);
    return on;
}
bool live_set(const char *json, size_t n, double utc)
{
    char *b = malloc(n + 1);
    if (!b) return false;
    memcpy(b, json, n); b[n] = 0;
    pthread_mutex_lock(&lock);
    free(live); live = b; live_n = n;
    const long long ns = (long long)(utc * 1e9);
    live_ns = ns == live_ns ? ns + 1 : ns;
    pthread_mutex_unlock(&lock);
    return true;
}
char *live_read(long *len)
{
    pthread_mutex_lock(&lock);
    char *b = live ? malloc(live_n + 1) : NULL;
    if (b) { memcpy(b, live, live_n + 1); if (len) *len = (long)live_n; }
    pthread_mutex_unlock(&lock);
    return b;
}
bool live_changed(long long *ns)
{
    pthread_mutex_lock(&lock);
    const bool any = live != NULL; *ns = live_ns;
    pthread_mutex_unlock(&lock);
    return any;
}
