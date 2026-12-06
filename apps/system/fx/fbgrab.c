/* fbgrab: the screen, small, as text, for the Mac's Remote mirror (tools/preview/remote.py) over the USB console.
 *
 *   fbgrab [FILE]      (default /dev/fb0; FILE: a raw 800x480 BGRX file, for testing on a desktop)
 *
 * The screen at half size (400x240, each pixel the average of a 2x2 square: text stays legible), as RGB565
 * little-endian, zlib-compressed (level 1: quick on the ARM9), base64, between two lines:
 *
 *   FBGRAB 400 240 <compressed bytes>
 *   <base64, 76 a line>
 *   FBEND
 *
 * or just "FBSAME" when it's the same picture as last time (/tmp/fbgrab.last keeps its hash), so a screen
 * that isn't moving (Settings, the app picker) costs a line, not a picture. Memory: about 400 KB.
 *
 * Built with -DWITH_JPEG -ljpeg (fbgrab-jpeg, when the base system has libjpeg): the same picture as a
 * JPEG instead ("FBJPEG 400 240 <bytes>"), about a fifth the size of the zlib one for a moving scene, so
 * the mirror keeps up (the USB console carries about 200 KB/s).
 *
 * And fbgrab-jpeg only, for the web remote (apps/system/web/cgi-bin/screen):
 *
 *   fbgrab-jpeg -m MS [-f] [FILE]
 *
 * the screen as the parts of an MJPEG stream (multipart/x-mixed-replace, boundary "frame": the CGI script
 * writes the HTTP header and the first boundary), going on until whoever reads it goes away. It looks every
 * MS milliseconds and sends a picture when the screen has changed, and one every 10 s when it hasn't (so a
 * browser that's gone is noticed: the write fails and this ends). -f: the whole screen, 800x480, not half.
 * /tmp/fbgrab.last isn't touched: the Mac's mirror can run beside it. MS is from one look to the next (the
 * time a picture takes counts in it), and a viewer slower than that slows it down (the write waits).
 *
 * With -f, where the board has a hardware JPEG encoder (the Pi's VideoCore: /dev/video31, V4L2's
 * bcm2835-codec-encode_image), that encodes: the screen copied in as it is (BGRX), about 20 ms a picture
 * against 155 on the Pi Zero's CPU (copying the screen pixel by pixel, 60 ms, and libjpeg, 95: measured
 * 5 Dec 2026). The screen is copied to memory first and compared with the last look there (reading the
 * framebuffer itself is slow), so an unchanged screen costs a copy. Elsewhere (the Nano), libjpeg.
 *
 * Better, where the screen is a KMS one (the Pi: vc4, /dev/dri/card0) and the encoder takes dma-bufs: the
 * encoder reads the screen's own buffer (exported by DRM as a dma-buf: the framebuffer on the display's
 * CRTC, which is /dev/fb0's), so the CPU copies nothing; and whether the screen changed is told from the
 * JPEG (the same picture always encodes the same: its bytes are compared, about 40 KB, not the screen's
 * 1.5 MB). If any of that isn't there, the copying way above.
 *
 * A screen that hasn't changed for IDLE_SECS is looked at only every IDLE_MS (a look costs the Pi about a
 * tenth of its CPU at ten a second), and SIGUSR1 looks at once, and at full speed again: the web remote's
 * touch script sends it with each press (to the PIDs in /tmp/fbgrab-stream.PID, which each stream makes,
 * and takes away when it ends), so the answer to a tap shows without waiting.
 */
#define _DEFAULT_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <zlib.h>
#ifdef WITH_JPEG
#include <jpeglib.h>
#endif
#ifdef __linux__
#include <linux/fb.h>
#include <linux/videodev2.h>
#include <sys/ioctl.h>
#include <drm/drm.h>
#include <drm/drm_mode.h>
#endif

#define W 800
#define H 480
#define LAST "/tmp/fbgrab.last"
#define KEEPALIVE_SECS 10
#define IDLE_SECS 2
#define IDLE_MS 250

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/* The screen at 1/s size (s: 1 or 2, each pixel then the average of an s x s square) into rgb (R, G, B) and,
 * if px isn't NULL, px (RGB565). Its hash: FNV-1a over the RGB565 picture. */
