/* webtouch: the web remote's presses over one WebSocket a viewer, rather than an HTTP request a press.
 *
 *   webtouch [PORT]      (default 8081)
 *
 * The page (apps/system/web/index.html) keeps a WebSocket open to ws://HOST:PORT/ and sends its presses as
 * text messages, lines "down X Y", "move X Y", "up X Y" (the screen's pixels), appended to /tmp/remote-touch
 * as the touch CGI does (cgi-bin/touch, still the page's way while the socket isn't open). Why: on the Pi
 * Zero's lossy WiFi (a third of the packets to it lost at times, Dec 2026) each request's new connection was
 * the slow part, a lost SYN a second's wait; and each press started a shell, 33-86 ms on the Pi.
 *
 * Only from the page's own site: a WebSocket isn't held to the browser's cross-site rules, so a request
 * whose Origin names another host than its Host is refused (and one without an Origin, from a program
 * rather than a browser, is let in: no visitor's browser to be used). With each press, the screen streams
 * (fbgrab-jpeg -m: /tmp/fbgrab-stream.PID) are told to look at once (SIGUSR1).
 *
 * Started by cgi-bin/screen when a viewer opens the page (start-stop-daemon, once); ends by itself after
 * IDLE_EXIT seconds with no one connected (so a new version is the one that runs next, and the Nano gets
 * its memory back). A viewer silent for CLIENT_TIMEOUT seconds is let go: the page sends an empty message
 * every 15 s. One process, poll(), at most MAX_CLIENTS.
 */
#define _DEFAULT_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define TOUCH "/tmp/remote-touch"
#define TOUCH_MAX 65536
#define MAX_CLIENTS 8
#define BUF 8192
#define IDLE_EXIT 120
#define CLIENT_TIMEOUT 45
#define HANDSHAKE_TIMEOUT 10

struct client { int fd, open; size_t n; time_t seen; uint8_t buf[BUF]; };
static struct client cl[MAX_CLIENTS];

/* ---- SHA-1 (FIPS 180-1), for the handshake's Sec-WebSocket-Accept only ---- */
#define ROL(v, b) (((v) << (b)) | ((v) >> (32 - (b))))
static void sha1(const uint8_t *msg, size_t len, uint8_t out[20])
{
    uint32_t h[5] = { 0x67452301, 0xEFCDAB89, 0x98BADCFE, 0x10325476, 0xC3D2E1F0 };
    uint8_t block[64];
    uint64_t bits = (uint64_t)len * 8;
    size_t total = ((len + 8) / 64 + 1) * 64;
    for (size_t off = 0; off < total; off += 64) {
        for (int i = 0; i < 64; i++) {
            size_t p = off + i;
            block[i] = p < len ? msg[p] : p == len ? 0x80 : p >= total - 8 ? (uint8_t)(bits >> (8 * (total - 1 - p))) : 0;
        }
        uint32_t w[80];
        for (int i = 0; i < 16; i++) w[i] = (uint32_t)block[4 * i] << 24 | block[4 * i + 1] << 16 | block[4 * i + 2] << 8 | block[4 * i + 3];
        for (int i = 16; i < 80; i++) w[i] = ROL(w[i - 3] ^ w[i - 8] ^ w[i - 14] ^ w[i - 16], 1);
        uint32_t a = h[0], b = h[1], c = h[2], d = h[3], e = h[4];
        for (int i = 0; i < 80; i++) {
            uint32_t f, k;
            if (i < 20) { f = (b & c) | (~b & d); k = 0x5A827999; }
            else if (i < 40) { f = b ^ c ^ d; k = 0x6ED9EBA1; }
            else if (i < 60) { f = (b & c) | (b & d) | (c & d); k = 0x8F1BBCDC; }
            else { f = b ^ c ^ d; k = 0xCA62C1D6; }
            uint32_t t = ROL(a, 5) + f + e + k + w[i];
            e = d; d = c; c = ROL(b, 30); b = a; a = t;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d; h[4] += e;
    }
    for (int i = 0; i < 5; i++) { out[4 * i] = h[i] >> 24; out[4 * i + 1] = h[i] >> 16; out[4 * i + 2] = h[i] >> 8; out[4 * i + 3] = h[i]; }
}

static void base64(const uint8_t *in, size_t n, char *out)
{
    static const char T[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16 | (i + 1 < n ? in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
        out[o++] = T[v >> 18 & 63]; out[o++] = T[v >> 12 & 63];
        out[o++] = i + 1 < n ? T[v >> 6 & 63] : '=';
        out[o++] = i + 2 < n ? T[v & 63] : '=';
    }
    out[o] = 0;
}

/* ---- presses ---- */

/* the screen streams to look again now (their PID files; one whose PID isn't an fbgrab-jpeg: left alone) */
static void wake_streams(void)
{
    DIR *d = opendir("/tmp");
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d))) {
        if (strncmp(e->d_name, "fbgrab-stream.", 14)) continue;
        int pid = atoi(e->d_name + 14);
        if (pid <= 1) continue;
        char path[64], comm[32] = "";
        snprintf(path, sizeof path, "/proc/%d/comm", pid);
        FILE *f = fopen(path, "r");
        if (!f) continue;
        if (fgets(comm, sizeof comm, f) && !strcmp(comm, "fbgrab-jpeg\n")) kill(pid, SIGUSR1);
        fclose(f);
    }
    closedir(d);
}

