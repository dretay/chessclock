/*
 * event - a small message bus: what changed on the device (WiFi connected, a network, the time known), told to
 * whatever wants to know. Like Android's broadcasts: a sender doesn't know who listens. No daemon: each
 * `event send` does the telling itself (the Nano has no memory for one more program running all the time).
 *
 *   event send NAME [KEY=VALUE...]   NAME is TOPIC.STATE: wifi.connected iface=wlan0
 *   event get TOPIC                  the topic's last event, as it was sent (exits 1 if there's been none)
 *   event wait NAME [SECONDS]        until NAME is the topic's last event: at once if it is already (exits 1
 *                                    when the time's up)
 *   event listen [TOPIC...]          each topic's last event, then every one as it's sent, a line each
 *
 * A send, in this order:
 * 1. keeps the event as its topic's last: $EVENT_RUN/state/TOPIC, a one-line file, replaced whole (a program can
 *    simply read it), so whoever comes late still learns how things are;
 * 2. tells the programs that wait or listen: each has a datagram socket in $EVENT_RUN/listeners;
 * 3. runs the handlers, $EVENT_HANDLERS's executables in name order, each with NAME KEY=VALUE..., in the
 *    background: the sender doesn't wait. One event's handlers at a time (a lock), and one that takes over
 *    HANDLER_SECS is stopped. A handler may send events: theirs run after it.
 * The events there are: docs/system.md, "Events".
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define LINE 512
#define HANDLER_SECS 60

static char state_dir[64], listen_dir[64], lock_path[64];
static const char *handlers;
static char my_socket[108];                  /* (a listener's, taken away when it ends) */

static int die(const char *what) { fprintf(stderr, "event: %s: %s\n", what, strerror(errno)); return 2; }

/* TOPIC or TOPIC.STATE: letters, digits, - and _ (a topic is a file's name), one dot if there's a state */
static int valid(const char *s, int with_state)
{
    const char *dot = strchr(s, '.');
    size_t n = strspn(s, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_");
    if (!n || n > 40) return 0;
    if (!with_state) return !s[n];
    if (!dot || s + n != dot || !dot[1]) return 0;
    return !dot[1 + strspn(dot + 1, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")];
}

/* whether the event in line is NAME, or of the topic NAME */
static int is(const char *line, const char *name)
{
    size_t n = strlen(name);
    return !strncmp(line, name, n) && (line[n] == 0 || line[n] == ' ' || (line[n] == '.' && !strchr(name, '.')));
}

static int get(const char *topic, size_t len, char *line)
{
    char path[160]; ssize_t n; int fd;
    snprintf(path, sizeof path, "%s/%.*s", state_dir, (int)len, topic);
    if ((fd = open(path, O_RDONLY | O_CLOEXEC)) < 0) return 0;
    n = read(fd, line, LINE - 1); close(fd);
    if (n <= 0) return 0;
    line[n] = 0; line[strcspn(line, "\n")] = 0;
    return 1;
}

static int keep(const char *name, const char *line)
{
    char tmp[160], path[160]; int fd; size_t n = strlen(line);
    snprintf(path, sizeof path, "%s/%.*s", state_dir, (int)strcspn(name, "."), name);
    snprintf(tmp, sizeof tmp, "%s/.%ld", state_dir, (long)getpid());
    if ((fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644)) < 0) return -1;
    if (write(fd, line, n) != (ssize_t)n || write(fd, "\n", 1) != 1) { close(fd); unlink(tmp); return -1; }
    close(fd);
    return rename(tmp, path);
}

static void tell(const char *line)
{
    DIR *d = opendir(listen_dir); struct dirent *e; int s;
    if (!d) return;
    if ((s = socket(AF_UNIX, SOCK_DGRAM, 0)) < 0) { closedir(d); return; }
    fcntl(s, F_SETFL, O_NONBLOCK);           /* (a listener that's stuck, its queue full, misses it) */
    while ((e = readdir(d))) {
        struct sockaddr_un a = { .sun_family = AF_UNIX };
        if (e->d_name[0] == '.' || strlen(listen_dir) + strlen(e->d_name) + 2 > sizeof a.sun_path) continue;
        strcpy(a.sun_path, listen_dir); strcat(a.sun_path, "/"); strcat(a.sun_path, e->d_name);
        if (sendto(s, line, strlen(line), 0, (struct sockaddr *)&a, sizeof a) < 0 && errno == ECONNREFUSED)
            unlink(a.sun_path);              /* (its program was killed) */
    }
    close(s); closedir(d);
}

static int visible(const struct dirent *e) { return e->d_name[0] != '.'; }

static void run_handlers(char **args)        /* args: a free place, then NAME KEY=VALUE..., NULL */
{
    struct dirent **list; struct stat st; char path[PATH_MAX];
    int n = scandir(handlers, &list, visible, alphasort), i, fd;
    pid_t p;
    if (n <= 0) return;
    fflush(stdout);
    if ((p = fork()) != 0) { if (p > 0) waitpid(p, NULL, 0); return; }
    setsid();
    if (fork() != 0) _exit(0);               /* (so it's init's child, not the sender's) */
    if ((fd = open("/dev/null", O_RDWR)) >= 0) { dup2(fd, 0); dup2(fd, 1); dup2(fd, 2); if (fd > 2) close(fd); }
    if (chdir("/")) { /* (stays where it is) */ }
    /* (closed in what it starts: a handler's daemon, ntpd say, would hold the lock for ever) */
    if ((fd = open(lock_path, O_RDWR | O_CREAT | O_CLOEXEC, 0644)) >= 0)
        while (flock(fd, LOCK_EX) < 0 && errno == EINTR) ;
    for (i = 0; i < n; i++) {
        snprintf(path, sizeof path, "%s/%s", handlers, list[i]->d_name);
        if (stat(path, &st) || !S_ISREG(st.st_mode) || access(path, X_OK)) continue;
        if ((p = fork()) == 0) {
            signal(SIGALRM, SIG_DFL); signal(SIGPIPE, SIG_DFL);
            alarm(HANDLER_SECS);             /* (kept across exec, not by the daemons it starts) */
            args[0] = path; execv(path, args); _exit(127);
        }
        if (p > 0) while (waitpid(p, NULL, 0) < 0 && errno == EINTR) ;
    }
    _exit(0);
}

static int cmd_send(int argc, char **argv)   /* argv: send NAME KEY=VALUE... */
{
    char line[LINE]; size_t n = 0; int i;
    for (i = 1; i < argc; i++) {
        if (strchr(argv[i], '\n') || n + strlen(argv[i]) + 3 > sizeof line) { fprintf(stderr, "event: too long, or not one line\n"); return 2; }
        n += (size_t)sprintf(line + n, "%s%s", i > 1 ? " " : "", argv[i]);
    }
    if (keep(argv[1], line)) return die(state_dir);
    tell(line);
    run_handlers(argv);
    return 0;
}

static void gone(int sig) { if (my_socket[0]) unlink(my_socket); signal(sig, SIG_DFL); raise(sig); }

static int listener(void)
{
    struct sockaddr_un a = { .sun_family = AF_UNIX };
    int s = socket(AF_UNIX, SOCK_DGRAM, 0);
    if (s < 0) return -1;
    snprintf(a.sun_path, sizeof a.sun_path, "%s/%ld", listen_dir, (long)getpid());
    unlink(a.sun_path);
    if (bind(s, (struct sockaddr *)&a, sizeof a)) return -1;
    strcpy(my_socket, a.sun_path);
    signal(SIGTERM, gone); signal(SIGINT, gone); signal(SIGHUP, gone); signal(SIGPIPE, gone);
    return s;
}

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return (double)t.tv_sec + t.tv_nsec / 1e9; }

static int cmd_wait(const char *name, double secs)   /* (monotonic: setting the clock is one of the events) */
{
    char line[LINE]; size_t topic = strcspn(name, "."); double end = now() + secs; ssize_t n;
    struct pollfd p = { .events = POLLIN }; int found = 0, r;
    if (get(name, topic, line) && is(line, name)) return 0;
    if ((p.fd = listener()) < 0) return die(listen_dir);
    /* (again, now that it's listening: it may have been sent in between) */
    if (get(name, topic, line) && is(line, name)) found = 1;
    while (!found) {
        double left = end - now();
        if (secs >= 0 && left <= 0) break;
        r = poll(&p, 1, secs < 0 ? -1 : left > 1e6 ? 1000000000 : (int)(left * 1000) + 1);
        if (r < 0 && errno != EINTR) break;
        if (r > 0 && (n = recv(p.fd, line, LINE - 1, 0)) > 0) { line[n] = 0; found = is(line, name); }
    }
    unlink(my_socket);
    return !found;
}

static int cmd_listen(int argc, char **argv)         /* argv: listen TOPIC... */
{
    char line[LINE]; ssize_t n; int i, s = listener();
    if (s < 0) return die(listen_dir);
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc > 1) { for (i = 1; i < argc; i++) if (get(argv[i], strlen(argv[i]), line)) puts(line); }
    else {
        struct dirent **list; int k = scandir(state_dir, &list, visible, alphasort);
        for (i = 0; i < k; i++) if (get(list[i]->d_name, strlen(list[i]->d_name), line)) puts(line);
    }
    while ((n = recv(s, line, LINE - 1, 0)) > 0 || (n < 0 && errno == EINTR)) {
        if (n < 0) continue;
        line[n] = 0;
        for (i = 1; i < argc && !is(line, argv[i]); i++) ;
        if (argc == 1 || i < argc) puts(line);
    }
    unlink(my_socket);
    return 1;
}

