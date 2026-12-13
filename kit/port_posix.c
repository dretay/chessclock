/* kit's platform on a Mac (or Linux): the native build of a kids' app, for the preview and for pictures.
 * The screen is the app's fx library's (a plain file, as the Python apps use); here are the rest:
 *   APP_DATA             where the app's files are kept (else ./.data)
 *   VACATION_TOUCH_PIPE  the preview's presses ("down X Y", "move X Y", "up X Y" lines), as the Python apps read them */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "kit_port.h"

double kp_mono(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
double kp_utc(void) { struct timeval t; gettimeofday(&t, NULL); return t.tv_sec + t.tv_usec * 1e-6; }

int kp_utc_offset(double utc)
{
    time_t t = (time_t)utc; struct tm lt;
    localtime_r(&t, &lt);
    return (int)lt.tm_gmtoff;
}

const char *kp_zone(void)
{
    static char zone[128];
    char path[512], link[256];
    const char *data = getenv("APP_DATA");
    /* (the board's: the system package's localtime link beside the apps' data; else the machine's) */
    snprintf(path, sizeof path, "%s/../system/localtime", data ? data : ".data");
    const char *paths[] = { path, "/etc/localtime" };
    for (int i = 0; i < 2; i++) {
        ssize_t n = readlink(paths[i], link, sizeof link - 1);
        if (n <= 0) continue;
        link[n] = 0;
        char *z = strstr(link, "zoneinfo/");
        if (z) { snprintf(zone, sizeof zone, "%s", z + 9); return zone; }
    }
    const char *tz = getenv("TZ");
    snprintf(zone, sizeof zone, "%s", tz ? (tz[0] == ':' ? tz + 1 : tz) : "");
    return zone;
}

void kp_sleep(double secs) { if (secs > 0) { struct timespec t = { (time_t)secs, (long)((secs - (time_t)secs) * 1e9) }; nanosleep(&t, NULL); } }

/* ---- touch: one change (down or up) a call at most, so a quick tap is still seen down once */
static int pipe_fd = -2;
static char pbuf[4096]; static int plen;
static int tx, ty; static int tdown;

bool kp_touch(int *x, int *y)
{
    if (pipe_fd == -2) { const char *p = getenv("VACATION_TOUCH_PIPE"); pipe_fd = p ? open(p, O_RDONLY | O_NONBLOCK) : -1; }
    if (pipe_fd >= 0) {
        ssize_t n = read(pipe_fd, pbuf + plen, sizeof pbuf - 1 - (size_t)plen);
        if (n > 0) plen += (int)n;
        char *nl;
        while ((nl = memchr(pbuf, '\n', (size_t)plen))) {
            *nl = 0;
            char kind[8]; int a, b, was = tdown;
            if (sscanf(pbuf, "%7s %d %d", kind, &a, &b) == 3) {
                if (!strcmp(kind, "down") || !strcmp(kind, "move")) { tx = a; ty = b; tdown = 1; }
                else if (!strcmp(kind, "up")) { tx = a; ty = b; tdown = 0; }
            }
            int used = (int)(nl - pbuf) + 1;
            memmove(pbuf, nl + 1, (size_t)(plen - used)); plen -= used;
            if (tdown != was) break;                     /* (the rest next time) */
        }
    }
    *x = tx; *y = ty;
    return tdown;
}

/* ---- files, in APP_DATA */
static const char *data_dir(void)
{
    const char *d = getenv("APP_DATA");
    if (!d || !*d) d = ".data";
    mkdir(d, 0755);
    return d;
}

int kp_load(const char *name, void *buf, int max)
{
    char path[512]; snprintf(path, sizeof path, "%s/%s", data_dir(), name);
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    int n = (int)fread(buf, 1, (size_t)max, f);
    fclose(f);
    return n;
}

double kp_autosave(void) { return 60; }

bool kp_save(const char *name, const void *buf, int len)
{
    char path[512], tmp[520];
    snprintf(path, sizeof path, "%s/%s", data_dir(), name); snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return false;
    bool ok = fwrite(buf, 1, (size_t)len, f) == (size_t)len;
    ok = fflush(f) == 0 && ok; fsync(fileno(f)); fclose(f);
    return ok && rename(tmp, path) == 0;
}

void kp_present(void) {}
void kp_backlight(int percent) { (void)percent; }