/* a number of 1 to 4 digits at *p, then a space or the end: its end, or NULL */
static const char *number(const char *p, const char *end)
{
    const char *s = p;
    while (p < end && isdigit((unsigned char)*p)) p++;
    return p > s && p - s <= 4 ? p : NULL;
}

/* a message's well-formed lines, appended to TOUCH; then the streams woken */
static void presses(const char *msg, size_t len)
{
    char out[BUF]; size_t o = 0;
    const char *p = msg, *end = msg + len;
    while (p < end) {
        const char *nl = memchr(p, '\n', end - p), *le = nl ? nl : end;
        const char *q = p; size_t k = 0;
        if (le - q >= 5 && !memcmp(q, "down ", 5)) k = 4;
        else if (le - q >= 5 && !memcmp(q, "move ", 5)) k = 4;
        else if (le - q >= 3 && !memcmp(q, "up ", 3)) k = 2;
        if (k) {
            const char *x = q + k + 1, *xe = number(x, le);
            const char *ye = xe && xe < le && *xe == ' ' ? number(xe + 1, le) : NULL;
            if (ye == le && o + (size_t)(le - q) + 1 < sizeof out) { memcpy(out + o, q, le - q); o += le - q; out[o++] = '\n'; }
        }
        p = nl ? nl + 1 : end;
    }
    if (!o) return;
    struct stat st;
    int fl = O_WRONLY | O_CREAT | O_APPEND;
    if (!stat(TOUCH, &st) && st.st_size > TOUCH_MAX) fl |= O_TRUNC;     /* (kept small: the apps start again from the top) */
    int fd = open(TOUCH, fl, 0644);
    if (fd >= 0) { ssize_t w = write(fd, out, o); (void)w; close(fd); }
    wake_streams();
}

/* ---- WebSocket ---- */

static void drop(struct client *c) { close(c->fd); c->fd = -1; c->open = 0; c->n = 0; }

static int send_all(int fd, const void *b, size_t n)
{
    const uint8_t *p = b;
    while (n) { ssize_t w = send(fd, p, n, MSG_NOSIGNAL); if (w <= 0) return -1; p += w; n -= (size_t)w; }
    return 0;
}