static int usage(void)
{
    fprintf(stderr, "usage: event send TOPIC.STATE [KEY=VALUE...] | get TOPIC | wait TOPIC.STATE [SECONDS] | listen [TOPIC...]\n");
    return 2;
}

int main(int argc, char **argv)
{
    const char *run = getenv("EVENT_RUN"), *c = argc > 1 ? argv[1] : ""; int i;
    char line[LINE];
    if (!run) run = "/var/run/events";
    if (!(handlers = getenv("EVENT_HANDLERS"))) handlers = "/etc/events.d";
    if (strlen(run) > 40) { fprintf(stderr, "event: EVENT_RUN: too long\n"); return 2; }
    snprintf(state_dir, sizeof state_dir, "%s/state", run);
    snprintf(listen_dir, sizeof listen_dir, "%s/listeners", run);
    snprintf(lock_path, sizeof lock_path, "%s/lock", run);
    umask(022);
    mkdir(run, 0755); mkdir(state_dir, 0755); mkdir(listen_dir, 0755);

    if (!strcmp(c, "send") && argc > 2 && valid(argv[2], 1)) return cmd_send(argc - 1, argv + 1);
    if (!strcmp(c, "get") && argc == 3 && valid(argv[2], 0)) {
        if (!get(argv[2], strlen(argv[2]), line)) return 1;
        puts(line); return 0;
    }
    if (!strcmp(c, "wait") && (argc == 3 || argc == 4) && valid(argv[2], 1)) return cmd_wait(argv[2], argc == 4 ? atof(argv[3]) : -1);
    if (!strcmp(c, "listen")) {
        for (i = 2; i < argc; i++) if (!valid(argv[i], 0)) return usage();
        return cmd_listen(argc - 1, argv + 1);
    }
    return usage();
}
