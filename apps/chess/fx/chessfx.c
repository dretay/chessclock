/*
 * chessfx: the chess clock's screen, in C (apps/chess/c/chess.c draws into it): a picture of the whole screen
 * (cfx_background), and boxes of it put on the screen (cfx_show) as they change.
 *
 * The screen: XRGB8888, 800x480 (the Linux framebuffer; on a desktop a plain file). Built with CFX_PORT (a
 * microcontroller) there's no screen here: what changes goes to kp_row (kit/kit_port.h), the platform's.
 */
#ifndef CFX_PORT
#include <fcntl.h>
#ifdef __linux__
#include <linux/fb.h>
#endif
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#endif
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 800
#define H 480

static uint32_t *fb, *bg; static size_t fb_len; static int fb_stride = W;
/* the screen upside down (the device's ROTATE): what's drawn goes out turned round. cfx_rotate(1) before drawing. */
static int rot;
void cfx_rotate(int on) { rot = !!on; }
#ifdef CFX_PORT
void kp_row(int y, int x, const uint32_t *s, int n);
static void fb_row(int y, int x, const uint32_t *s, int n) { if (n > 0) kp_row(y, x, s, n); }
int cfx_open(const char *fbdev) { (void)fbdev; (void)fb; (void)fb_len; (void)fb_stride; (void)rot; bg = calloc(W * H, 4); return bg ? 0 : -1; }
#else
static void fb_row(int y, int x, const uint32_t *s, int n) {      /* n pixels of row y from x, to the screen */
    if (n <= 0) return;
    if (!rot) { memcpy(fb + y * fb_stride + x, s, (size_t)n * 4); return; }
    uint32_t *d = fb + (H - 1 - y) * fb_stride + (W - 1 - x); for (int i = 0; i < n; i++) *d-- = s[i];
}
int cfx_open(const char *fbdev) {
    int fd = open(fbdev, O_RDWR | O_CREAT, 0644);
    if (fd < 0) { perror(fbdev); return -1; }
#ifdef __linux__
    struct fb_var_screeninfo v; struct fb_fix_screeninfo f;
    if (ioctl(fd, FBIOGET_VSCREENINFO, &v) == 0) {
        if (ioctl(fd, FBIOGET_FSCREENINFO, &f)) { perror("fb ioctl"); return -1; }
        if (v.xres != W || v.yres != H || v.bits_per_pixel != 32) { fprintf(stderr, "chessfx: need %dx%d at 32 bpp\n", W, H); return -1; }
        fb_stride = (int)(f.line_length / 4); fb_len = f.line_length * H;
    } else
#endif
    { fb_len = W * H * 4; if (ftruncate(fd, (off_t)fb_len)) { perror("ftruncate"); return -1; } }
    fb = mmap(NULL, fb_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (fb == MAP_FAILED) { perror("mmap"); return -1; }
    bg = calloc(W * H, 4);
    return bg ? 0 : -1;
}
#endif
uint32_t *cfx_background(void) { return bg; }

/* A box of the picture onto the screen (w 0: all of it). */
void cfx_show(int x, int y, int w, int h) {
    if (w <= 0) { x = 0; y = 0; w = W; h = H; }
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > W) w = W - x;
    for (int j = y; j < y + h && j < H; j++) if (w > 0) fb_row(j, x, bg + j * W + x, w);
}