/* a header's value in the request (case ignored), into v; 0 if it isn't there */
static int header(const char *req, const char *name, char *v, size_t vn)
{
    size_t nl = strlen(name);
    for (const char *p = strstr(req, "\r\n"); p; p = strstr(p + 2, "\r\n")) {
        const char *h = p + 2;
        if (!strncasecmp(h, name, nl) && h[nl] == ':') {
            h += nl + 1; while (*h == ' ' || *h == '\t') h++;
            const char *e = strstr(h, "\r\n"); size_t n = e ? (size_t)(e - h) : strlen(h);
            while (n && (h[n - 1] == ' ' || h[n - 1] == '\t')) n--;
            if (n >= vn) return 0;
            memcpy(v, h, n); v[n] = 0; return 1;
        }
    }
    return 0;
}

/* the host of "HOST[:PORT]", "[V6]:PORT" or "http://HOST:PORT", lowercase, into out */
static void host_of(const char *s, char *out, size_t on)
{
    const char *p = strstr(s, "://"); p = p ? p + 3 : s;
    size_t n;
    if (*p == '[') { const char *e = strchr(p, ']'); n = e ? (size_t)(e - p + 1) : strlen(p); }
    else n = strcspn(p, ":/");
    if (n >= on) n = on - 1;
    for (size_t i = 0; i < n; i++) out[i] = (char)tolower((unsigned char)p[i]);
    out[n] = 0;
}

static void refuse(struct client *c, const char *status)
{
    char r[128]; int n = snprintf(r, sizeof r, "HTTP/1.1 %s\r\nContent-Length: 0\r\nConnection: close\r\n\r\n", status);
    send_all(c->fd, r, (size_t)n); drop(c);
}