static uint32_t shrink(const uint8_t *fb, size_t stride, int s, uint8_t *rgb, uint16_t *px)
{
    int ow = W / s, oh = H / s;
    uint32_t hash = 2166136261u;
    for (int y = 0; y < oh; y++) {
        const uint8_t *r0 = fb + (size_t)(s * y) * stride, *r1 = r0 + (s == 2 ? stride : 0);
        for (int x = 0; x < ow; x++) {
            unsigned bl, g, r;
            if (s == 2) {
                const uint8_t *a = r0 + 8 * x, *b = r1 + 8 * x;  /* B, G, R, X */
                bl = (a[0] + a[4] + b[0] + b[4]) >> 2; g = (a[1] + a[5] + b[1] + b[5]) >> 2; r = (a[2] + a[6] + b[2] + b[6]) >> 2;
            } else {
                const uint8_t *a = r0 + 4 * x;
                bl = a[0]; g = a[1]; r = a[2];
            }
            uint16_t v = (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (bl >> 3));
            if (px) px[y * ow + x] = v;
            uint8_t *o = rgb + 3 * (y * ow + x); o[0] = (uint8_t)r; o[1] = (uint8_t)g; o[2] = (uint8_t)bl;
            hash = (hash ^ (v & 0xff)) * 16777619u; hash = (hash ^ (v >> 8)) * 16777619u;
        }
    }
    return hash;
}

#ifdef WITH_JPEG
/* rgb (ow x oh) as a JPEG in memory: *z (free it), its length returned */
static unsigned long encode(const uint8_t *rgb, int ow, int oh, int quality, unsigned char **z)
{
    struct jpeg_compress_struct c; struct jpeg_error_mgr e;
#if JPEG_LIB_VERSION >= 90
    size_t zlen = 0;                                      /* (libjpeg 9's jpeg_mem_dest; jpeg-turbo's is unsigned long) */
#else
    unsigned long zlen = 0;
#endif
    *z = NULL;
    c.err = jpeg_std_error(&e); jpeg_create_compress(&c);
    jpeg_mem_dest(&c, z, &zlen);
    c.image_width = ow; c.image_height = oh; c.input_components = 3; c.in_color_space = JCS_RGB;
    jpeg_set_defaults(&c); jpeg_set_quality(&c, quality, TRUE);
    c.dct_method = JDCT_IFAST;                            /* (integer, the quickest: no FPU here) */
    jpeg_start_compress(&c, TRUE);
    while (c.next_scanline < c.image_height) { JSAMPROW row = (JSAMPROW)rgb + c.next_scanline * ow * 3; jpeg_write_scanlines(&c, &row, 1); }
    jpeg_finish_compress(&c); jpeg_destroy_compress(&c);
    return (unsigned long)zlen;
}

