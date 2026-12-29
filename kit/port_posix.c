/* kit's platform on Linux (the frame: the Lichee Pi Nano, the Pi Zero W) and on a Mac (the native build, for the preview
 * and for pictures). The screen is the app's fx library's: /dev/fb0 mapped, or a plain file on the Mac. The rest is
 * appkit.py's and the system package's (vacation_touch.py), in C:
 *   touch       the board's NS2009 over I2C (VACATION_TOUCH_BUS, else /dev/i2c-0), else a Linux touch screen
 *               (/dev/input/event*, looked for again every 3 s), calibrated by device.conf's TOUCH_*; and the Mac's
 *               Remote beside it (/tmp/remote-touch, on the frame). VACATION_TOUCH_PIPE instead: the preview's presses
 *   the screen upside down    device.conf's ROTATE=1: the app turns its picture (kp_rotated), the presses are turned here
 *   the backlight             /sys/class/backlight/<first>, on the chess clock's curve
 *   the boot splash           stopped before the app draws (kp_start)
 *   Device settings, Apps     APP_DEVICE, APP_PICKER, else the system package's (APP_SYSTEM, else /apps/system);
 *                             APP_PAGES=kit: the kit's own instead (kit/system.c: a microcontroller's), to try them here:
 *                             the apps PICKER_APPS's (else /apps), the one running PICKER_CURRENT (else /apps/current),
 *                             one started by APP_SWITCH NAME (else `app NAME`); the clock and zone set in this app only
 *   APP_DATA                  where the app's files are kept (else ./.data); device.conf is beside it */
#include <errno.h>
#include <math.h>
#include <signal.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include <sys/ioctl.h>
#ifdef __linux__
#include <linux/i2c-dev.h>
#include <linux/input.h>
#endif
#include <dirent.h>
#include "kit.h"
#include "kit_port.h"

double kp_mono(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec * 1e-9; }
static double clock_shift;                               /* (kp_set_utc: the clock set, in this app only) */
double kp_utc(void) { struct timeval t; gettimeofday(&t, NULL); return t.tv_sec + t.tv_usec * 1e-6 + clock_shift; }
void kp_set_utc(double utc) { clock_shift += utc - kp_utc(); }

int kp_utc_offset(double utc)
{
    time_t t = (time_t)utc; struct tm lt;
    localtime_r(&t, &lt);
    return (int)lt.tm_gmtoff;
}

static char chosen_zone[64];                             /* (kp_set_zone: in this app only) */
void kp_set_zone(const char *zone) { snprintf(chosen_zone, sizeof chosen_zone, "%s", zone); setenv("TZ", zone, 1); tzset(); }