/* the request so far: the handshake once its headers are in */
static void handshake(struct client *c)
{
    c->buf[c->n < BUF ? c->n : BUF - 1] = 0;
    char *req = (char *)c->buf, *end = strstr(req, "\r\n\r\n");
    if (!end) { if (c->n >= BUF - 1) refuse(c, "431 Request Header Fields Too Large"); return; }
    size_t used = (size_t)(end + 4 - req);
    *end = 0;
    char key[64], up[32], host[256], origin[256], h1[256], h2[256];
    if (strncmp(req, "GET ", 4) || !header(req, "Upgrade", up, sizeof up) || strcasecmp(up, "websocket") ||
        !header(req, "Sec-WebSocket-Key", key, sizeof key) || !header(req, "Host", host, sizeof host)) {
        refuse(c, "400 Bad Request"); return;
    }
    if (header(req, "Origin", origin, sizeof origin)) {
        host_of(origin, h1, sizeof h1); host_of(host, h2, sizeof h2);
        if (strcmp(h1, h2)) { refuse(c, "403 Forbidden"); return; }
    }
    char cat[128]; uint8_t dig[20]; char acc[32];
    snprintf(cat, sizeof cat, "%s258EAFA5-E914-47DA-95CA-C5AB0DC85B11", key);
    sha1((const uint8_t *)cat, strlen(cat), dig); base64(dig, 20, acc);
    char r[256];
    int n = snprintf(r, sizeof r, "HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                                  "Sec-WebSocket-Accept: %s\r\n\r\n", acc);
    if (send_all(c->fd, r, (size_t)n)) { drop(c); return; }
    c->open = 1;
    memmove(c->buf, c->buf + used, c->n - used); c->n -= used;
}

/* the frames in the buffer: presses from text frames, a pong for a ping, closing for a close */
static void frames(struct client *c)
{
    for (;;) {
        if (c->n < 2) return;
        uint8_t *b = c->buf;
        int fin = b[0] & 0x80, op = b[0] & 0x0f, masked = b[1] & 0x80;
        uint64_t len = b[1] & 0x7f; size_t h = 2;
        if (len == 126) { if (c->n < 4) return; len = (uint64_t)b[2] << 8 | b[3]; h = 4; }
        else if (len == 127) { drop(c); return; }                         /* (nothing the page sends is that long) */
        if (!masked || !fin || len > BUF - 14) { drop(c); return; }       /* (a browser masks; the page never fragments) */
        if (c->n < h + 4 + len) return;
        uint8_t *m = b + h, *d = b + h + 4;
        for (uint64_t i = 0; i < len; i++) d[i] ^= m[i & 3];
        if (op == 1) presses((const char *)d, (size_t)len);
        else if (op == 9) {                                               /* ping: the same back */
            uint8_t hd[4] = { 0x8a, (uint8_t)len }; size_t hn = 2;
            if (len >= 126) { hd[1] = 126; hd[2] = (uint8_t)(len >> 8); hd[3] = (uint8_t)len; hn = 4; }
            if (send_all(c->fd, hd, hn) || send_all(c->fd, d, (size_t)len)) { drop(c); return; }
        } else if (op == 8) {
            uint8_t bye[2] = { 0x88, 0 }; send_all(c->fd, bye, 2); drop(c); return;
        }
        size_t used = h + 4 + (size_t)len;
        memmove(c->buf, c->buf + used, c->n - used); c->n -= used;
    }
}

int main(int argc, char **argv)
{
    int port = argc > 1 ? atoi(argv[1]) : 8081;
    signal(SIGPIPE, SIG_IGN);
    int ls = socket(AF_INET6, SOCK_STREAM, 0), one = 1, zero = 0;
    if (ls < 0) { perror("socket"); return 1; }
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    setsockopt(ls, IPPROTO_IPV6, IPV6_V6ONLY, &zero, sizeof zero);    /* (IPv4 too) */
    struct sockaddr_in6 a; memset(&a, 0, sizeof a);
    a.sin6_family = AF_INET6; a.sin6_addr = in6addr_any; a.sin6_port = htons((uint16_t)port);
    if (bind(ls, (struct sockaddr *)&a, sizeof a) || listen(ls, 8)) { perror("webtouch: bind"); return 1; }
    for (int i = 0; i < MAX_CLIENTS; i++) cl[i].fd = -1;
    time_t last = time(NULL);
    for (;;) {
        struct pollfd p[MAX_CLIENTS + 1]; int map[MAX_CLIENTS + 1], np = 0, nclients = 0;
        p[np].fd = ls; p[np].events = POLLIN; map[np++] = -1;
        time_t now = time(NULL);
        for (int i = 0; i < MAX_CLIENTS; i++) {
            if (cl[i].fd < 0) continue;
            if (now - cl[i].seen > (cl[i].open ? CLIENT_TIMEOUT : HANDSHAKE_TIMEOUT)) { drop(&cl[i]); continue; }
            p[np].fd = cl[i].fd; p[np].events = POLLIN; map[np++] = i; nclients++;
        }
        if (nclients) last = now;
        else if (now - last > IDLE_EXIT) return 0;
        if (poll(p, (nfds_t)np, 5000) < 0) { if (errno == EINTR) continue; perror("poll"); return 1; }
        now = time(NULL);
        if (p[0].revents & POLLIN) {
            int fd = accept(ls, NULL, NULL);
            if (fd >= 0) {
                int i = 0; while (i < MAX_CLIENTS && cl[i].fd >= 0) i++;
                if (i == MAX_CLIENTS) close(fd);
                else {
                    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
                    cl[i].fd = fd; cl[i].open = 0; cl[i].n = 0; cl[i].seen = now;
                }
            }
        }
        for (int k = 1; k < np; k++) {
            struct client *c = &cl[map[k]];
            if (c->fd < 0 || !(p[k].revents & (POLLIN | POLLHUP | POLLERR))) continue;
            ssize_t r = recv(c->fd, c->buf + c->n, BUF - 1 - c->n, 0);
            if (r <= 0) { drop(c); continue; }
            c->n += (size_t)r; c->seen = now;
            if (!c->open) handshake(c);
            if (c->fd >= 0 && c->open) frames(c);
            if (c->fd >= 0 && c->n >= BUF - 1) drop(c);                     /* (a frame too big to finish) */
        }
    }
}