static double now_secs(void)
{
    struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

#ifdef __linux__
#define HW_JPEG "/dev/video31"

/* The hardware JPEG encoder (V4L2 memory-to-memory, multi-planar): one buffer each way. Its input either
   mapped (and the screen copied in), or the screen's own buffer, a dma-buf (dmabuf >= 0: nothing copied). */
struct hw { int fd; uint8_t *in, *out; uint32_t bpl; int dmabuf; size_t dmabuf_len; };

/* The screen's buffer as a dma-buf: the framebuffer on a CRTC that's showing an 800x480 one (DRM's fbdev
   emulation's, the same memory as /dev/fb0). -1 if there's no DRM, or it won't say (GETFB2 gives handles
   only to the DRM master or root). *pitch: its bytes a row. */
static int screen_dmabuf(uint32_t *pitch, size_t *len)
{
    int card = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    if (card < 0) return -1;
    int out = -1;
    struct drm_mode_card_res res; memset(&res, 0, sizeof res);
    if (ioctl(card, DRM_IOCTL_MODE_GETRESOURCES, &res) || !res.count_crtcs) goto done;
    uint32_t crtcs[16]; uint32_t n = res.count_crtcs < 16 ? res.count_crtcs : 16;
    struct drm_mode_card_res res2; memset(&res2, 0, sizeof res2);
    res2.count_crtcs = n; res2.crtc_id_ptr = (uint64_t)(uintptr_t)crtcs;
    if (ioctl(card, DRM_IOCTL_MODE_GETRESOURCES, &res2)) goto done;
    for (uint32_t i = 0; i < n && out < 0; i++) {
        struct drm_mode_crtc c; memset(&c, 0, sizeof c); c.crtc_id = crtcs[i];
        if (ioctl(card, DRM_IOCTL_MODE_GETCRTC, &c) || !c.fb_id) continue;
        struct drm_mode_fb_cmd2 f; memset(&f, 0, sizeof f); f.fb_id = c.fb_id;
        if (ioctl(card, DRM_IOCTL_MODE_GETFB2, &f) || !f.handles[0]) continue;
        if (f.width == W && f.height == H && f.pixel_format == 0x34325258 /* XR24: B, G, R, X in memory */) {
            struct drm_prime_handle p; memset(&p, 0, sizeof p);
            p.handle = f.handles[0]; p.flags = DRM_CLOEXEC | DRM_RDWR;
            if (!ioctl(card, DRM_IOCTL_PRIME_HANDLE_TO_FD, &p)) {
                off_t sz = lseek(p.fd, 0, SEEK_END);
                if (sz >= (off_t)f.pitches[0] * H) { out = p.fd; *pitch = f.pitches[0]; *len = (size_t)sz; }
                else close(p.fd);
            }
        }
        struct drm_gem_close gc; memset(&gc, 0, sizeof gc); gc.handle = f.handles[0];
        ioctl(card, DRM_IOCTL_GEM_CLOSE, &gc);
    }
done:
    close(card);
    return out;
}

static int hw_open(struct hw *h, int quality, int dmabuf, uint32_t pitch, size_t dmabuf_len)
{
    h->dmabuf = dmabuf; h->dmabuf_len = dmabuf_len;
    h->fd = open(HW_JPEG, O_RDWR);
    if (h->fd < 0) return -1;
    struct v4l2_capability cap;
    if (ioctl(h->fd, VIDIOC_QUERYCAP, &cap) || !strstr((const char *)cap.card, "encode_image")) goto fail;
    struct v4l2_format o; memset(&o, 0, sizeof o);
    o.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE; o.fmt.pix_mp.width = W; o.fmt.pix_mp.height = H;
    o.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_BGR32; o.fmt.pix_mp.num_planes = 1;
    o.fmt.pix_mp.plane_fmt[0].bytesperline = dmabuf >= 0 ? pitch : W * 4;
    if (ioctl(h->fd, VIDIOC_S_FMT, &o) || o.fmt.pix_mp.pixelformat != V4L2_PIX_FMT_BGR32 || o.fmt.pix_mp.width != W) goto fail;
    if (dmabuf >= 0 && o.fmt.pix_mp.plane_fmt[0].bytesperline != pitch) goto fail;   /* (it wants its own row length: copy) */
    h->bpl = o.fmt.pix_mp.plane_fmt[0].bytesperline;
    struct v4l2_format c; memset(&c, 0, sizeof c);
    c.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE; c.fmt.pix_mp.width = W; c.fmt.pix_mp.height = H;
    c.fmt.pix_mp.pixelformat = V4L2_PIX_FMT_JPEG; c.fmt.pix_mp.num_planes = 1; c.fmt.pix_mp.plane_fmt[0].sizeimage = 512 * 1024;
    if (ioctl(h->fd, VIDIOC_S_FMT, &c)) goto fail;
    struct v4l2_control q = { V4L2_CID_JPEG_COMPRESSION_QUALITY, quality };
    ioctl(h->fd, VIDIOC_S_CTRL, &q);                     /* (its default, if it won't) */
    for (int t = 0; t < 2; t++) {
        int type = t ? V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE : V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE;
        struct v4l2_requestbuffers rb; memset(&rb, 0, sizeof rb);
        int imported = !t && dmabuf >= 0;               /* (its input: the screen's buffer, nothing to map) */
        rb.count = 1; rb.type = type; rb.memory = imported ? V4L2_MEMORY_DMABUF : V4L2_MEMORY_MMAP;
        if (ioctl(h->fd, VIDIOC_REQBUFS, &rb) || rb.count < 1) goto fail;
        if (imported) { if (ioctl(h->fd, VIDIOC_STREAMON, &type)) goto fail; continue; }
        struct v4l2_plane p; memset(&p, 0, sizeof p);
        struct v4l2_buffer b; memset(&b, 0, sizeof b);
        b.type = type; b.memory = V4L2_MEMORY_MMAP; b.m.planes = &p; b.length = 1;
        if (ioctl(h->fd, VIDIOC_QUERYBUF, &b)) goto fail;
        void *m = mmap(NULL, p.length, PROT_READ | PROT_WRITE, MAP_SHARED, h->fd, p.m.mem_offset);
        if (m == MAP_FAILED) goto fail;
        if (t) h->out = m; else h->in = m;
        if (ioctl(h->fd, VIDIOC_STREAMON, &type)) goto fail;
    }
    return 0;
fail:
    close(h->fd); h->fd = -1;
    return -1;
}

/* an ioctl, again when a signal cut it short (SIGUSR1, a press: it's there to end the wait between looks,
   and has no SA_RESTART, so a DQBUF waiting for the encoder got EINTR, and the stream ended) */
static int xioctl(int fd, unsigned long req, void *arg)
{
    int r;
    do r = ioctl(fd, req, arg); while (r == -1 && errno == EINTR);
    return r;
}

/* bgrx (W x H, stride bytes a row; NULL: the screen's dma-buf) as a JPEG: in h->out, its length returned;
   -1: the encoder failed */
static long hw_encode(struct hw *h, const uint8_t *bgrx, size_t stride)
{
    struct v4l2_plane pi, po; memset(&pi, 0, sizeof pi); memset(&po, 0, sizeof po);
    struct v4l2_buffer bi, bo; memset(&bi, 0, sizeof bi); memset(&bo, 0, sizeof bo);
    bi.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE; bi.m.planes = &pi; bi.length = 1;
    if (h->dmabuf >= 0) {
        bi.memory = V4L2_MEMORY_DMABUF; pi.m.fd = h->dmabuf; pi.length = (uint32_t)h->dmabuf_len;
    } else {
        for (int y = 0; y < H; y++) memcpy(h->in + (size_t)y * h->bpl, bgrx + (size_t)y * stride, W * 4);
        bi.memory = V4L2_MEMORY_MMAP;
    }
    pi.bytesused = h->bpl * H;
    bo.type = V4L2_BUF_TYPE_VIDEO_CAPTURE_MPLANE; bo.memory = V4L2_MEMORY_MMAP; bo.m.planes = &po; bo.length = 1;
    if (xioctl(h->fd, VIDIOC_QBUF, &bi) || xioctl(h->fd, VIDIOC_QBUF, &bo) || xioctl(h->fd, VIDIOC_DQBUF, &bo)) return -1;
    struct v4l2_plane pd; struct v4l2_buffer bd; memset(&pd, 0, sizeof pd); memset(&bd, 0, sizeof bd);
    bd.type = V4L2_BUF_TYPE_VIDEO_OUTPUT_MPLANE; bd.memory = bi.memory; bd.m.planes = &pd; bd.length = 1;
    if (xioctl(h->fd, VIDIOC_DQBUF, &bd)) return -1;
    return (bo.flags & V4L2_BUF_FLAG_ERROR) ? -1 : (long)po.bytesused;
}
#endif

/* one part of the stream; nonzero: the viewer went away */
static int send_part(const unsigned char *z, unsigned long zlen)
{
    printf("Content-Type: image/jpeg\r\nContent-Length: %lu\r\n\r\n", zlen);
    fwrite(z, 1, zlen, stdout);
    fputs("\r\n--frame\r\n", stdout);                  /* (the next boundary at once: browsers show a part when it ends) */
    return fflush(stdout) || ferror(stdout);
}

/* wait out the rest of the period that started at t0: ms, or IDLE_MS when nothing has changed since
 * `changed` for IDLE_SECS. A signal (SIGUSR1: a press) ends the wait. */
static void pace(double t0, double changed, int ms)
{
    if (t0 - changed > IDLE_SECS && ms < IDLE_MS) ms = IDLE_MS;
    double left = t0 + ms / 1000.0 - now_secs();
    if (left > 0) usleep((useconds_t)(left * 1e6));
}

static volatile sig_atomic_t poked;
static void wake(int sig) { (void)sig; poked = 1; }

static char pidfile[64];
static void unlink_pidfile(void) { if (pidfile[0]) unlink(pidfile); }
static void ended(int sig) { (void)sig; unlink_pidfile(); _exit(0); }

/* -m: the MJPEG stream, until stdout goes away */
static int stream(const uint8_t *fb, size_t stride, int s, int ms)
{
    double sent = -1e9, changed = now_secs();
    struct sigaction sa; memset(&sa, 0, sizeof sa);
    sa.sa_handler = wake;                                 /* (no SA_RESTART: the wait ends) */
    sigaction(SIGUSR1, &sa, NULL);
    /* (the viewer gone: the write fails, rather than SIGPIPE ending it before the PID file goes) */
    signal(SIGPIPE, SIG_IGN); signal(SIGTERM, ended); signal(SIGHUP, ended); signal(SIGINT, ended);
    snprintf(pidfile, sizeof pidfile, "/tmp/fbgrab-stream.%d", (int)getpid());
    FILE *pf = fopen(pidfile, "w");
    if (pf) fclose(pf); else pidfile[0] = 0;
    atexit(unlink_pidfile);
#ifdef __linux__
    struct hw h;
    uint32_t pitch = 0; size_t dlen = 0;
    int dmabuf = s == 1 && !getenv("FBGRAB_NO_DMABUF") ? screen_dmabuf(&pitch, &dlen) : -1;
    if (dmabuf >= 0 && hw_open(&h, 75, dmabuf, pitch, dlen)) { close(dmabuf); dmabuf = -1; }
    if (dmabuf >= 0) {
        /* the encoder reads the screen itself; a change is a different JPEG */
        fprintf(stderr, "fbgrab: the encoder reads the screen (dma-buf)\n");
        size_t cap = 512 * 1024;
        unsigned char *last = malloc(cap); long last_n = -1;
        if (!last) { fprintf(stderr, "fbgrab: out of memory\n"); return 1; }
        for (;;) {
            double t = now_secs();
            long n = hw_encode(&h, NULL, 0);
            if (n < 0) { fprintf(stderr, "fbgrab: the hardware encoder failed\n"); return 1; }
            int differs = n != last_n || memcmp(h.out, last, (size_t)n) != 0;
            if (differs || poked) changed = t;
            poked = 0;
            if (differs || t - sent >= KEEPALIVE_SECS) {
                if (send_part(h.out, (unsigned long)n)) return 0;
                if ((size_t)n <= cap) { memcpy(last, h.out, (size_t)n); last_n = n; } else last_n = -1;
                sent = t;
            }
            pace(t, changed, ms);
        }
    }
    if (s == 1 && !hw_open(&h, 75, -1, 0, 0)) {
        size_t len = stride * H;
        uint8_t *cur = malloc(len), *prev = calloc(1, len);
        if (!cur || !prev) { fprintf(stderr, "fbgrab: out of memory\n"); return 1; }
        for (;;) {
            double t = now_secs();
            memcpy(cur, fb, len);
            int differs = memcmp(cur, prev, len) != 0;
            if (differs || poked) changed = t;
            poked = 0;
            if (differs || t - sent >= KEEPALIVE_SECS) {
                long n = hw_encode(&h, cur, stride);
                if (n < 0) { fprintf(stderr, "fbgrab: the hardware encoder failed\n"); return 1; }
                if (send_part(h.out, (unsigned long)n)) return 0;
                uint8_t *x = prev; prev = cur; cur = x; sent = t;
            }
            pace(t, changed, ms);
        }
    }
#endif
    int ow = W / s, oh = H / s;
    uint8_t *rgb = malloc((size_t)ow * oh * 3);
    if (!rgb) { fprintf(stderr, "fbgrab: out of memory\n"); return 1; }
    uint32_t last = 0;
    for (;;) {
        double t = now_secs();
        uint32_t hash = shrink(fb, stride, s, rgb, NULL);
        if (hash != last || poked) changed = t;
        poked = 0;
        if (hash != last || t - sent >= KEEPALIVE_SECS) {
            unsigned char *z; unsigned long zlen = encode(rgb, ow, oh, s == 1 ? 80 : 72, &z);
            int gone = send_part(z, zlen);
            free(z);
            if (gone) return 0;
            last = hash; sent = t;
        }
        pace(t, changed, ms);
    }
}
#endif

int main(int argc, char **argv)
{
    int s = 2, ms = 0, opt;
    signal(SIGUSR1, SIG_IGN);                             /* (the touch script's killall -USR1 fbgrab-jpeg: not an end) */
    while ((opt = getopt(argc, argv, "fm:")) != -1) {
        if (opt == 'f') s = 1;
        else if (opt == 'm') ms = atoi(optarg);
        else { fprintf(stderr, "usage: fbgrab [-m MS [-f]] [FILE]\n"); return 2; }
    }
#ifndef WITH_JPEG
    if (ms) { fprintf(stderr, "fbgrab: -m needs fbgrab-jpeg\n"); return 2; }
    (void)s;
#endif
    if (ms && ms < 20) ms = 20;
    const char *path = optind < argc ? argv[optind] : "/dev/fb0";
    int fd = open(path, O_RDONLY);
    if (fd < 0) { perror(path); return 1; }
    size_t stride = W * 4, len = stride * H;
#ifdef __linux__
    struct stat st;
    if (!fstat(fd, &st) && S_ISCHR(st.st_mode)) {
        struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
        if (ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &f)) { perror("fb ioctl"); return 1; }
        if (v.xres != W || v.yres != H || v.bits_per_pixel != 32) { fprintf(stderr, "fbgrab: need %dx%d at 32 bpp\n", W, H); return 1; }
        stride = f.line_length; len = stride * H;
    }
#endif
    const uint8_t *fb = mmap(NULL, len, PROT_READ, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) { perror("mmap"); return 1; }
#ifdef WITH_JPEG
    if (ms) return stream(fb, stride, s, ms);
#endif

    /* one picture, half size, for the Mac */
    enum { OW = W / 2, OH = H / 2 };
    static uint16_t px[OW * OH];
    static uint8_t rgb[OW * OH * 3];
    uint32_t hash = shrink(fb, stride, 2, rgb, px);
    munmap((void *)fb, len); close(fd);

    uint32_t last = 0;
    FILE *lf = fopen(LAST, "r");
    if (lf) { if (fscanf(lf, "%u", &last) != 1) last = 0; fclose(lf); }
    if (last == hash) { puts("FBSAME"); return 0; }

#ifdef WITH_JPEG
    unsigned char *z;
    unsigned long zlen = encode(rgb, OW, OH, 72, &z);
    printf("FBJPEG %d %d %lu\n", OW, OH, zlen);
#else
    uLongf zlen = compressBound(sizeof px);
    uint8_t *z = malloc(zlen);
    if (!z || compress2(z, &zlen, (const Bytef *)px, sizeof px, 1) != Z_OK) { fprintf(stderr, "fbgrab: compress failed\n"); return 1; }
    printf("FBGRAB %d %d %lu\n", OW, OH, (unsigned long)zlen);
#endif
    char line[80]; int n = 0;
    for (unsigned long i = 0; i < zlen; i += 3) {
        uint32_t v = (uint32_t)z[i] << 16 | (i + 1 < zlen ? (uint32_t)z[i + 1] << 8 : 0) | (i + 2 < zlen ? z[i + 2] : 0);
        line[n++] = B64[v >> 18 & 63]; line[n++] = B64[v >> 12 & 63];
        line[n++] = i + 1 < zlen ? B64[v >> 6 & 63] : '=';
        line[n++] = i + 2 < zlen ? B64[v & 63] : '=';
        if (n >= 76) { line[n] = 0; puts(line); n = 0; }
    }
    if (n) { line[n] = 0; puts(line); }
    puts("FBEND");
    free(z);
    lf = fopen(LAST, "w");                               /* (only once it's all out) */
    if (lf) { fprintf(lf, "%u\n", hash); fclose(lf); }
    return 0;
}