const char *kp_zone(void)
{
    static char zone[128];
    if (chosen_zone[0]) return chosen_zone;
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

bool kp_zone_offset(const char *zone, double utc, int *secs)
{
    char path[256];
    snprintf(path, sizeof path, "/usr/share/zoneinfo/%s", zone);
    if (!zone[0] || strstr(zone, "..") || access(path, R_OK) != 0) return false;
    /* (TZ set for the moment, and put back: the zone files read as localtime_r does) */
    const char *was = getenv("TZ"); char keep[256]; bool had = was != NULL;
    if (had) snprintf(keep, sizeof keep, "%s", was);
    setenv("TZ", zone, 1); tzset();
    time_t t = (time_t)utc; struct tm lt;
    localtime_r(&t, &lt);
    if (had) setenv("TZ", keep, 1); else unsetenv("TZ");
    tzset();
    *secs = (int)lt.tm_gmtoff;
    return true;
}

void kp_sleep(double secs) { if (secs > 0) { struct timespec t = { (time_t)secs, (long)((secs - (time_t)secs) * 1e9) }; nanosleep(&t, NULL); } }

/* ---- device.conf (beside APP_DATA): the device's settings, every app's */
static const char *data_dir(void);
static const char *device_get(const char *key, char *val, int size)
{
    char path[512], line[256];
    snprintf(path, sizeof path, "%s/../device.conf", data_dir());
    FILE *f = fopen(path, "r");
    if (!f) return NULL;
    const char *found = NULL; const size_t kl = strlen(key);
    while (fgets(line, sizeof line, f)) {
        char *h = strchr(line, '#'); if (h) *h = 0;
        char *k = line; while (*k == ' ' || *k == '\t') k++;
        if (strncmp(k, key, kl)) continue;
        char *e = k + kl; while (*e == ' ' || *e == '\t') e++;
        if (*e != '=') continue;
        e++; while (*e == ' ' || *e == '\t') e++;
        size_t n = strlen(e); while (n && (e[n - 1] == '\n' || e[n - 1] == '\r' || e[n - 1] == ' ' || e[n - 1] == '\t')) e[--n] = 0;
        snprintf(val, (size_t)size, "%s", e); found = val;
    }
    fclose(f);
    return found;
}
static int device_int(const char *key, int dflt) { char v[32]; return device_get(key, v, sizeof v) && *v ? atoi(v) : dflt; }

bool kp_rotated(void) { static int r = -1; if (r < 0) r = device_int("ROTATE", 0) == 1; return r; }

/* ---- touch: presses from wherever they come, as down/move/up; kp_touch takes one change (down or up) a call at
   most, so a quick tap is still seen down once */
enum { T_DOWN, T_MOVE, T_UP };
typedef struct { int kind, x, y; } tev;
static tev q[64]; static int nq;
static void push(int kind, int x, int y)
{
    x = x < 0 ? 0 : x > 799 ? 799 : x; y = y < 0 ? 0 : y > 479 ? 479 : y;
    if (nq < 64) q[nq++] = (tev){ kind, x, y };
}
static int kind_of(const char *k) { return !strcmp(k, "down") ? T_DOWN : !strcmp(k, "move") ? T_MOVE : !strcmp(k, "up") ? T_UP : -1; }

/* lines of "down X Y" ("move", "up") from a buffer: the preview's pipe, the Remote's file */
typedef struct { char b[4096]; int n; } lines;
static void take_lines(lines *L)
{
    char *nl;
    while ((nl = memchr(L->b, '\n', (size_t)L->n))) {
        *nl = 0;
        char kind[8]; int a, b, k;
        if (sscanf(L->b, "%7s %d %d", kind, &a, &b) == 3 && (k = kind_of(kind)) >= 0) push(k, a, b);
        int used = (int)(nl - L->b) + 1;
        memmove(L->b, nl + 1, (size_t)(L->n - used)); L->n -= used;
    }
    if (L->n == (int)sizeof L->b) L->n = 0;               /* (a line that long: nonsense) */
}

#ifdef __linux__
/* calibration: raw readings to screen pixels (TOUCH_* in device.conf; the device's own range unset) */
typedef struct { int x0, x1, y0, y1, swap; } calib;
static calib calibrate(int x0, int x1, int y0, int y1)
{
    return (calib){ device_int("TOUCH_X_MIN", x0), device_int("TOUCH_X_MAX", x1), device_int("TOUCH_Y_MIN", y0),
                    device_int("TOUCH_Y_MAX", y1), device_int("TOUCH_SWAP_XY", 0) };
}
static void to_screen(const calib *c, int rx, int ry, int *x, int *y)
{
    if (c->swap) { int t = rx; rx = ry; ry = t; }
    *x = (int)((double)(rx - c->x0) * 800 / ((c->x1 - c->x0) ? (c->x1 - c->x0) : 1));
    *y = (int)((double)(ry - c->y0) * 480 / ((c->y1 - c->y0) ? (c->y1 - c->y0) : 1));
    *x = *x < 0 ? 0 : *x > 799 ? 799 : *x; *y = *y < 0 ? 0 : *y > 479 ? 479 : *y;
}

/* the NS2009 (vacation_touch.Touch): X, Y, Z1, Z2 each poll; a press after 3 steady readings, let go after a short
   quiet spell (the pressure dips mid-press) */
static int ns_fd = -2; static calib ns_cal;
static int ns_s[8][2], ns_n, ns_down, ns_quiet, ns_px, ns_py; static double ns_last;
static int ns_measure(int cmd)
{
    uint8_t c = (uint8_t)cmd, r[2];
    if (write(ns_fd, &c, 1) != 1 || read(ns_fd, r, 2) != 2) return -1;
    return r[0] << 4 | r[1] >> 4;
}
static int cmp_int(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }
static bool ns_open(void)
{
    const char *bus = getenv("VACATION_TOUCH_BUS"); if (!bus || !*bus) bus = "/dev/i2c-0";
    ns_fd = open(bus, O_RDWR);
    if (ns_fd >= 0 && (ioctl(ns_fd, I2C_SLAVE, 0x48) < 0 || ns_measure(0xE0) < 0)) { close(ns_fd); ns_fd = -1; }
    if (ns_fd < 0) { printf("touch: no touch chip on %s\n", bus); return false; }
    ns_cal = calibrate(0, 4095, 0, 4095);
    return true;
}
static void ns_poll(void)
{
    int x = ns_measure(0xC0), y = ns_measure(0xD0), z1 = ns_measure(0xE0);
    ns_measure(0xF0);
    if (x < 0 || y < 0 || z1 < 0) return;
    const double now = kp_mono();
    if (z1 >= 150) {
        ns_quiet = 0; ns_last = now;
        if (ns_n == 8) { memmove(ns_s, ns_s + 1, sizeof ns_s[0] * 7); ns_n = 7; }
        ns_s[ns_n][0] = x; ns_s[ns_n][1] = y; ns_n++;
        if (ns_n < 3) return;
        int xs[3], ys[3];
        for (int i = 0; i < 3; i++) { xs[i] = ns_s[ns_n - 3 + i][0]; ys[i] = ns_s[ns_n - 3 + i][1]; }
        qsort(xs, 3, sizeof xs[0], cmp_int); qsort(ys, 3, sizeof ys[0], cmp_int);
        int sx, sy; to_screen(&ns_cal, xs[1], ys[1], &sx, &sy);
        if (!ns_down) {
            if ((xs[2] - xs[0] > ys[2] - ys[0] ? xs[2] - xs[0] : ys[2] - ys[0]) <= 300) { ns_down = 1; ns_px = sx; ns_py = sy; push(T_DOWN, sx, sy); }
        } else if (abs(sx - ns_px) + abs(sy - ns_py) >= 4) { ns_px = sx; ns_py = sy; push(T_MOVE, sx, sy); }
        return;
    }
    if (!ns_n) return;
    if (++ns_quiet < 2 || now - ns_last < 0.12) return;
    if (ns_down) push(T_UP, ns_px, ns_py);
    ns_down = 0; ns_n = 0; ns_quiet = 0;
}

/* a touch screen that's an input device (vacation_touch.EvdevTouch): the first with absolute X and Y */
static int ev_fd = -1; static double ev_scan; static calib ev_cal;
static int ev_x, ev_y, ev_touching, ev_down, ev_px, ev_py;
static void ev_find(void)
{
    ev_scan = kp_mono() + 3;
    DIR *d = opendir("/sys/class/input");
    if (!d) return;
    struct dirent *e; char best[300] = "";
    int bestn = -1;
    while ((e = readdir(d))) {                            /* (the lowest-numbered one that's a touch screen) */
        if (strncmp(e->d_name, "event", 5)) continue;
        int n = atoi(e->d_name + 5);
        char path[300], buf[256];
        snprintf(path, sizeof path, "/sys/class/input/%s/device/capabilities/abs", e->d_name);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        bool ok = fgets(buf, sizeof buf, f) != NULL;
        fclose(f);
        if (!ok) continue;
        char *last = strrchr(buf, ' '); last = last ? last + 1 : buf;
        if ((strtoul(last, NULL, 16) & 3) != 3) continue;
        if (bestn < 0 || n < bestn) { bestn = n; snprintf(best, sizeof best, "%s", e->d_name); }
    }
    closedir(d);
    if (bestn < 0) return;
    char dev[320]; snprintf(dev, sizeof dev, "/dev/input/%s", best);
    int fd = open(dev, O_RDONLY | O_NONBLOCK);
    struct input_absinfo ax, ay;
    if (fd < 0) return;
    if (ioctl(fd, EVIOCGABS(ABS_X), &ax) < 0 || ioctl(fd, EVIOCGABS(ABS_Y), &ay) < 0) { close(fd); return; }
    ev_fd = fd; ev_cal = calibrate(ax.minimum, ax.maximum, ay.minimum, ay.maximum);
    printf("touch: %s (x %d-%d, y %d-%d)\n", dev, ax.minimum, ax.maximum, ay.minimum, ay.maximum);
}
static void ev_poll(void)
{
    if (ev_fd < 0) { if (kp_mono() >= ev_scan) ev_find(); if (ev_fd < 0) return; }
    struct input_event e[64];
    ssize_t n = read(ev_fd, e, sizeof e);
    if (n < 0) {
        if (errno == EAGAIN) return;
        close(ev_fd); ev_fd = -1; ev_touching = 0;           /* (unplugged: look for it again) */
        printf("touch: the touch screen went away\n");
        if (ev_down) { ev_down = 0; push(T_UP, ev_px, ev_py); }
        return;
    }
    for (int i = 0; i < (int)(n / (ssize_t)sizeof e[0]); i++) {
        if (e[i].type == EV_ABS) {
            if (e[i].code == ABS_X || e[i].code == ABS_MT_POSITION_X) ev_x = e[i].value;
            else if (e[i].code == ABS_Y || e[i].code == ABS_MT_POSITION_Y) ev_y = e[i].value;
        } else if (e[i].type == EV_KEY && (e[i].code == BTN_TOUCH || e[i].code == BTN_LEFT)) ev_touching = e[i].value != 0;
        else if (e[i].type == EV_SYN && e[i].code == SYN_REPORT) {
            int sx, sy; to_screen(&ev_cal, ev_x, ev_y, &sx, &sy);
            if (ev_touching && !ev_down) { ev_down = 1; ev_px = sx; ev_py = sy; push(T_DOWN, sx, sy); }
            else if (ev_touching && abs(sx - ev_px) + abs(sy - ev_py) >= 4) { ev_px = sx; ev_py = sy; push(T_MOVE, sx, sy); }
            else if (!ev_touching && ev_down) { ev_down = 0; push(T_UP, ev_px, ev_py); }
        }
    }
}
#endif

/* the Mac's Remote (vacation_touch.RemoteTouch): lines appended to a file in RAM; those there at the start were for
   an app before */
#define REMOTE_TOUCH "/tmp/remote-touch"
static long rm_at = -1; static lines rm;
static void remote_poll(void)
{
    struct stat st;
    if (stat(REMOTE_TOUCH, &st)) { if (rm_at < 0) rm_at = 0; return; }
    if (rm_at < 0) { rm_at = (long)st.st_size; return; }
    if ((long)st.st_size < rm_at) { rm_at = 0; rm.n = 0; }     /* (emptied by the Mac: from the start again) */
    if ((long)st.st_size == rm_at) return;
    FILE *f = fopen(REMOTE_TOUCH, "rb");
    if (!f) return;
    fseek(f, rm_at, SEEK_SET);
    size_t got = fread(rm.b + rm.n, 1, sizeof rm.b - (size_t)rm.n, f);
    fclose(f);
    rm_at += (long)got; rm.n += (int)got;
    take_lines(&rm);
}

static int src = -1;                                     /* 0 the preview's pipe, 1 the NS2009, 2 an input device, 3 none */
static int pipe_fd = -1; static lines pl; static bool remote;
static int tx, ty, tdown;

bool kp_touch(int *x, int *y)
{
    if (src < 0) {
        const char *p = getenv("VACATION_TOUCH_PIPE");
        if (p && *p) { pipe_fd = open(p, O_RDONLY | O_NONBLOCK); src = 0; }
#ifdef __linux__
        else if (ns_open()) src = 1;
        else src = 2;
#else
        else src = 3;
#endif
        struct stat st; remote = src != 0 && !stat("/apps/system", &st);
    }
    if (nq == 0) {                                       /* (the presses since: queued, one change at a time) */
        if (src == 0 && pipe_fd >= 0) {
            ssize_t n = read(pipe_fd, pl.b + pl.n, sizeof pl.b - (size_t)pl.n);
            if (n > 0) pl.n += (int)n;
            take_lines(&pl);
        }
#ifdef __linux__
        if (src == 1) ns_poll();
        if (src == 2) ev_poll();
#endif
        if (remote) remote_poll();
    }
    int used = 0;
    while (used < nq) {
        tev e = q[used++]; int was = tdown;
        if (kp_rotated()) { e.x = 799 - e.x; e.y = 479 - e.y; }
        tx = e.x; ty = e.y; tdown = e.kind != T_UP;
        if (tdown != was) break;                         /* (the rest next time) */
    }
    memmove(q, q + used, sizeof q[0] * (size_t)(nq - used)); nq -= used;
    *x = tx; *y = ty;
    return tdown;
}

/* ---- the boot splash: its loading dots stopped, before the app draws */
void kp_start(void)
{
    setvbuf(stdout, NULL, _IOLBF, 0);                    /* (the log: a line at a time, as python -u) */
    FILE *f = fopen("/var/run/splashanim.pid", "r");
    int pid = 0;
    if (!f) return;
    if (fscanf(f, "%d", &pid) != 1) pid = 0;
    fclose(f);
    if (pid <= 1 || kill(pid, SIGTERM)) return;
    for (int i = 0; i < 50 && !kill(pid, 0); i++) kp_sleep(0.01);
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

/* the system's pages: the programs APP_DEVICE and APP_PICKER name (the frame's, or the preview's stand-ins) */
static const char *page_prog(const char *which)
{
    static char path[512];
    const char *p = getenv(!strcmp(which, "device") ? "APP_DEVICE" : "APP_PICKER");
    if (!p || !*p) {                                     /* (the system package's) */
        const char *sys = getenv("APP_SYSTEM");
        struct stat st;
        if (!sys || !*sys) sys = !stat("/apps/system", &st) ? "/apps/system" : "../system";
        snprintf(path, sizeof path, "%s/%s", sys, !strcmp(which, "device") ? "device" : "pick"); p = path;
    }
    return !access(p, X_OK) ? p : NULL;
}
static bool kit_pages(void) { const char *p = getenv("APP_PAGES"); return p && !strcmp(p, "kit"); }
int kp_page(const char *which) { return kit_pages() ? K_PAGE_KIT : page_prog(which) ? K_PAGE_SYSTEM : K_PAGE_NONE; }
void kp_open_page(const char *which)
{
    const char *p = page_prog(which);
    if (!p) return;
    pid_t pid = fork();
    if (pid == 0) {                                /* (its own session, as appkit's Popen(start_new_session=True)) */
        setsid();
        int fd = open("/dev/null", O_RDWR); if (fd >= 0) { dup2(fd, 0); dup2(fd, 1); dup2(fd, 2); }
        execl(p, p, (char *)NULL); _exit(127);
    }
    signal(SIGCHLD, SIG_IGN);
    for (int i = 0; i < 300; i++) kp_sleep(0.1);   /* (it stops this app: 30 s at most, as appkit) */
}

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

/* the backlight: the first in /sys/class/backlight, percent squared (the chess clock's curve) */
#ifdef __linux__
static char bl_path[300]; static int bl_max = -1, bl_level = -1;
static void bl_find(void)
{
    if (bl_max >= 0) return;
    int max = 0;
    DIR *d = opendir("/sys/class/backlight");
    struct dirent *e; char best[256] = "";
    while (d && (e = readdir(d))) if (e->d_name[0] != '.' && (!*best || strcmp(e->d_name, best) < 0)) snprintf(best, sizeof best, "%s", e->d_name);
    if (d) closedir(d);
    if (*best) {
        char mp[300]; snprintf(mp, sizeof mp, "/sys/class/backlight/%s/max_brightness", best);
        FILE *f = fopen(mp, "r");
        if (f) { if (fscanf(f, "%d", &max) != 1) max = 0; fclose(f); }
        snprintf(bl_path, sizeof bl_path, "/sys/class/backlight/%s/brightness", best);
    }
    bl_max = max;
}
#endif
bool kp_updates_page(kimg *s, void (*show)(void), uint32_t a, uint32_t at, bool open) { (void)s; (void)show; (void)a; (void)at; (void)open; return false; }
bool kp_has_room_light(void) { return false; }
float kp_room_light(void) { return NAN; }
bool kp_has_backlight(void)
{
#ifdef __linux__
    bl_find(); return bl_max > 0;
#else
    return false;
#endif
}
void kp_backlight(int percent)
{
#ifdef __linux__
    bl_find();
    if (bl_max <= 0) return;
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    int l = (int)lround((double)bl_max * percent * percent / 10000);
    if (l < 1 && percent > 0) l = 1;                     /* (never off, but faded right out) */
    if (l == bl_level) return;
    FILE *f = fopen(bl_path, "w");
    if (f) { fprintf(f, "%d", l); if (fclose(f) == 0) bl_level = l; }
#else
    (void)percent;
#endif
}

/* ---- the kit's pages' apps (APP_PAGES=kit): the folders of PICKER_APPS (else /apps) with an app.json, but runtimes */
static const char *apps_root(void) { const char *r = getenv("PICKER_APPS"); return r && *r ? r : "/apps"; }
static int by_name(const void *a, const void *b) { return strcmp(((const kpapp *)a)->name, ((const kpapp *)b)->name); }
int kp_apps(kpapp *out, int max)
{
    DIR *d = opendir(apps_root());
    if (!d) return 0;
    int n = 0; struct dirent *e;
    while (n < max && (e = readdir(d))) {
        if (e->d_name[0] == '.' || strlen(e->d_name) >= sizeof out->id) continue;
        char path[600], buf[4096];
        snprintf(path, sizeof path, "%s/%s/app.json", apps_root(), e->d_name);
        FILE *f = fopen(path, "rb"); if (!f) continue;
        size_t len = fread(buf, 1, sizeof buf - 1, f); fclose(f); buf[len] = 0;
        kjson *j = k_json_parse(buf);
        if (!j) continue;
        if (strcmp(k_json_str(k_json_get(j, "kind"), "app"), "runtime")) {
            snprintf(out[n].id, sizeof out[n].id, "%s", e->d_name);
            snprintf(out[n].name, sizeof out[n].name, "%s", k_json_str(k_json_get(j, "name"), e->d_name));
            n++;
        }
        k_json_free(j);
    }
    closedir(d);
    qsort(out, (size_t)n, sizeof *out, by_name);
    return n;
}
const char *kp_current_app(void)
{
    static char cur[64];
    const char *c = getenv("PICKER_CURRENT");
    if (c && *c) return c;
    char path[600]; snprintf(path, sizeof path, "%s/current", apps_root());
    FILE *f = fopen(path, "r"); cur[0] = 0;
    if (f) { if (fgets(cur, sizeof cur, f)) cur[strcspn(cur, "\r\n")] = 0; fclose(f); }
    return cur;
}
bool kp_app_icon(const char *id, uint32_t *px)          /* (its icon.rgb.gz: 240x144 RGB, gzipped) */
{
    char path[600], cmd[700];
    snprintf(path, sizeof path, "%s/%s/icon.rgb.gz", apps_root(), id);
    if (strchr(id, '\'') || strchr(id, '/') || access(path, R_OK)) return false;
    snprintf(cmd, sizeof cmd, "gzip -dc '%s'", path);
    FILE *f = popen(cmd, "r");
    if (!f) return false;
    static uint8_t rgb[240 * 144 * 3];
    size_t got = fread(rgb, 1, sizeof rgb, f);
    pclose(f);
    if (got != sizeof rgb) return false;
    for (int i = 0; i < 240 * 144; i++) px[i] = (uint32_t)rgb[3 * i] << 16 | (uint32_t)rgb[3 * i + 1] << 8 | rgb[3 * i + 2];
    return true;
}
void kp_run_app(const char *id)                         /* (APP_SWITCH NAME, else `app NAME`: it stops this app) */
{
    const char *sw = getenv("APP_SWITCH");
    if (!sw || !*sw) sw = "app";
    printf("apps: starting %s\n", id); fflush(stdout);
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
        int fd = open("/dev/null", O_RDWR); if (fd >= 0) { dup2(fd, 0); dup2(fd, 1); dup2(fd, 2); }
        execlp(sw, sw, id, (char *)NULL); _exit(127);
    }
    signal(SIGCHLD, SIG_IGN);
    for (int i = 0; i < 300; i++) kp_sleep(0.1);
}
