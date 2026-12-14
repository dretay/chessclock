/* The countdown's port (cd_port.h) on the frame's Linux and the Mac: files, the MagicBand+ (magicband.py, over the
 * frame's Bluetooth), the fetch plan for screens.sh, the clock kept on the SD card. */
#include "cd_port.h"
#include <limits.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include "countdown.h"
#include "kit_port.h"

char *cdp_read(const char *path, long *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char *buf = n >= 0 ? malloc((size_t)n + 1) : NULL;
    if (buf && fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); buf = NULL; }
    fclose(f);
    if (buf) buf[n] = 0;
    if (len) *len = n;
    return buf;
}
bool cdp_exists(const char *path) { struct stat sb; return stat(path, &sb) == 0; }
bool cdp_changed_at(const char *path, long long *ns)
{
    struct stat sb;
    if (stat(path, &sb)) return false;
#ifdef __APPLE__
    *ns = (long long)sb.st_mtimespec.tv_sec * 1000000000LL + sb.st_mtimespec.tv_nsec;
#else
    *ns = (long long)sb.st_mtim.tv_sec * 1000000000LL + sb.st_mtim.tv_nsec;
#endif
    return true;
}
bool cdp_screens(void) { return true; }
void cdp_on_stop(void (*stop)(int)) { signal(SIGTERM, stop); }
const char *cdp_live_file(void) { return access("/apps/current", F_OK) ? NULL : "/tmp/countdown-live.json"; }

/* the screens' fetchers, for the app's service (screens.sh), which waits for this before fetching anything, so the
   first fetch (a Python with TLS: several MB) doesn't land while the countdown is still loading */
void cdp_fetch_plan(const char *lines)
{
    char abs_dir[PATH_MAX], notes[PATH_MAX + 32], tmp[PATH_MAX + 48], plan[PATH_MAX + 48];
    if (!realpath(cd.app_dir, abs_dir)) snprintf(abs_dir, sizeof abs_dir, "%s", cd.app_dir);
    const char *base = strrchr(abs_dir, '/'); base = base ? base + 1 : abs_dir;
    const char *t = getenv("TMPDIR");
    snprintf(notes, sizeof notes, "%s/screens-%s", t && *t ? t : "/tmp", base);
    mkdir(notes, 0755);
    snprintf(tmp, sizeof tmp, "%s/plan.tmp", notes); snprintf(plan, sizeof plan, "%s/plan", notes);
    FILE *f = fopen(tmp, "w");
    if (!f) { printf("countdown: couldn't write the fetch plan: %s\n", tmp); return; }
    fputs(lines, f);
    fclose(f);
    if (rename(tmp, plan)) printf("countdown: couldn't write the fetch plan: %s\n", plan);
}

/* ---- MagicBand+: magicband.py, when there's Bluetooth */
static bool bluetooth(void) { return access("/sys/class/bluetooth/hci0", F_OK) == 0; }
static pid_t python(const char *a, const char *b)
{
    char script[PATH_MAX]; snprintf(script, sizeof script, "%s/magicband.py", cd.runtime_dir);
    signal(SIGCHLD, SIG_IGN);
    const pid_t p = fork();
    if (p == 0) { execlp("python3", "python3", "-S", script, a, b, (char *)NULL); _exit(127); }
    return p > 0 ? p : 0;
}
static pid_t band_pid, preview_pid;
void cdp_band(const char *cue, const char *slot)
{
    if (cd.sim || !bluetooth()) { if (slot && !cd.sim) printf("MagicBand+: %s cue could not start; hci0 is unavailable\n", cue); return; }
    if (band_pid > 0 && kill(band_pid, 0) == 0) { if (!slot) return; kill(band_pid, SIGTERM); printf("MagicBand+: stopped previous repeats for %s cue\n", cue); }
    band_pid = python(cue, slot);
    if (slot) printf("MagicBand+: queued %s cue\n", cue);
}
void cdp_band_preview(const char *cue)
{
    if (cd.sim) return;
    if (preview_pid > 0) { kill(preview_pid, SIGTERM); preview_pid = 0; }
    if (!cue || !strcmp(cue, "off") || !bluetooth()) return;
    preview_pid = python(cue, "preview");
}

/* ---- the clock. The board has no clock battery: the time kept on the SD card every few minutes (shared by every app,
   so switching keeps it), so after a power cut the clock is only behind by how long it was off, not back in 1970. */
static char clock_file[PATH_MAX];
static void clock_files(void)
{
    if (clock_file[0]) return;
    const char *data = getenv("APP_DATA");
    if (data && *data) {
        char d[PATH_MAX]; snprintf(d, sizeof d, "%s", data);
        char *slash = strrchr(d, '/'); if (slash) *slash = 0; else strcpy(d, ".");
        snprintf(clock_file, sizeof clock_file, "%.*s/system/clock", (int)sizeof d - 16, d);
    } else snprintf(clock_file, sizeof clock_file, "/apps/data/system/clock");
}
void cdp_clock_save(void)
{
    clock_files();
    char dir[PATH_MAX], tmp[PATH_MAX + 8]; snprintf(dir, sizeof dir, "%s", clock_file);
    char *slash = strrchr(dir, '/'); if (slash) { *slash = 0; mkdir(dir, 0755); }
    snprintf(tmp, sizeof tmp, "%s.tmp", clock_file);
    FILE *f = fopen(tmp, "w");
    if (!f) return;
    fprintf(f, "%ld\n", (long)kp_utc()); fclose(f);
    rename(tmp, clock_file);
}
void cdp_clock_restore(void)
{
    clock_files();
    char dir[PATH_MAX], old[2][PATH_MAX + 32]; snprintf(dir, sizeof dir, "%s", clock_file);
    char *slash = strrchr(dir, '/'); if (slash) *slash = 0;
    snprintf(old[0], sizeof old[0], "%s/../countdown/clock", dir); snprintf(old[1], sizeof old[1], "/apps/data/vacation/clock");
    const char *files[3] = { clock_file, old[0], old[1] };
    long saved = 0;
    for (int i = 0; i < 3; i++) { FILE *f = fopen(files[i], "r"); long v; if (f) { if (fscanf(f, "%ld", &v) == 1 && v > saved) saved = v; fclose(f); } }
    if (!saved || kp_utc() >= saved) return;
    char cmd[64]; snprintf(cmd, sizeof cmd, "date -s @%ld >/dev/null", saved);
    if (system(cmd) == 0) { time_t t = (time_t)saved; printf("vacation: clock restored to the last saved time, %s", ctime(&t)); }
}

void cdp_cpu_mhz(int mhz)
{
    if (mhz <= 0 || access("/usr/sbin/setcpu", X_OK)) return;
    char cmd[64]; snprintf(cmd, sizeof cmd, "setcpu %d", mhz);
    if (system(cmd)) {}
}
