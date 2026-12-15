/*
 * Ant farm, in C: apps/antfarm/antfarm.py ported, for the builds without Python (the Mac's native build, and
 * microcontrollers: stm32/ APP=antfarm). Both apps draw the scene with ../fx/antfx.c.
 * The bar, labels and Settings use the kit (kit/) here and Pillow in Python.
 *
 * Kept in step with antfarm.py by hand: its functions are here under the same names, in the same order.
 * Different on purpose:
 *   - its own random sequence (not Python's), so a farm grows differently from the same seed;
 *   - the farm is saved as farm-c.bin (its own format), not farm.json; farm.json is read once, the first time
 *     (the same farm goes on when the frame changes over to this one);
 *   - after Settings the farm is drawn again rather than put back.
 *
 * Environment (the Mac): as antfarm.py's: ANT_FB, ANT_EVENT_EVERY, ANT_EVENTS, ANT_BROOD_X, APP_SIM, APP_NOW,
 * APP_SEED, APP_DATA, VACATION_TOUCH_PIPE.
 */
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include "kit.h"
#include "kit_port.h"
#include "facts_gen.h"

/* ../fx/antfx.c */
int afx_open(const char *fbdev);
void afx_rotate(int on);
uint32_t *afx_background(void);
void afx_show(int x, int y, int w, int h);
void afx_sand(int x0, int y0, int x1, int y1);
void afx_carve(float x, float y, float r, int to_screen);
void afx_ants_clear(void);
void afx_ant(float x, float y, float ang, float phase, float size, int carry, uint32_t carry_rgb, int kind);
void afx_style(uint32_t tint, float pale, int top);
void afx_rain(double now);
void afx_limit(int y);
void afx_overlay(int x, int y, int w, int h, const uint8_t *rgba);
void afx_frame(void);
void afx_forget(void);

#define W KIT_W
#define H KIT_H
#define TAU 6.283185307179586
#define PI 3.141592653589793

/* the farm: the whole screen but a bar along the bottom; sky above the ground, sand below */
#define BAR_H 52
#define GX0 0
#define GY0 0
#define GX1 W
#define GY1 (H - BAR_H)
#define SURF 82
#define MARGIN 14
#define STEP 4.0f
#define TUNNEL_R 7.5f
#define SURF_STEP 10
#define NS ((GX1 - GX0 - 16) / SURF_STEP + 1)
#define MOUND_CELL 4
#define MOUND_N ((GX1 - GX0) / MOUND_CELL + 1)
#define FPS 15
#define ANT_SIZE 1.91f
#define LIFT 5
#define MAX_ANTS 36
#define BROOD_SECS (15 * 60)
#define LAY_SECS (6 * 60)
#define FACT_SECS 40
#define DIGS_PER_HOUR 150
#define FULL 1800
#define NEWS_SECS 10
#define TRAIL_SECS 90
#define TRAIL_MAX 260
#define CALLOW_SECS (20 * 60)
#define SPARKLE_SECS 1.6
#define RAIN_SECS 120
static double EVENT_EVERY[2] = { 20 * 60, 40 * 60 }, BROOD_X = 1;
static const double FOOD_EVERY[2] = { 180, 480 }, FOOD_SOON[2] = { 30, 90 };
#define BAR_TOP 0x33251cu
#define BAR_LOW 0x17130fu
#define GOLD 0xffc850u
#define GOLD_TEXT 0x1e1408u

/* ------------------------------------------------------------------ the farm */
#define MAXN 4096
#define MAXDEG 8
#define GRID_W 52
#define GRID_H 32
#define MAXTIPS 16
#define MAXROOMS 48
#define MAXCRUMBS 8
#define MAXPANTRY 48
#define MAXBROOD 16
#define MAXFRESH 128
#define MAXCREW 64
#define MAXCHAIN 30
#define MAXHOME 64

enum { R_QUEEN, R_NURSERY, R_PANTRY, R_ROOM };
enum { EGG, LARVA, PUPA };

typedef struct {
    int id, node; float heading, left, aim; bool has_aim, then_room, force, has_home; int stuck, room;
    int nchain, chain[MAXCHAIN]; int nhome, home[MAXHOME];
} Tip;
typedef struct { int node, purpose; float rx, ry, k; } Room;
typedef struct { int id; float x; int kind, left; bool found, trail; char finder[24]; } Crumb;
typedef struct { float x, y; uint32_t rgb; } Food;
typedef struct { int id; float x, y; int stage; float age; bool carried, claimed; } Brood;
typedef struct { float x, y; double t; } Fresh;
typedef struct { char name[24]; int role; } Crew;

typedef struct {
    int n; float nx[MAXN], ny[MAXN], nr[MAXN]; uint8_t deg[MAXN]; int16_t adj[MAXN][MAXDEG];
    int16_t head[GRID_W * GRID_H], next[MAXN];
    float mound[MOUND_N];
    int nent, ent[4][2];
    int ntips; Tip tips[MAXTIPS];
    int nrooms; Room rooms[MAXROOMS];
    int ncrumbs; Crumb crumbs[MAXCRUMBS];
    int npantry; Food pantry[MAXPANTRY];
    int nbrood; Brood brood[MAXBROOD];
    int nfresh; Fresh fresh[MAXFRESH];
    double created; uint32_t sand_seed; bool has_stone; float stone[2];
    int workers, ncrew; Crew crew[MAXCREW];
    double lay_at;
    int next_id;
} Farm;

static Farm *F;
static krng R;
static double now_(void) { return k_now(); }
static double rnd(void) { return k_random(&R); }
static double uni(double a, double b) { return k_uniform(&R, a, b); }
static int rr(int a, int b) { return k_randrange(&R, a, b); }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static double pymod(double a, double b) { double m = fmod(a, b); return m < 0 ? m + b : m; }

static int add_node(float x, float y, float r)
{
    if (F->n >= MAXN) return F->n - 1;
    int i = F->n++;
    F->nx[i] = x; F->ny[i] = y; F->nr[i] = r; F->deg[i] = 0; F->next[i] = -1;
    if (i >= NS) {
        int cx = (int)x / 16, cy = (int)y / 16;
        if (cx >= 0 && cx < GRID_W && cy >= 0 && cy < GRID_H) { F->next[i] = F->head[cy * GRID_W + cx]; F->head[cy * GRID_W + cx] = (int16_t)i; }
    }
    return i;
}

static bool linked(int a, int b) { for (int k = 0; k < F->deg[a]; k++) if (F->adj[a][k] == b) return true; return false; }
static void link_(int a, int b)
{
    if (a == b || linked(a, b) || F->deg[a] >= MAXDEG || F->deg[b] >= MAXDEG) return;
    F->adj[a][F->deg[a]++] = (int16_t)b; F->adj[b][F->deg[b]++] = (int16_t)a;
}

static bool in_list(int v, const int *s, int n) { for (int i = 0; i < n; i++) if (s[i] == v) return true; return false; }

/* dug points within dist of (x, y), not those in skip: how many (into out, at most max) */
static int near(float x, float y, float dist, const int *skip, int nskip, int *out, int max)
{
    int n = 0, gx = (int)x / 16, gy = (int)y / 16;
    for (int cx = gx - 2; cx <= gx + 2; cx++) for (int cy = gy - 2; cy <= gy + 2; cy++) {
        if (cx < 0 || cx >= GRID_W || cy < 0 || cy >= GRID_H) continue;
        for (int i = F->head[cy * GRID_W + cx]; i >= 0; i = F->next[i]) {
            if (in_list(i, skip, nskip)) continue;
            float dx = F->nx[i] - x, dy = F->ny[i] - y;
            if (dx * dx + dy * dy < dist * dist && n < max) out[n++] = i;
        }
    }
    return n;
}

/* the points from a to b (breadth first) into out: how many, or -1 */
static int path(int a, int b, int *out, int max)
{
    static int prev[MAXN], mark[MAXN], q[MAXN], stamp;
    if (a == b) { out[0] = a; return 1; }
    if (++stamp == 0) { memset(mark, 0, sizeof mark); stamp = 1; }
    int qh = 0, qt = 0;
    q[qt++] = a; mark[a] = stamp; prev[a] = -1;
    while (qh < qt) {
        int n = q[qh++];
        for (int k = 0; k < F->deg[n]; k++) {
            int m = F->adj[n][k];
            if (mark[m] == stamp) continue;
            mark[m] = stamp; prev[m] = n;
            if (m == b) {
                int len = 0;
                for (int v = m; v >= 0; v = prev[v]) len++;
                if (len > max) return -1;
                int i = len;
                for (int v = m; v >= 0; v = prev[v]) out[--i] = v;
                return len;
            }
            q[qt++] = m;
        }
    }
    return -1;
}

static float surface_y(float x)
{
    int i = (int)floorf((x - GX0) / MOUND_CELL);
    if (i < 0) i = 0;
    if (i > MOUND_N - 1) i = MOUND_N - 1;
    return SURF - F->mound[i];
}
static int surface_node(float x) { int i = (int)lrintf((x - GX0 - 8) / SURF_STEP); return i < 0 ? 0 : i > NS - 1 ? NS - 1 : i; }
static void settle_surface(void) { for (int i = 0; i < NS; i++) F->ny[i] = surface_y(F->nx[i]) - LIFT; }
static Room *room(int purpose) { for (int i = 0; i < F->nrooms; i++) if (F->rooms[i].purpose == purpose && F->rooms[i].k >= 0.5f) return &F->rooms[i]; return NULL; }
static Room *room2(int a, int b) { Room *r = room(a); return r ? r : room(b); }

static Tip *tip_by_id(int id) { for (int i = 0; i < F->ntips; i++) if (F->tips[i].id == id) return &F->tips[i]; return NULL; }
static void tip_remove(int id) { for (int i = 0; i < F->ntips; i++) if (F->tips[i].id == id) { memmove(&F->tips[i], &F->tips[i + 1], sizeof(Tip) * (size_t)(F->ntips - i - 1)); F->ntips--; return; } }
static Tip *tip_new(void) { if (F->ntips >= MAXTIPS) return NULL; Tip *t = &F->tips[F->ntips++]; memset(t, 0, sizeof *t); t->id = ++F->next_id; t->room = -1; return t; }
static void chain_add(Tip *t, int n) { if (t->nchain == MAXCHAIN) { memmove(t->chain, t->chain + 1, sizeof(int) * (MAXCHAIN - 1)); t->nchain--; } t->chain[t->nchain++] = n; }

/* -- digging */
static void carve_line(float x0, float y0, float x1, float y1, float r, int to_screen)
{
    int n = (int)(hypotf(x1 - x0, y1 - y0) / 2); if (n < 1) n = 1;
    for (int k = 0; k <= n; k++) afx_carve(x0 + (x1 - x0) * k / n, y0 + (y1 - y0) * k / n, r, to_screen);
}

static void carve_room(const Room *r, int to_screen)
{
    int n = r->node; float cx = F->nx[n], cy = F->ny[n], k = r->k;
    float rx = fmaxf(TUNNEL_R, r->rx * k), ry = fmaxf(TUNNEL_R, r->ry * k);
    if (r->purpose == R_QUEEN) rx *= 1.18f;
    int steps = (int)((rx - ry) / 2); if (steps < 1) steps = 1;
    for (int i = -steps; i <= steps; i++) {
        float x = cx + (rx - ry) * i / steps, u = (float)i / steps, radius = ry, floor_ = cy + ry;
        if (r->purpose == R_QUEEN) { radius *= 1 + 0.58f * expf(-5 * (u + 0.3f) * (u + 0.3f)); floor_ -= 3 * k * fmaxf(0, u); }
        else if (r->purpose == R_NURSERY) { radius *= 0.85f + 0.22f * cosf(2 * (float)PI * u); floor_ += 2 * k * cosf(2 * (float)PI * u); }
        else if (r->purpose == R_PANTRY) { floor_ += u * 4 * k; radius *= 1.05f + 0.15f * u; }
        afx_carve(x, floor_ - radius, radius, to_screen);
    }
}

static void carve_all(void)
{
    for (int a = NS; a < F->n; a++) {
        bool only_ground = F->deg[a] > 0;
        for (int k = 0; k < F->deg[a]; k++) {
            int b = F->adj[a][k];
            if (b > a) carve_line(F->nx[a], F->ny[a], F->nx[b], F->ny[b], TUNNEL_R, 0);
            if (b >= NS) only_ground = false;
        }
        if (only_ground) afx_carve(F->nx[a], F->ny[a], TUNNEL_R, 0);
    }
    for (int i = 0; i < F->nent; i++) afx_carve(F->nx[F->ent[i][1]], SURF + 2, TUNNEL_R, 0);
    for (int i = 0; i < F->nrooms; i++) carve_room(&F->rooms[i], 0);
}

static void start_entrance(float x, bool carve)
{
    int s = surface_node(x), n = add_node(F->nx[s], SURF + 2, TUNNEL_R);
    link_(s, n);
    if (F->nent < 4) { F->ent[F->nent][0] = s; F->ent[F->nent][1] = n; F->nent++; }
    if (carve) afx_carve(F->nx[n], SURF + 2, TUNNEL_R, 1);
    Tip *t = tip_new(); if (!t) return;
    t->node = n; t->heading = (float)(PI / 2 + uni(-0.3, 0.3)); t->left = (float)uni(60, 110); t->then_room = true;
    t->chain[0] = n; t->nchain = 1; t->force = F->nrooms == 0;
}

/* The tunnel at tip a step longer (or its room bigger): false when the tip has finished. */
static bool dig(Tip *tip, int to_screen)
{
    if (tip->room >= 0) {
        Room *r = &F->rooms[tip->room]; r->k = fminf(1.0f, r->k + 0.12f);
        carve_room(r, to_screen);
        return r->k < 1.0f;
    }
    int n = tip->node; float x = F->nx[n], y = F->ny[n];
    float h = tip->heading + (float)uni(-0.38, 0.38);
    if (sinf(h) < -0.35f) h = -h;
    if (y > GY1 - MARGIN - 24 && sinf(h) > 0.1f) h = cosf(h) >= 0 ? 0.1f : (float)PI - 0.1f;
    if (x < GX0 + MARGIN + 30 && cosf(h) < 0) h = (float)PI - h;
    if (x > GX1 - MARGIN - 30 && cosf(h) > 0) h = (float)PI - h;
    if (y < SURF + 40 && sinf(h) < 0.2f) h = h * 0.7f + (float)(PI / 2) * 0.3f;
    float nx = x + STEP * cosf(h), ny = y + STEP * sinf(h);
    if (!(GX0 + MARGIN < nx && nx < GX1 - MARGIN && SURF + 3 < ny && ny < GY1 - MARGIN)) {
        tip->stuck++;
        tip->heading = ny <= SURF + 3 ? (float)(PI / 2) : h + (float)(PI / 2);
        return tip->stuck < 6;
    }
    if (!tip->has_home) {
        int c0 = tip->chain[0];
        tip->nhome = near(F->nx[c0], F->ny[c0], 40 + F->nr[c0], NULL, 0, tip->home, MAXHOME); tip->has_home = true;
    }
    int recent[8 + MAXHOME], nrec = 0;
    for (int i = tip->nchain > 8 ? tip->nchain - 8 : 0; i < tip->nchain; i++) recent[nrec++] = tip->chain[i];
    if (tip->nchain < 12) for (int i = 0; i < tip->nhome; i++) recent[nrec++] = tip->home[i];
    int hits[64], nh = near(nx, ny, 28, recent, nrec, hits, 64);
    if (nh) {
        int j = hits[0]; float best = 1e30f;
        for (int i = 0; i < nh; i++) { float dx = F->nx[hits[i]] - nx, dy = F->ny[hits[i]] - ny; if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; j = hits[i]; } }
        float dd = hypotf(F->nx[j] - nx, F->ny[j] - ny);
        if (dd < 11) { link_(n, j); carve_line(x, y, F->nx[j], F->ny[j], TUNNEL_R, to_screen); return false; }
        float away = atan2f(ny - F->ny[j], nx - F->nx[j]);
        h = h + 0.5f * sinf(away - h);
        nx = x + STEP * cosf(h); ny = y + STEP * sinf(h);
    }
    if (F->has_stone) {
        float sx = F->stone[0], sy = F->stone[1];
        if (((nx - sx) / 72) * ((nx - sx) / 72) + ((ny - sy) / 42) * ((ny - sy) / 42) < 1) {
            h = atan2f((y - sy) / (42 * 42), (x - sx) / (72 * 72));
            h += cosf(h + (float)(PI / 2) - tip->heading) > 0 ? (float)(PI / 2) : -(float)(PI / 2);
            nx = x + STEP * cosf(h); ny = y + STEP * sinf(h);
        }
    }
    int m = add_node(nx, ny, TUNNEL_R); link_(n, m);
    carve_line(x, y, nx, ny, TUNNEL_R, to_screen);
    tip->node = m; tip->heading = h * 0.85f + (tip->has_aim ? tip->aim : h) * 0.15f; tip->stuck = 0;
    chain_add(tip, m);
    tip->left -= STEP;
    if (tip->left <= 0) {
        int tmp[8];
        if (tip->then_room && (tip->force || near(nx, ny, 44, tip->chain, tip->nchain, tmp, 8) == 0)) {
            if (F->nrooms >= MAXROOMS) return false;
            int purpose = R_ROOM;
            for (int p = R_QUEEN; p <= R_PANTRY && purpose == R_ROOM; p++) {
                bool have = false;
                for (int i = 0; i < F->nrooms; i++) if (F->rooms[i].purpose == p) have = true;
                if (!have) purpose = p;
            }
            Room *r = &F->rooms[F->nrooms];
            r->node = m; r->purpose = purpose; r->rx = (float)uni(22, 32); r->ry = (float)uni(11, 15); r->k = 0;
            tip->room = F->nrooms++;
            F->nr[m] = r->rx;
            return true;
        }
        return false;
    }
    return true;
}

static void pile(float x)
{
    int i = (int)floorf((x - GX0) / MOUND_CELL) + rr(-3, 4);
    for (int k = 0; k < 40; k++) {
        if (i < 1) i = 1;
        if (i > MOUND_N - 2) i = MOUND_N - 2;
        float l = F->mound[i - 1], r = F->mound[i + 1];
        if (F->mound[i] - fminf(l, r) < 1.4 + rnd()) break;
        i += l < r ? -1 : 1;
    }
    F->mound[i] = fminf(40, F->mound[i] + 0.6f);
    if (i - 1 >= 0) F->mound[i - 1] = fminf(40, F->mound[i - 1] + 0.2f);
    if (i + 1 < MOUND_N) F->mound[i + 1] = fminf(40, F->mound[i + 1] + 0.2f);
}

/* -- saving: farm-c.bin, the farm's own state (the ants are made again from the crew) */
#define SAVE_NAME "farm-c.bin"
#define SAVE_MAGIC 0x31434641u     /* "AFC1" */
typedef struct { uint8_t *p; int n, cap; bool bad; } Buf;
static void put(Buf *b, const void *v, int len) { if (len < 0 || b->n + len > b->cap) { b->bad = true; return; } memcpy(b->p + b->n, v, (size_t)len); b->n += len; }
static void get(Buf *b, void *v, int len) { if (len < 0 || b->n + len > b->cap) { b->bad = true; if (len > 0) memset(v, 0, (size_t)len); return; } memcpy(v, b->p + b->n, (size_t)len); b->n += len; }
#define PUT(b, v) put(b, &(v), (int)sizeof(v))
#define GET(b, v) get(b, &(v), (int)sizeof(v))
#define SAVE_MAX (64 * 1024 + MAXN * (12 + 1 + 2 * MAXDEG))

static void farm_save(void)
{
    Buf b = { malloc(SAVE_MAX), 0, SAVE_MAX, false };
    if (!b.p) return;
    uint32_t magic = SAVE_MAGIC; PUT(&b, magic);
    PUT(&b, F->n);
    put(&b, F->nx, (int)sizeof(float) * F->n); put(&b, F->ny, (int)sizeof(float) * F->n); put(&b, F->nr, (int)sizeof(float) * F->n);
    put(&b, F->deg, F->n); put(&b, F->adj, (int)sizeof(F->adj[0]) * F->n);
    put(&b, F->mound, (int)sizeof F->mound);
    PUT(&b, F->nent); put(&b, F->ent, (int)sizeof F->ent);
    PUT(&b, F->ntips); put(&b, F->tips, (int)sizeof(Tip) * F->ntips);
    PUT(&b, F->nrooms); put(&b, F->rooms, (int)sizeof(Room) * F->nrooms);
    PUT(&b, F->ncrumbs); put(&b, F->crumbs, (int)sizeof(Crumb) * F->ncrumbs);
    PUT(&b, F->npantry); put(&b, F->pantry, (int)sizeof(Food) * F->npantry);
    PUT(&b, F->nbrood); put(&b, F->brood, (int)sizeof(Brood) * F->nbrood);
    PUT(&b, F->created); PUT(&b, F->sand_seed); PUT(&b, F->has_stone); PUT(&b, F->stone);
    PUT(&b, F->workers); PUT(&b, F->ncrew); put(&b, F->crew, (int)sizeof(Crew) * F->ncrew);
    PUT(&b, F->lay_at); PUT(&b, F->next_id);
    if (!b.bad) kp_save(SAVE_NAME, b.p, b.n);
    free(b.p);
}

static bool farm_load(void)
{
    Buf b = { malloc(SAVE_MAX), 0, 0, false };
    if (!b.p) return false;
    b.cap = kp_load(SAVE_NAME, b.p, SAVE_MAX);
    if (b.cap <= 0) { free(b.p); return false; }
    uint32_t magic; GET(&b, magic);
    int n; GET(&b, n);
    if (magic != SAVE_MAGIC || n < NS || n > MAXN) { free(b.p); return false; }
    Farm *f = F;
    memset(f->head, 0xff, sizeof f->head);
    f->n = 0;
    float *x = malloc(sizeof(float) * 3 * (size_t)n);
    if (!x) { free(b.p); return false; }
    get(&b, x, (int)sizeof(float) * n); get(&b, x + n, (int)sizeof(float) * n); get(&b, x + 2 * n, (int)sizeof(float) * n);
    for (int i = 0; i < n; i++) add_node(x[i], x[n + i], x[2 * n + i]);
    free(x);
    get(&b, f->deg, n); get(&b, f->adj, (int)sizeof(f->adj[0]) * n);
    get(&b, f->mound, (int)sizeof f->mound);
    GET(&b, f->nent); get(&b, f->ent, (int)sizeof f->ent);
    GET(&b, f->ntips); if (f->ntips < 0 || f->ntips > MAXTIPS) b.bad = true; else get(&b, f->tips, (int)sizeof(Tip) * f->ntips);
    GET(&b, f->nrooms); if (f->nrooms < 0 || f->nrooms > MAXROOMS) b.bad = true; else get(&b, f->rooms, (int)sizeof(Room) * f->nrooms);
    GET(&b, f->ncrumbs); if (f->ncrumbs < 0 || f->ncrumbs > MAXCRUMBS) b.bad = true; else get(&b, f->crumbs, (int)sizeof(Crumb) * f->ncrumbs);
    GET(&b, f->npantry); if (f->npantry < 0 || f->npantry > MAXPANTRY) b.bad = true; else get(&b, f->pantry, (int)sizeof(Food) * f->npantry);
    GET(&b, f->nbrood); if (f->nbrood < 0 || f->nbrood > MAXBROOD) b.bad = true; else get(&b, f->brood, (int)sizeof(Brood) * f->nbrood);
    GET(&b, f->created); GET(&b, f->sand_seed); GET(&b, f->has_stone); GET(&b, f->stone);
    GET(&b, f->workers); GET(&b, f->ncrew); if (f->ncrew < 0 || f->ncrew > MAXCREW) b.bad = true; else get(&b, f->crew, (int)sizeof(Crew) * f->ncrew);
    GET(&b, f->lay_at); GET(&b, f->next_id);
    free(b.p);
    if (b.bad || f->nent < 1 || f->nent > 4) return false;
    for (int i = 0; i < f->nbrood; i++) f->brood[i].carried = f->brood[i].claimed = false;
    f->nfresh = 0;
    settle_surface();
    return true;
}

/* The Python app's farm (farm.json: antfarm.py's Farm.save), the first time this one runs where it ran: the same
   farm goes on. Its layout then (the surface, the frame's x, the ground's points) as antfarm.py's Farm.load reads it. */
static void farm_reset(void);
static int name_index(const char *s, const char *const *names, int n)
{
    for (int i = 0; i < n; i++) if (!strcasecmp(s, names[i])) return i;
    return -1;
}
static bool farm_import(void)
{
    enum { MAXJSON = 1 << 20 };
    char *text = malloc(MAXJSON + 1);
    if (!text) return false;
    int len = kp_load("farm.json", text, MAXJSON);
    if (len <= 0 || len >= MAXJSON) { free(text); return false; }
    text[len] = 0;
    kjson *d = k_json_parse(text);
    if (!d) { printf("antfarm: farm.json isn't JSON: a new farm\n"); free(text); return false; }
    farm_reset();
    Farm *f = F;
    bool ok = true;
    f->created = k_json_num(k_json_get(d, "created"), f->created);
    f->sand_seed = (uint32_t)k_json_num(k_json_get(d, "sand"), f->sand_seed);
    const float dy = (float)(SURF - k_json_num(k_json_get(d, "surface"), 132));
    const int gx0 = (int)k_json_num(k_json_get(d, "gx0"), 18), ns = (int)k_json_num(k_json_get(d, "ns"), 75);
    #define NODE(i) ((i) >= ns ? (i) - ns + NS : surface_node((float)(gx0 + 8 + (i) * SURF_STEP)))
    const kjson *st = k_json_get(d, "stone");
    f->has_stone = k_json_len(st) == 2;
    if (f->has_stone) { f->stone[0] = (float)k_json_num(k_json_at(st, 0), 0); f->stone[1] = (float)k_json_num(k_json_at(st, 1), 0) + dy; }
    const kjson *nodes = k_json_get(d, "nodes");
    if (NS + k_json_len(nodes) > MAXN) ok = false;
    for (const kjson *n = nodes ? nodes->kid : NULL; ok && n; n = n->next)
        add_node((float)k_json_num(k_json_at(n, 0), 0), (float)k_json_num(k_json_at(n, 1), 0) + dy, (float)k_json_num(k_json_at(n, 2), 0));
    const kjson *edges = k_json_get(d, "edges");
    for (const kjson *e = edges ? edges->kid : NULL; ok && e; e = e->next) {
        int a = NODE((int)k_json_num(k_json_at(e, 0), 0)), b = NODE((int)k_json_num(k_json_at(e, 1), 0));
        if (a < 0 || a >= f->n || b < 0 || b >= f->n) ok = false; else link_(a, b);
    }
    const kjson *ents = k_json_get(d, "entrances");
    f->nent = 0;
    for (const kjson *e = ents ? ents->kid : NULL; ok && e && f->nent < 4; e = e->next) {
        f->ent[f->nent][0] = NODE((int)k_json_num(k_json_at(e, 0), 0)); f->ent[f->nent][1] = NODE((int)k_json_num(k_json_at(e, 1), 0)); f->nent++;
    }
    static const char *const PURPOSES[] = { "queen", "nursery", "pantry", "room" };
    const kjson *rooms = k_json_get(d, "rooms");
    f->nrooms = 0;
    for (const kjson *r = rooms ? rooms->kid : NULL; ok && r; r = r->next) {
        if (f->nrooms == MAXROOMS) { ok = false; break; }
        Room *m = &f->rooms[f->nrooms++];
        int p = name_index(k_json_str(k_json_get(r, "purpose"), "room"), PURPOSES, 4);
        m->node = NODE((int)k_json_num(k_json_get(r, "node"), 0)); m->purpose = p < 0 ? R_ROOM : p;
        m->rx = (float)k_json_num(k_json_get(r, "rx"), 26); m->ry = (float)k_json_num(k_json_get(r, "ry"), 13); m->k = (float)k_json_num(k_json_get(r, "k"), 1);
    }
    const kjson *tips = k_json_get(d, "tips");
    f->ntips = 0;
    for (const kjson *t = tips ? tips->kid : NULL; ok && t && f->ntips < MAXTIPS; t = t->next) {
        Tip *p = tip_new();
        p->node = NODE((int)k_json_num(k_json_get(t, "node"), 0));
        p->heading = (float)k_json_num(k_json_get(t, "heading"), 0); p->left = (float)k_json_num(k_json_get(t, "left"), 0);
        const kjson *aim = k_json_get(t, "aim");
        p->has_aim = aim != NULL; p->aim = (float)k_json_num(aim, 0);
        p->then_room = !strcmp(k_json_str(k_json_get(t, "then"), "end"), "room");
        p->force = k_json_bool(k_json_get(t, "force"), false);
        p->stuck = (int)k_json_num(k_json_get(t, "stuck"), 0);
        const kjson *room = k_json_get(t, "room");
        p->room = room ? (int)k_json_num(room, -1) : -1;
        if (p->room >= f->nrooms) p->room = -1;
        const kjson *chain = k_json_get(t, "chain");                 /* (the last MAXCHAIN: as chain_add keeps it) */
        int nc = k_json_len(chain), from = nc > MAXCHAIN ? nc - MAXCHAIN : 0;
        for (int i = from; i < nc; i++) p->chain[p->nchain++] = NODE((int)k_json_num(k_json_at(chain, i), 0));
        if (!p->nchain) p->chain[p->nchain++] = p->node;
        const kjson *home = k_json_get(t, "home");
        p->has_home = home != NULL;
        for (int i = 0; i < k_json_len(home) && p->nhome < MAXHOME; i++) p->home[p->nhome++] = NODE((int)k_json_num(k_json_at(home, i), 0));
    }
    const kjson *mound = k_json_get(d, "mound");                     /* (the hill: under the same x as before) */
    const int shift = (int)lround((double)(gx0 - GX0) / MOUND_CELL);
    for (int i = 0; i < MOUND_N; i++) { int j = i - shift; f->mound[i] = j >= 0 && j < k_json_len(mound) ? (float)k_json_num(k_json_at(mound, j), 0) : 0; }
    const kjson *crumbs = k_json_get(d, "crumbs");
    f->ncrumbs = 0;
    for (const kjson *c = crumbs ? crumbs->kid : NULL; ok && c && f->ncrumbs < MAXCRUMBS; c = c->next) {
        int kind = -1; const char *ks = k_json_str(k_json_get(c, "kind"), "");
        for (int i = 0; i <= STRAWBERRY; i++) if (!strcmp(ks, FOODS[i].kind)) kind = i;
        if (kind < 0) continue;
        Crumb *m = &f->crumbs[f->ncrumbs++];
        m->id = ++f->next_id; m->x = (float)k_json_num(k_json_get(c, "x"), 400); m->kind = kind; m->left = (int)k_json_num(k_json_get(c, "left"), 0);
        m->found = k_json_bool(k_json_get(c, "found"), true); m->trail = k_json_bool(k_json_get(c, "trail"), true);
        snprintf(m->finder, sizeof m->finder, "%s", k_json_str(k_json_get(c, "finder"), ""));
    }
    const kjson *pantry = k_json_get(d, "pantry");
    f->npantry = 0;
    for (const kjson *p = pantry ? pantry->kid : NULL; ok && p && f->npantry < MAXPANTRY; p = p->next) {
        const kjson *c = k_json_at(p, 2);
        f->pantry[f->npantry++] = (Food){ (float)k_json_num(k_json_at(p, 0), 0), (float)k_json_num(k_json_at(p, 1), 0) + dy,
                                          k_rgb((int)k_json_num(k_json_at(c, 0), 0), (int)k_json_num(k_json_at(c, 1), 0), (int)k_json_num(k_json_at(c, 2), 0)) };
    }
    static const char *const STAGES[] = { "egg", "larva", "pupa" };
    const kjson *brood = k_json_get(d, "brood");
    f->nbrood = 0;
    for (const kjson *b = brood ? brood->kid : NULL; ok && b && f->nbrood < MAXBROOD; b = b->next) {
        int stage = name_index(k_json_str(k_json_at(b, 2), "egg"), STAGES, 3);
        f->brood[f->nbrood++] = (Brood){ ++f->next_id, (float)k_json_num(k_json_at(b, 0), 0), (float)k_json_num(k_json_at(b, 1), 0) + dy,
                                         stage < 0 ? EGG : stage, (float)k_json_num(k_json_at(b, 3), 0), false, false };
    }
    f->workers = (int)k_json_num(k_json_get(d, "workers"), 10);
    const kjson *crew = k_json_get(d, "crew");
    f->ncrew = 0;
    for (const kjson *c = crew ? crew->kid : NULL; ok && c && f->ncrew < MAXCREW; c = c->next) {
        int role = name_index(k_json_str(k_json_at(c, 1), ""), ROLE_NAMES, 4);
        if (role < 0) continue;
        snprintf(f->crew[f->ncrew].name, sizeof f->crew[0].name, "%s", k_json_str(k_json_at(c, 0), "Ant"));
        f->crew[f->ncrew++].role = role;
    }
    #undef NODE
    k_json_free(d); free(text);
    if (!ok || f->nent < 1) { printf("antfarm: couldn't read farm.json: a new farm\n"); return false; }
    settle_surface();
    printf("antfarm: the farm from farm.json (antfarm.py's): %d points, %d rooms, %d in the crew\n", f->n, f->nrooms, f->ncrew);
    return true;
}

static void farm_reset(void)
{
    memset(F, 0, sizeof *F);
    memset(F->head, 0xff, sizeof F->head);
    for (int i = 0; i < NS; i++) {
        add_node(GX0 + 8 + i * SURF_STEP, SURF - 3, 0);
        if (i) link_(i - 1, i);
    }
    F->created = k_wall();
    F->sand_seed = k_u32(&R) >> 2;
    float sx = (rnd() < 0.5 ? 138 : 662) + k_randint(&R, -32, 32);
    F->has_stone = true; F->stone[0] = sx; F->stone[1] = (float)k_randint(&R, 235, 360);
    F->workers = 10;
}

/* ------------------------------------------------------------------ the app */
enum { T_NONE, T_REST, T_DIG, T_DUG, T_CLEAR, T_CLEARED, T_DROP_IN, T_DROP, T_TAKE, T_STORE, T_PICK_EGG, T_PUT_EGG, T_PICK_FOOD, T_FEED };
typedef struct { int what; float f; int ref; float x, y; } Then;

typedef struct {
    float x, y, ang, phase; int role; char name[24]; int node;
    float (*way)[2]; int nway, wi, cap;
    Then then; int carry; uint32_t carry_rgb; float wait; int kind;
    bool greeted; double greeting_until; bool has_home; float home; bool has_born; double born;
    int crumb, helping, brood; bool has_laid; float laid[2];
} Ant;

enum { EV_RAIN, EV_BEETLE, EV_CAVEIN, EV_STRAWBERRY };
typedef struct { bool on; int id, kind; double until; float x, y; int dir; bool coming; float phase; double turned; int node, left, total, crumb; } Event;

static Ant ants[MAX_ANTS + 4], queen;
static int nants;
static kconf conf, device;
static int fact_i; static double fact_at;
static struct { bool on; char head[64], body[240]; Ant *ant; } news;
static double news_until = -1e9;
static char shown_head[64], shown_body[240]; static bool shown_any;
static struct { float x, y; double t; } trail[TRAIL_MAX]; static int trail_h, trail_n;
static struct { float x, y; double t; float size; } sparkles[32]; static int nsparkles;
static Event event; static int event_ids; static double event_at;
static int event_order[16], norder;
static double where[2]; static double sky_at_ = -1e30; static double sky_now[6]; static bool sky_waxing; static int part;
static char bar_shown[200]; static bool strip_dirty = true; static double strip_at = -1e9;
static int hold_shown = -1;
static int food_kind; static double food_at, saved_at; static double dig_tokens = 1.0;
static kimg screen;                     /* the background (afx_background), as a picture */
static kpresses presses;
static volatile int quit_;

void antfarm_stop(void) { quit_ = 1; }

static bool speed_busy(void) { return !strcmp(k_conf_get(&conf, "SPEED", "calm"), "busy"); }
static float speed(void) { return speed_busy() ? 40.0f : 24.0f; }
static bool facts_on(void) { return strcmp(k_conf_get(&conf, "FACTS", "1"), "0") != 0; }
static bool colors_on(void) { return strcmp(k_conf_get(&conf, "COLORS", "1"), "0") != 0; }

static const char *food_words(int kind) { return kind >= 0 && kind <= STRAWBERRY ? FOODS[kind].words : "some food"; }
static uint32_t food_rgb(int kind) { return kind >= 0 && kind <= STRAWBERRY ? FOODS[kind].rgb : 0xc8a064u; }

/* "a seed" -> "the seed" (str.replace(old, new, 1)) */
static void replace_first(char *out, size_t n, const char *s, const char *old, const char *new_)
{
    const char *p = strstr(s, old);
    if (!p) { snprintf(out, n, "%s", s); return; }
    snprintf(out, n, "%.*s%s%s", (int)(p - s), s, new_, p + strlen(old));
}

/* ---- pictures */
void afx_soil(uint32_t seed, int rock_x, int rock_y, int part);

void afx_sky(uint32_t seed, int part, int rain, float sx, float sy, float mx, float my,
             float lit, int right, const float *mound, int cell);
void afx_surface(float x, float y, float r, uint32_t color, int door);

enum { DAY, DUSK, NIGHT };
#define DAY_ALT 2.0
#define NIGHT_ALT (-8.0)
#define SKY_TOP_Y 15
#define SKY_ARC 68
#define SUN_R 12
#define MOON_R 10

static int daypart_of(double alt) { return alt >= DAY_ALT ? DAY : alt >= NIGHT_ALT ? DUSK : NIGHT; }

static void sky_xy(double alt, double az, double lat, int w, float *x, float *y)
{
    double v = lat >= 0 ? az : pymod(az + 180, 360);
    double u = (v - 60) / 240; u = u < 0 ? 0 : u > 1 ? 1 : u;
    *x = (float)(20 + u * (w - 40));
    double up = alt > 0 ? pow(fmin(alt, 60) / 60, 0.7) : alt / 60;
    *y = (float)(SKY_TOP_Y + SKY_ARC * (1 - up));
}

static const struct { const char *zone; double lat, lon; } ZONE_PLACE[] = {
    { "America/New_York", 40.71, -74.01 }, { "America/Chicago", 41.88, -87.63 }, { "America/Denver", 39.74, -104.99 },
    { "America/Phoenix", 33.45, -112.07 }, { "America/Los_Angeles", 34.05, -118.24 }, { "America/Anchorage", 61.22, -149.90 },
    { "Pacific/Honolulu", 21.31, -157.86 }, { "America/Halifax", 44.65, -63.57 }, { "America/Puerto_Rico", 18.47, -66.11 },
    { "America/Mexico_City", 19.43, -99.13 }, { "Europe/London", 51.51, -0.13 }, { "Europe/Paris", 48.86, 2.35 },
    { "Europe/Athens", 37.98, 23.73 }, { "Asia/Dubai", 25.20, 55.27 }, { "Asia/Shanghai", 31.23, 121.47 },
    { "Asia/Tokyo", 35.68, 139.69 }, { "Australia/Sydney", -33.87, 151.21 } };

static void place(void)
{
    const char *zone = kp_zone();
    for (unsigned i = 0; i < sizeof ZONE_PLACE / sizeof ZONE_PLACE[0]; i++)
        if (!strcmp(zone, ZONE_PLACE[i].zone)) { where[0] = ZONE_PLACE[i].lat; where[1] = ZONE_PLACE[i].lon; return; }
    where[0] = 40.0; where[1] = kp_utc_offset(k_wall()) / 240.0;
}

/* the sun and the moon now (again each half minute): sky_now = sun alt, az, moon alt, az, lit */
static void sky(void)
{
    double t = k_wall();
    if (fabs(t - sky_at_) < 30) return;
    double ra, dec, lon;
    k_sun(t, &ra, &dec, &lon); k_altaz(t, where[0], where[1], ra, dec, &sky_now[0], &sky_now[1]);
    k_moon(t, &ra, &dec, &lon); k_altaz(t, where[0], where[1], ra, dec, &sky_now[2], &sky_now[3]);
    k_moon_phase(t, &sky_now[4], &sky_waxing);
    sky_at_ = t;
}
static int daypart(void) { sky(); return daypart_of(sky_now[0]); }
static bool night(void) { return daypart() == NIGHT; }
static bool raining(void) { return event.on && event.kind == EV_RAIN; }

static Crumb *crumb_by_id(int id) { for (int i = 0; i < F->ncrumbs; i++) if (F->crumbs[i].id == id) return &F->crumbs[i]; return NULL; }
static bool live(int id) { Crumb *c = id ? crumb_by_id(id) : NULL; return c && c->left > 0; }
static void crumb_remove(int id) { for (int i = 0; i < F->ncrumbs; i++) if (F->crumbs[i].id == id) { memmove(&F->crumbs[i], &F->crumbs[i + 1], sizeof(Crumb) * (size_t)(F->ncrumbs - i - 1)); F->ncrumbs--; return; } }
static Brood *brood_by_id(int id) { for (int i = 0; i < F->nbrood; i++) if (F->brood[i].id == id) return &F->brood[i]; return NULL; }

/* what's told top right now: news, else a fact (false: nothing) */
static bool panel_text(const char **head, const char **body)
{
    double now = now_();
    if (news.on && now < news_until) { *head = news.head; *body = news.body; return true; }
    if (facts_on() && now - fact_at < 10) { *head = "ANT FACT"; *body = FACTS[fact_i % NFACTS]; return true; }
    return false;
}

static void words(kimg *img, kimg *mask, float x, float y, const char *s, const kfont *f, uint32_t c)
{
    k_text(img, x, y, s, f, c, "la"); k_text(mask, x, y, s, f, 255, "la");
}

static void draw_bar(bool to_screen, bool force);

/* the sky strip: the sky, the hill, food on the ground, news or a fact */
static kimg stripm;
static uint8_t *strip_rgba;
static void draw_strip(bool force)
{
    double now = now_();
    if (!force && (!strip_dirty || now - strip_at < 1.0)) return;
    strip_dirty = false; strip_at = now;
    const int w = GX1 - GX0, h = SURF - GY0;
    if (!stripm.a) stripm = k_new_mask(w, h);
    if (!strip_rgba) strip_rgba = malloc((size_t)w * h * 4);
    if (!stripm.a || !strip_rgba) return;
    int pt = daypart();
    bool rain = raining();
    float sx, sy, mx, my;
    sky_xy(sky_now[0], sky_now[1], where[0], w, &sx, &sy);
    sky_xy(sky_now[2], sky_now[3], where[0], w, &mx, &my);
    afx_sky(F->sand_seed, pt, rain, sx, sy, mx, my, (float)sky_now[4],
            sky_waxing == (where[0] >= 0), F->mound, MOUND_CELL);
    bool lit_on = !rain && (pt == NIGHT ? my - MOON_R : sy - SUN_R) < h;
    float lit_x = pt == NIGHT ? mx : sx;
    for (int i = 0; i < F->nent; i++) {
        float x = F->nx[F->ent[i][0]];
        afx_surface(x, surface_y(x), 8, 0, rain ? 2 : 1);
    }
    for (int i = 0; i < F->ncrumbs; i++) {
        Crumb *c = &F->crumbs[i];
        float r = c->kind != STRAWBERRY ? 3 + fminf(4, c->left * 0.6f) : 4 + fminf(6, c->left * 0.45f);
        afx_surface(c->x, surface_y(c->x), r, food_rgb(c->kind), 0);
    }
    kimg strip = k_sub(&screen, GX0, GY0, w, h);
    kimg *img = &strip, *mask = &stripm;
    memset(mask->a, 0, (size_t)w * h);
    /* top right: news, or an ant fact */
    const char *head, *body;
    shown_any = panel_text(&head, &body);
    if (shown_any) {
        snprintf(shown_head, sizeof shown_head, "%s", head); snprintf(shown_body, sizeof shown_body, "%s", body);
        int bw = 392, bx0 = lit_on && lit_x > w / 2.0f ? 4 : w - bw - 4;
        char lines[3][96]; int nl = k_wrap(body, k_font(13, false), bw - 20, lines, 3);
        int bh = 26 + 17 * nl;
        k_rrect_blend(img, bx0, 6, bx0 + bw - 1, 6 + bh - 1, 10, 0x0c1824u, 207);
        k_rrect(mask, bx0, 6, bx0 + bw - 1, 6 + bh - 1, 10, 200);
        words(img, mask, bx0 + 10, 12, head, k_font(12, true), GOLD);
        for (int i = 0; i < nl; i++) words(img, mask, bx0 + 10, 29 + i * 17, lines[i], k_font(13, false), 0xf0f0fau);
    }
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            uint32_t p = img->px[(size_t)y * img->stride + x]; uint8_t *o = strip_rgba + ((size_t)y * w + x) * 4;
            o[0] = (uint8_t)k_r(p); o[1] = (uint8_t)k_g(p); o[2] = (uint8_t)k_b(p); o[3] = mask->a[(size_t)y * w + x];
        }
    }
    afx_show(GX0, GY0, w, h);
    afx_overlay(GX0, GY0, w, h, strip_rgba);
    draw_bar(true, false);
}

/* the bar along the bottom: the time, big, left; the day, the ants and who's who, right */
static void draw_bar(bool to_screen, bool force)
{
    double wall = k_wall(); ktm lt; k_local(wall, &lt);
    int days = (int)floor((wall - F->created) / 86400) + 1;
    char clock[16], status[64], key[100];
    snprintf(clock, sizeof clock, "%d:%02d %s", lt.hour % 12 ? lt.hour % 12 : 12, lt.min, lt.hour >= 12 ? "PM" : "AM");
    int n = snprintf(status, sizeof status, "Day %d  \xC2\xB7  %d ants", days, F->workers + 1);
    if (F->nbrood) snprintf(status + n, sizeof status - (size_t)n, "  \xC2\xB7  %d %s", F->nbrood, F->nbrood == 1 ? "baby" : "babies");
    bool keyed = colors_on();
    snprintf(key, sizeof key, "%s|%s|%d", clock, status, keyed);
    if (!force && !strcmp(key, bar_shown)) return;
    snprintf(bar_shown, sizeof bar_shown, "%s", key);
    kimg img = k_sub(&screen, 0, GY1, W, BAR_H);
    for (int y = 0; y < BAR_H; y++) {
        uint32_t c = k_rgb(k_r(BAR_TOP) + (k_r(BAR_LOW) - k_r(BAR_TOP)) * y / (BAR_H - 1), k_g(BAR_TOP) + (k_g(BAR_LOW) - k_g(BAR_TOP)) * y / (BAR_H - 1),
                           k_b(BAR_TOP) + (k_b(BAR_LOW) - k_b(BAR_TOP)) * y / (BAR_H - 1));
        for (int x = 0; x < W; x++) img.px[(size_t)y * img.stride + x] = c;
    }
    k_rect(&img, 0, 0, W - 1, 0, 0x6e4e30u);
    const uint32_t ink = 0xfff0d4u, edge = 0x180e06u;
#define WORDS(x, y, t, f, anchor) (k_text(&img, (x), (y) + 2, (t), (f), edge, (anchor)), k_text(&img, (x), (y), (t), (f), ink, (anchor)), (int)k_textlength((f), (t)))
    WORDS(14, BAR_H - 9, clock, k_font(48, true), "ls");
    WORDS(W - 14, 21, status, k_font(14, true), "rs");
    if (keyed) {
        const kfont *fk = k_font(11, true); int y = 41, width = 0;
        for (int i = 0; i < NKEY; i++) width += 14 + (int)k_textlength(fk, KEY[i].label) + 14;
        width += 17 + (int)k_textlength(fk, "Queen");
        int x = W - 14 - width;
        for (int i = 0; i < NKEY; i++) {
            k_ellipse(&img, x, y - 9, x + 10, y + 1, ROLE_COLORS[KEY[i].role]); k_ellipse_outline(&img, x, y - 9, x + 10, y + 1, edge, 1);
            x += 14 + WORDS(x + 14, y, KEY[i].label, fk, "ls") + 14;
        }
        const float crown[14] = { x, y + 1, x - 1, y - 8, x + 3, y - 4, x + 6, y - 10, x + 9, y - 4, x + 13, y - 8, x + 12, y + 1 };
        k_poly(&img, crown, 7, 0xffc83cu); k_poly_outline(&img, crown, 7, edge);
        WORDS(x + 17, y, "Queen", fk, "ls");
    }
#undef WORDS
    if (to_screen) afx_show(0, GY1, W, BAR_H);
}

/* ---- the farm on the screen */
static void draw_all(void)
{
    afx_soil(F->sand_seed, F->has_stone ? (int)F->stone[0] : 0, F->has_stone ? (int)F->stone[1] : -1, daypart());
    carve_all();
    settle_surface();
    strip_dirty = true; draw_strip(true);
    draw_bar(false, true);
    afx_show(0, 0, 0, 0);
    afx_forget();
    kp_present();
}

static void make_ants(void);

static void pantry_spot(float out[2])
{
    Room *r = room2(R_PANTRY, R_QUEEN);
    int n = r->node; float k = r->k;
    float side = r->purpose == R_PANTRY ? 1.0f : (rnd() < 0.5 ? -1.0f : 1.0f), offset = (float)uni(-0.2, 0.2);
    out[0] = F->nx[n] + (side * 0.45f + offset) * r->rx * k;
    float y = F->ny[n] + r->ry * k * 0.55f - 2;
    float height = fminf(5, F->npantry * 0.45f) * (1 - fabsf(offset) * 5);
    out[1] = y - (float)uni(0, height);
}

/* A new colony already has paths to its three working chambers. Sample
   bends at the same spacing as later digs, so any stretch can branch. */
static int gallery(int start, float x, float y)
{
    float dx = x - F->nx[start], dy = y - F->ny[start], length = hypotf(dx, dy);
    float bend = (float)uni(-17, 17), phase = (float)uni(0, TAU);
    int steps = (int)ceilf(length / STEP), prev = start;
    for (int j = 1; j <= steps; j++) {
        float t = (float)j / steps;
        float offset = sinf((float)PI * t) * (bend + 8 * sinf(phase + length * t / 18)
                                              + 2 * sinf(length * t / 6)) / length;
        int n = add_node(F->nx[start] + dx * t - dy * offset, F->ny[start] + dy * t + dx * offset, TUNNEL_R);
        link_(prev, n);
        prev = n;
    }
    return prev;
}

static void new_farm(bool draw)
{
    farm_reset();
    start_entrance((float)uni(348, 452), false);
    F->ntips = 0;
    int entry = F->ent[0][1];
    float x = F->nx[entry], side = F->stone[0] < W/2 ? -1 : 1;
    for (int i = 0; i < MOUND_N; i++) {
        float u = (i*MOUND_CELL - x)/23;
        F->mound[i] = 9*expf(-u*u);
    }
    int fork = gallery(entry, x + side * (float)uni(5, 35), (float)uni(133, 151));
    int lower = gallery(fork, x - side * (float)uni(15, 50), (float)uni(199, 225));
    int queen_node = gallery(lower, x + side * (float)uni(28, 88), (float)uni(285, 322));
    int nursery = gallery(lower, W/2 - side * (float)uni(180, 252), (float)uni(246, 287));
    int pantry = gallery(fork, W/2 + side * (float)uni(192, 255), (float)uni(160, 185));
    F->rooms[F->nrooms++] = (Room){ queen_node, R_QUEEN, 41, 18, 1 };
    F->rooms[F->nrooms++] = (Room){ nursery, R_NURSERY, 36, 16, 1 };
    F->rooms[F->nrooms++] = (Room){ pantry, R_PANTRY, 32, 14, 1 };
    for (int i = 0; i < F->nrooms; i++) F->nr[F->rooms[i].node] = F->rooms[i].rx;
    Tip *t = tip_new();
    t->node = gallery(queen_node, x - side * (float)uni(58, 99), (float)uni(339, 367));
    t->heading = side < 0 ? 0.3f : (float)PI - 0.3f;
    t->left = 90; t->then_room = true; chain_add(t, t->node);
    for (int i = 0; i < 3; i++) { float s[2]; pantry_spot(s); F->pantry[F->npantry++] = (Food){ s[0], s[1], FOODS[0].rgb }; }
    farm_save();
    if (draw) { draw_all(); make_ants(); }
}

static void new_name(char *out, size_t n)
{
    const char *free_[NNAMES]; int nf = 0;
    for (int i = 0; i < NNAMES; i++) {
        bool used = false;
        for (int j = 0; j < F->ncrew; j++) if (!strcmp(F->crew[j].name, NAMES[i])) used = true;
        if (!used) free_[nf++] = NAMES[i];
    }
    if (nf) { snprintf(out, n, "%s", free_[rr(0, nf)]); return; }
    const char *base = NAMES[rr(0, NNAMES)]; int count = 0; size_t bl = strlen(base);
    for (int j = 0; j < F->ncrew; j++) if (!strncmp(F->crew[j].name, base, bl) && (F->crew[j].name[bl] == 0 || F->crew[j].name[bl] == ' ')) count++;
    snprintf(out, n, "%s %d", base, 1 + count);
}

static void ant_init(Ant *a, int role, int node, float x, float y, const char *name)
{
    float (*way)[2] = a->way; int cap = a->cap;
    memset(a, 0, sizeof *a);
    a->way = way; a->cap = cap;
    a->role = role; a->node = node; a->x = x; a->y = y; snprintf(a->name, sizeof a->name, "%s", name);
    a->ang = (float)uni(0, 6.28); a->phase = (float)uni(0, 6.28);
    a->kind = role == QUEEN ? 1 : role == GUARD ? -1 : 0;
}

static void end_event(void);

static void make_ants(void)
{
    Room *q = room(R_QUEEN);
    ant_init(&queen, QUEEN, q->node, F->nx[q->node], F->ny[q->node] + 2, QUEEN_NAME);
    queen.ang = 0;
    nants = 0;
    trail_n = 0; news.on = false;
    for (int i = 0; i < F->nbrood; i++) F->brood[i].carried = F->brood[i].claimed = false;
    if (event.on) end_event();
    static const int roles[] = { DIGGER, FORAGER, DIGGER, NURSE, FORAGER, DIGGER, FORAGER, NURSE, DIGGER, FORAGER };
    while (F->ncrew < F->workers && F->ncrew < MAXCREW) {
        int i = F->ncrew;
        new_name(F->crew[i].name, sizeof F->crew[i].name);
        F->crew[i].role = i == 0 ? GUARD : roles[i % 10];
        F->ncrew++;
    }
    for (int i = 0; i < F->workers && i < F->ncrew && nants < MAX_ANTS; i++) {
        int role = F->crew[i].role, n;
        if (role == GUARD) n = F->ent[0][0];
        else n = NS + (i - 1) * (F->n - NS) / (F->workers > 1 ? F->workers - 1 : 1);
        Ant *a = &ants[nants++];
        ant_init(a, role, n, F->nx[n], F->ny[n], F->crew[i].name);
        if (role != GUARD && F->deg[n]) {
            int next = F->adj[n][0];
            a->ang = atan2f(F->ny[next] - a->y, F->nx[next] - a->x);
        }
        a->wait = (float)uni(0, 3);
    }
}

/* ---- the ants */
static void walk_to(Ant *a, int node, Then then, const float *extra, int nextra)
{
    static int p[MAXN];
    int n = path(a->node, node, p, MAXN);
    if (n < 0) { a->node = node; a->x = F->nx[node]; a->y = F->ny[node]; p[0] = node; n = 1; }
    int need = n - 1 + nextra;
    if (need > a->cap) { int cap = need + 32; void *w = realloc(a->way, sizeof(float) * 2 * (size_t)cap); if (!w) { need = 0; n = 1; nextra = 0; } else { a->way = w; a->cap = cap; } }
    a->nway = 0; a->wi = 0;
    for (int i = 1; i < n; i++) { a->way[a->nway][0] = F->nx[p[i]]; a->way[a->nway][1] = F->ny[p[i]]; a->nway++; }
    for (int i = 0; i < nextra; i++) { a->way[a->nway][0] = extra[2 * i]; a->way[a->nway][1] = extra[2 * i + 1]; a->nway++; }
    a->node = node; a->then = then;
}
static bool walking(const Ant *a) { return a->wi < a->nway; }
static Then rest(double secs) { return (Then){ T_REST, (float)secs, 0, 0, 0 }; }
static Then act(int what, int ref) { return (Then){ what, 0, ref, 0, 0 }; }

static void room_point(const Room *r, float spread, float out[2])
{
    int n = r->node; float k = fmaxf(0.3f, r->k);
    out[0] = F->nx[n] + (float)uni(-1, 1) * r->rx * k * spread; out[1] = F->ny[n] + r->ry * k * .45f;
}

static bool outside(const Ant *a) { return a->y < SURF + 2; }
static void come_in(Ant *a) { if (outside(a)) a->node = surface_node(a->x); }

static void say(const char *head, const char *body, Ant *ant, bool low)
{
    double now = now_();
    if (low && news.on && now < news_until) return;
    news.on = true; snprintf(news.head, sizeof news.head, "%s", head); snprintf(news.body, sizeof news.body, "%s", body); news.ant = ant;
    news_until = now + NEWS_SECS;
    strip_dirty = true;
}
static void sayf(const char *head, Ant *ant, bool low, const char *fmt, ...)
{
    char body[240]; va_list ap; va_start(ap, fmt); vsnprintf(body, sizeof body, fmt, ap); va_end(ap);
    say(head, body, ant, low);
}

static int nearest_node(float x, float y, int dflt)
{
    int near_[256], n = near(x, y, 60, NULL, 0, near_, 256);
    if (!n) return dflt;
    int best = near_[0]; float bd = 1e30f;
    for (int i = 0; i < n; i++) { float dx = F->nx[near_[i]] - x, dy = F->ny[near_[i]] - y; if (dx * dx + dy * dy < bd) { bd = dx * dx + dy * dy; best = near_[i]; } }
    return best;
}

static bool in_room(const Brood *b, const Room *r)
{
    int n = r->node; float k = fmaxf(0.3f, r->k);
    float u = (b->x - F->nx[n]) / (r->rx * k + 6), v = (b->y - F->ny[n]) / (r->ry * k + 8);
    return u * u + v * v < 1.4f;
}

static void fetch(Ant *a, const Crumb *c)
{
    come_in(a);
    const float extra[2] = { c->x, surface_y(c->x) - LIFT };
    walk_to(a, surface_node(c->x), act(T_TAKE, c->id), extra, 1);
}

static void wander(Ant *a)
{
    int n = F->n > NS ? rr(NS, F->n) : a->node;
    walk_to(a, n, rest(uni(1, 3)), NULL, 0);
}

static void new_tip(void)
{
    int dug = F->n - NS;
    if (dug > FULL) return;
    if (F->nent < 3 && dug > 400 * F->nent && rnd() < 0.15) {
        for (int k = 0; k < 10; k++) {
            float x = (float)uni(GX0 + 120, GX1 - 120); bool ok = true;
            for (int i = 0; i < F->nent; i++) if (fabsf(x - F->nx[F->ent[i][0]]) <= 160) ok = false;
            if (ok) { start_entrance(x, true); strip_dirty = true; return; }
        }
    }
    static int cands[MAXN]; int nc = 0;
    for (int i = NS; i < F->n; i++) if (F->deg[i] == 2 && F->nr[i] <= TUNNEL_R + 0.1f) cands[nc++] = i;
    if (!nc) return;
    for (int k = 0; k < 12; k++) {
        int n = cands[rr(0, nc)];
        if (F->ny[n] > GY1 - 50) continue;
        int a = F->adj[n][0], b = F->adj[n][1];
        float along = atan2f(F->ny[b] - F->ny[a], F->nx[b] - F->nx[a]);
        float h = along + (float)(PI / 2) * (rnd() < 0.5 ? -1 : 1) + (float)uni(-0.4, 0.4);
        if (sinf(h) < -0.2f) h = -h;
        float nx = F->nx[n] + 14 * cosf(h), ny = F->ny[n] + 14 * sinf(h);
        int tmp[4];
        if (near(nx, ny, 12, &n, 1, tmp, 4) || near(F->nx[n] + 34 * cosf(h), F->ny[n] + 34 * sinf(h), 24, NULL, 0, tmp, 4)) continue;
        Tip *t = tip_new(); if (!t) return;
        t->node = n; t->heading = h; t->aim = h; t->has_aim = true; t->left = (float)uni(70, 260); t->then_room = rnd() < 0.55;
        t->chain[0] = n; t->nchain = 1;
        return;
    }
}

static void haul_sand(Ant *a)
{
    a->carry = 1; a->carry_rgb = k_rgb(200, 164, 112);
    static int p[MAXN];
    int best = 0, bl = 1 << 30;
    for (int i = 0; i < F->nent; i++) { int l = path(a->node, F->ent[i][1], p, MAXN); if (l < 0) l = 9999; if (l < bl) { bl = l; best = i; } }
    int s = F->ent[best][0], e = F->ent[best][1];
    if (raining()) { walk_to(a, e, act(T_DROP_IN, 0), NULL, 0); return; }
    float spot = F->nx[s] + (float)uni(-18, 18);
    const float extra[2] = { spot, surface_y(spot) - LIFT };
    Then t = act(T_DROP, 0); t.f = spot;
    walk_to(a, s, t, extra, 1);
}

static void recruit(Ant *finder, Crumb *c)
{
    bool big = c->kind == STRAWBERRY;
    for (int i = 0; i < nants; i++) {
        Ant *b = &ants[i];
        if (b == finder || b->carry || b->role != FORAGER || walking(b) || b->then.what == T_TAKE) continue;
        b->wait = 0; b->then.what = T_NONE;
    }
    Ant *helpers[MAX_ANTS + 4]; int nh = 0;
    for (int i = 0; i < nants; i++) if (ants[i].role == DIGGER && !ants[i].carry && !ants[i].helping) helpers[nh++] = &ants[i];
    for (int i = nh - 1; i > 0; i--) { int j = rr(0, i + 1); Ant *t = helpers[i]; helpers[i] = helpers[j]; helpers[j] = t; }
    for (int i = 0; i < nh && i < (big ? 4 : 1); i++) helpers[i]->helping = c->id;
    const char *w = food_words(c->kind);
    if (big) {
        char the[64]; replace_first(the, sizeof the, w, "a ", "the ");
        sayf("TEAMWORK!", finder, false, "%s is home with a piece of %s. The others follow its scent trail, and some diggers come to help too.", finder->name, the);
    } else
        sayf("FOLLOW THE TRAIL!", finder, false, "%s is home with %s. Now the others follow its scent trail out to get the rest.", finder->name, w);
}

static void found(Ant *a, Crumb *c)
{
    c->found = true; snprintf(c->finder, sizeof c->finder, "%s", a->name); c->trail = false;
    a->nway = a->wi = 0; a->wait = 0; a->then.what = T_NONE;
    fetch(a, c);
    char head[64]; snprintf(head, sizeof head, "%s FOUND FOOD!", a->name);
    for (char *p = head; *p; p++) if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 32);
    sayf(head, a, false, "%s the scout found %s. It takes a piece home, leaving a scent trail behind it.", a->name, food_words(c->kind));
}

static void decide(Ant *a)
{
    bool nt = night();
    ktm lt; k_local(k_wall(), &lt); int hour = lt.hour;
    if ((nt && a->role != NURSE && rnd() < 0.7) || (nt && rnd() < 0.35)) {             /* (they sleep together, near the queen) */
        /* Rest around the chamber and along its approaches, leaving the queen visible. */
        Room *q = room(R_QUEEN);
        Then sleep = rest(uni(15, 40));
        int slot = (int)(a - ants);
        if (slot > 0) slot--;  /* the guard keeps watch */
        if (slot >= 4 && F->deg[q->node]) {
            int prev = q->node, n = F->adj[prev][slot % F->deg[prev]];
            int steps = 8 + ((slot - 4) / F->deg[prev] % 4) * 7;
            for (int i = 0; i < steps && F->deg[n] == 2; i++) {
                int next = F->adj[n][F->adj[n][0] == prev];
                if (next < NS || F->ny[next] < SURF + 15) break;
                prev = n; n = next;
            }
            walk_to(a, n, sleep, NULL, 0);
        } else {
            float p[] = { F->nx[q->node] + q->rx * (slot % 2 ? -.57f : .57f),
                          F->ny[q->node] + q->ry * (slot < 2 ? -.85f : .57f) };
            walk_to(a, q->node, sleep, p, 1);
        }
        return;
    }
    if (a->helping) {
        if (live(a->helping) && !raining()) { fetch(a, crumb_by_id(a->helping)); return; }
        a->helping = 0;
    }
    if (a->role == DIGGER) {
        if (raining()) {
            if (rnd() < 0.4) { int e = F->ent[rr(0, F->nent)][1]; walk_to(a, e, rest(uni(3, 6)), NULL, 0); }
            else wander(a);
            return;
        }
        if (event.on && event.kind == EV_CAVEIN && event.left > 0 && rnd() < 0.8) { walk_to(a, event.node, act(T_CLEAR, event.id), NULL, 0); return; }
        if (!F->ntips) new_tip();
        if (F->ntips && dig_tokens >= 1 && rnd() < 0.85) {
            dig_tokens -= 1;
            Tip *t = &F->tips[rr(0, F->ntips)];
            walk_to(a, t->node, act(T_DIG, t->id), NULL, 0);
        } else if (rnd() < 0.4 && F->nent) {
            int s = F->ent[rr(0, F->nent)][0];
            Then t = rest(uni(2, 6));
            const float extra[2] = { F->nx[s] + (float)uni(-20, 20), surface_y(F->nx[s]) - LIFT };
            walk_to(a, s, t, extra, 1);
        } else wander(a);
    } else if (a->role == FORAGER) {
        if (raining()) { wander(a); return; }
        Crumb *best = NULL; float bd = 1e30f;                     /* food it knows of: found itself, or a scent trail to it */
        for (int i = 0; i < F->ncrumbs; i++) {
            Crumb *c = &F->crumbs[i];
            if (c->left > 0 && c->found && (c->trail || !strcmp(c->finder, a->name))) {
                float d = fabsf(c->x - F->nx[a->node]);
                if (d < bd) { bd = d; best = c; }
            }
        }
        if (best) fetch(a, best);
        else if (rnd() < (7 <= hour && hour < 9 ? 0.85 : 0.55)) {
            int hidden[MAXCRUMBS], nh = 0;
            for (int i = 0; i < F->ncrumbs; i++) if (F->crumbs[i].left > 0 && !F->crumbs[i].found) hidden[nh++] = i;
            float x = nh && rnd() < 0.6 ? F->crumbs[hidden[rr(0, nh)]].x + (float)uni(-120, 120) : (float)uni(GX0 + 20, GX1 - 20);
            walk_to(a, surface_node(x), rest(1.5), NULL, 0);
        } else wander(a);
    } else if (a->role == NURSE) {
        Room *r = room2(R_NURSERY, R_QUEEN), *nursery = room(R_NURSERY);
        Brood *loose = NULL;
        for (int i = 0; i < F->nbrood && !loose; i++) {
            Brood *b = &F->brood[i];
            if (nursery && b->stage == EGG && !b->claimed && !in_room(b, nursery)) loose = b;
        }
        if (loose && rnd() < 0.7) {
            loose->claimed = true;
            const float extra[2] = { loose->x + 8, loose->y - 3 };
            walk_to(a, nearest_node(loose->x, loose->y, r->node), act(T_PICK_EGG, loose->id), extra, 1);
        } else if (F->npantry && rnd() < 0.35) {
            Room *p = room2(R_PANTRY, R_QUEEN);
            const float extra[2] = { F->pantry[F->npantry - 1].x, F->pantry[F->npantry - 1].y - 3 };
            walk_to(a, p->node, act(T_PICK_FOOD, 0), extra, 1);
        } else if (F->nbrood && rnd() < 0.6) {
            Brood *b = &F->brood[rr(0, F->nbrood)];
            if (b->carried) return;
            Then t = rest(uni(2, 5));
            const float extra[2] = { b->x + (float)uni(-6, 6), b->y - 3 };
            walk_to(a, nearest_node(b->x, b->y, r->node), t, extra, 1);
        } else {
            float p[2]; Then t = rest(uni(1, 4)); room_point(r, 0.7f, p);
            walk_to(a, r->node, t, p, 1);
        }
    }
}

static void nursery_spot(const Room *nursery, float out[2])
{
    room_point(nursery, 0.45f, out);
    if (nursery->purpose == R_NURSERY) {
        int pocket = rr(-1, 2);
        out[0] = F->nx[nursery->node] + pocket * (nursery->rx - nursery->ry) * nursery->k + (float)uni(-2, 2);
    }
    out[1] += 1;
}

static void fresh_add(float x, float y)
{
    if (F->nfresh == MAXFRESH) { memmove(F->fresh, F->fresh + 1, sizeof(Fresh) * (MAXFRESH - 1)); F->nfresh--; }
    F->fresh[F->nfresh++] = (Fresh){ x, y, now_() };
}

static void sparkle(float x, float y, float size)
{
    if (nsparkles == 32) { memmove(sparkles, sparkles + 1, sizeof sparkles[0] * 31); nsparkles--; }
    sparkles[nsparkles].x = x; sparkles[nsparkles].y = y; sparkles[nsparkles].t = now_(); sparkles[nsparkles].size = size; nsparkles++;
}

static void arrive(Ant *a)
{
    Then what = a->then; a->then.what = T_NONE;
    switch (what.what) {
    case T_NONE: return;
    case T_DIG: {
        Tip *t = tip_by_id(what.ref);
        if (!t) return;
        a->wait = 1.2f; a->then = act(T_DUG, t->id);
        break; }
    case T_DUG: {
        Tip *t = tip_by_id(what.ref);
        if (t) {
            int old_node = t->node;
            bool going = dig(t, 1);
            int node = t->node; bool has_room = t->room >= 0;
            if (!going) tip_remove(what.ref);
            if (node != old_node) fresh_add(F->nx[node], F->ny[node]);
            if (!has_room) a->node = node;
            a->x = F->nx[a->node]; a->y = F->ny[a->node];
        }
        haul_sand(a);
        break; }
    case T_CLEAR:
        if (!event.on || event.id != what.ref || event.left <= 0) return;
        a->wait = 1.4f; a->then = act(T_CLEARED, event.id);
        break;
    case T_CLEARED:
        if (event.on && event.id == what.ref && event.left > 0) {
            event.left--;
            fresh_add(event.x, event.y - 4);
            haul_sand(a);
            if (event.left <= 0) { say("ALL CLEAR!", "The diggers carried away all the fallen sand. The tunnel is open again.", a, false); end_event(); }
        }
        break;
    case T_DROP_IN: a->carry = 0; a->wait = 0.6f; break;
    case T_DROP:
        pile(what.f); a->carry = 0; settle_surface(); strip_dirty = true;
        a->node = surface_node(a->x); a->wait = 0.6f;
        break;
    case T_TAKE: {
        a->node = surface_node(a->x);
        if (live(what.ref)) {
            Crumb *c = crumb_by_id(what.ref);
            c->left--;
            a->greeted = false;
            a->carry = 2; a->carry_rgb = food_rgb(c->kind);
            a->crumb = c->id; a->has_laid = false;
            if (c->left <= 0) crumb_remove(c->id);
            strip_dirty = true;
            Room *r = room2(R_PANTRY, R_QUEEN);
            float spot[2]; pantry_spot(spot);
            Then t = act(T_STORE, 0); t.x = spot[0]; t.y = spot[1];
            const float extra[2] = { spot[0], spot[1] - 3 };
            walk_to(a, r->node, t, extra, 1);
        }
        break; }
    case T_STORE: {
        if (a->carry == 2 && F->npantry < 40) F->pantry[F->npantry++] = (Food){ what.x, what.y, a->carry_rgb };
        a->carry = 0; a->wait = 0.8f;
        int c = a->crumb; a->crumb = 0;
        if (live(c) && !crumb_by_id(c)->trail) { Crumb *cc = crumb_by_id(c); cc->trail = true; recruit(a, cc); }
        break; }
    case T_PICK_EGG: {
        Brood *b = brood_by_id(what.ref); Room *nursery = room(R_NURSERY);
        if (nursery && b) {
            b->carried = true;
            a->carry = 3; a->carry_rgb = 0xf4f0e2; a->brood = b->id;
            float spot[2]; nursery_spot(nursery, spot);
            Then t = act(T_PUT_EGG, b->id); t.x = spot[0]; t.y = spot[1];
            const float extra[2] = { spot[0], spot[1] - 3 };
            walk_to(a, nursery->node, t, extra, 1);
        } else if (b) b->claimed = false;
        break; }
    case T_PUT_EGG: {
        Brood *b = brood_by_id(what.ref);
        if (b) { b->x = what.x; b->y = what.y; b->carried = b->claimed = false; }
        a->carry = 0; a->brood = 0; a->wait = 1.0f;
        break; }
    case T_PICK_FOOD: {
        if (!F->npantry) { a->wait = 1; return; }
        a->carry = 2; a->carry_rgb = F->pantry[F->npantry - 1].rgb;
        int larvae[MAXBROOD], nl = 0;
        for (int i = 0; i < F->nbrood; i++) if (F->brood[i].stage == LARVA) larvae[nl++] = i;
        if (nl && rnd() < 0.6) {
            Brood *b = &F->brood[larvae[rr(0, nl)]]; Room *r = room2(R_NURSERY, R_QUEEN);
            const float extra[2] = { b->x + 7, b->y - 3 };
            walk_to(a, nearest_node(b->x, b->y, r->node), act(T_FEED, 0), extra, 1);
        } else {
            Room *q = room(R_QUEEN);
            const float extra[2] = { queen.x + 20, queen.y };
            walk_to(a, q->node, act(T_FEED, 0), extra, 1);
        }
        break; }
    case T_FEED: a->carry = 0; a->wait = 2.5f; break;
    case T_REST: a->wait = what.f; break;
    }
}

static Ant *the_guard(void) { for (int i = 0; i < nants; i++) if (ants[i].role == GUARD) return &ants[i]; return NULL; }

static void step_guard(Ant *g, float dt, float spd)
{
    int s = F->ent[0][0], inside = F->ent[0][1];
    float entrance = F->nx[s];
    double now = now_();
    if (now < g->greeting_until) { g->phase += dt * 8; return; }
    if (raining()) {                                         /* (just inside the door, out of the rain) */
        float tx = F->nx[inside], ty = F->ny[inside] + 2, dx = tx - g->x, dy = ty - g->y, d = hypotf(dx, dy), go = fminf(d, dt * spd);
        if (d > 0.5f) { g->x += dx / d * go; g->y += dy / d * go; g->ang = atan2f(dy, dx); g->phase += go * 0.55f; }
        else { g->ang = -(float)(PI / 2); g->phase += dt; }
        return;
    }
    bool beetle = event.on && event.kind == EV_BEETLE;
    bool chase = beetle && ((event.coming && fabsf(event.x - entrance) < 190) || (!event.coming && now - event.turned < 2.5));
    float target, fast;
    if (chase) { target = event.x + event.dir * 20 * (event.coming ? 1 : -1); fast = 1.8f; }
    else {
        for (int i = 0; i < nants; i++) {
            Ant *v = &ants[i];
            if (v->carry != 2 || v->greeted) continue;
            float dx = v->x - g->x, dy = v->y - g->y, d = hypotf(dx, dy);
            if (12 <= d && d <= 22 && fabsf(dy) < 8) {
                g->ang = atan2f(dy, dx); v->ang = g->ang + (float)PI; v->greeted = true;
                g->greeting_until = v->greeting_until = now + 0.8;
                g->home = entrance + (dx > 0 ? -16 : 16); g->has_home = true;
                return;
            }
        }
        if (!g->has_home) { g->home = entrance + 12; g->has_home = true; }
        target = g->home; fast = 1.0f;
    }
    float distance = target - g->x, step = fminf(fabsf(distance), dt * spd * fast);
    if (step) { g->x += copysignf(step, distance); g->ang = distance > 0 ? 0 : (float)PI; g->phase += step * 0.55f; }
    else if (chase) { g->ang = event.x > g->x ? 0 : (float)PI; g->phase += dt * 6; }
    else { g->ang = g->x > entrance ? (float)PI : 0; g->phase += dt; }
    float y = surface_y(g->x) - LIFT;                        /* (back up from inside after rain: a step at a time) */
    g->y += fabsf(y - g->y) > 3 ? clampf(y - g->y, -dt * spd, dt * spd) : y - g->y;
}

static void step_ant(Ant *a, float dt, float spd)
{
    if (a->role == GUARD) { step_guard(a, dt, spd); return; }
    double now = now_();
    if (now < a->greeting_until) { a->phase += dt * 8; return; }
    if (a->role == FORAGER && !a->carry && outside(a) && !raining())
        for (int i = 0; i < F->ncrumbs; i++) {                 /* (a scout passing hidden food: found!) */
            Crumb *c = &F->crumbs[i];
            if (c->left > 0 && !c->found && fabsf(c->x - a->x) < 26) { found(a, c); break; }
        }
    if (a->wait > 0) {
        a->wait -= dt;
        if (a->wait <= 0 && a->then.what) arrive(a);
        return;
    }
    if (!walking(a)) { if (a->then.what) arrive(a); else decide(a); return; }
    float tx = a->way[a->wi][0], ty = a->way[a->wi][1], dx = tx - a->x, dy = ty - a->y, dist = hypotf(dx, dy), go = spd * dt;
    if (dist > .5f && dx * cosf(a->ang) + dy * sinf(a->ang) < 0) go *= .2f;
    if (dist <= go) { a->x = tx; a->y = ty; a->wi++; }
    else { a->x += dx / dist * go; a->y += dy / dist * go; }
    if (dist > 0.5f) {
        float target = atan2f(dy, dx), diff = (float)(pymod(target - a->ang + PI, 2 * PI) - PI);
        a->ang += clampf(diff * fminf(1.0f, dt * 10), -dt * 11, dt * 11);
    }
    a->phase += fminf(go, dist) * 0.55f;
    if (a->carry == 2 && a->crumb && (!a->has_laid || hypotf(a->x - a->laid[0], a->y - a->laid[1]) > 9)) {   /* (a scent trail home) */
        int i = (trail_h + trail_n) % TRAIL_MAX;
        trail[i].x = a->x; trail[i].y = a->y; trail[i].t = now;
        if (trail_n < TRAIL_MAX) trail_n++; else trail_h = (trail_h + 1) % TRAIL_MAX;
        a->laid[0] = a->x; a->laid[1] = a->y; a->has_laid = true;
    }
}

static void brood_tick(float dt)
{
    double now = now_();
    F->lay_at += dt;
    Room *q = room(R_QUEEN);
    if (F->lay_at >= LAY_SECS && F->nbrood < 10 && nants + F->nbrood < MAX_ANTS) {
        F->lay_at = 0;
        float side = rnd() < 0.5 ? -1 : 1, x = queen.x + side * (float)uni(16, fmaxf(18, q->rx * q->k * 0.7f)), p[2];
        room_point(q, 0.3f, p);
        F->brood[F->nbrood++] = (Brood){ ++F->next_id, x, p[1] + 1, EGG, 0, false, false };
        strip_dirty = true;
        sayf("A NEW EGG", &queen, true, "%s laid an egg. Soon a nurse will carry it to the nursery.", QUEEN_NAME);
    }
    for (int i = 0; i < F->nbrood; i++) {
        Brood *b = &F->brood[i];
        b->age += dt;
        if (b->age < BROOD_SECS) continue;
        if (b->stage == EGG) { b->stage = LARVA; b->age = 0; sparkle(b->x, b->y, 0.6f); say("AN EGG HATCHED", "A tiny larva came out of an egg. The nurses will feed it.", NULL, true); }
        else if (b->stage == LARVA) { b->stage = PUPA; b->age = 0; sparkle(b->x, b->y, 0.6f); say("A COCOON", "A larva spun itself a cocoon. Now it's a pupa, changing into an ant inside.", NULL, true); }
        else if (F->npantry && nants < MAX_ANTS && !b->carried && F->ncrew < MAXCREW) {
            F->npantry--;
            float bx = b->x, by = b->y;
            memmove(&F->brood[i], &F->brood[i + 1], sizeof(Brood) * (size_t)(F->nbrood - i - 1)); F->nbrood--; i--;
            F->workers++;
            int count[3] = { 0, 0, 0 };
            for (int j = 0; j < nants; j++) if (ants[j].role <= NURSE) count[ants[j].role]++;
            static const float weight[3] = { 0.4f, 0.4f, 0.2f };
            int role = DIGGER;
            for (int r = 1; r < 3; r++) if (count[r] / weight[r] < count[role] / weight[role]) role = r;
            Crew *c = &F->crew[F->ncrew++];
            new_name(c->name, sizeof c->name); c->role = role;
            int home = room2(R_NURSERY, R_QUEEN)->node;
            Ant *a = &ants[nants++];
            ant_init(a, role, nearest_node(bx, by, home), bx, by - 3, c->name);
            a->has_born = true; a->born = now; a->wait = 3;
            sparkle(bx, by, 1.5f);
            char role_name[16]; snprintf(role_name, sizeof role_name, "%s", ROLE_NAMES[role]);
            for (char *p = role_name; *p; p++) if (*p >= 'A' && *p <= 'Z') *p = (char)(*p + 32);
            sayf("A NEW ANT!", a, false, "Say hello to %s the %s, just out of its cocoon! New ants are pale, and get darker.", c->name, role_name);
            strip_dirty = true;
        }
    }
}

/* ---- food turns up by itself */
static Crumb *add_crumb(float x, int kind, int left)
{
    if (kind < 0) { kind = food_kind % NFOODS; food_kind++; }
    if (F->ncrumbs >= MAXCRUMBS) return NULL;
    Crumb *c = &F->crumbs[F->ncrumbs++];
    memset(c, 0, sizeof *c);
    c->id = ++F->next_id; c->x = x; c->kind = kind; c->left = left; c->found = false; c->trail = true;
    strip_dirty = true; strip_at = -1e9;
    return c;
}

static void drop_food(void)
{
    if (now_() < food_at || raining()) return;
    bool pupa = false;
    for (int i = 0; i < F->nbrood; i++) if (F->brood[i].stage == PUPA) pupa = true;
    bool hungry = !F->npantry || (pupa && F->npantry < 2);
    const double *every = hungry ? FOOD_SOON : FOOD_EVERY;
    food_at = now_() + uni(every[0], every[1]);
    if (F->ncrumbs >= 3) return;
    add_crumb((float)uni(GX0 + 40, GX1 - 40), -1, 5);
}

/* ---- now and then, something happens */
static void start_event(void)
{
    double now = now_();
    bool nt = night();
    static int caves[MAXN]; int nc = 0;
    for (int n = NS; n < F->n; n++) {
        if (F->deg[n] != 2 || F->nr[n] > TUNNEL_R + 0.1f || F->ny[n] <= SURF + 40) continue;
        bool skip = false;
        for (int i = 0; i < F->nent; i++) if (F->ent[i][1] == n) skip = true;
        for (int i = 0; i < F->nrooms && !skip; i++) { Room *r = &F->rooms[i]; if (hypotf(F->nx[n] - F->nx[r->node], F->ny[n] - F->ny[r->node]) < r->rx + 16) skip = true; }
        if (!skip) caves[nc++] = n;
    }
    int kinds[4], nk = 0;
    kinds[nk++] = EV_RAIN;
    if (!nt) { kinds[nk++] = EV_BEETLE; kinds[nk++] = EV_STRAWBERRY; }
    if (nc) kinds[nk++] = EV_CAVEIN;
    int kind;
    if (norder) {
        kind = event_order[0]; memmove(event_order, event_order + 1, sizeof(int) * (size_t)--norder);
        bool ok = false; for (int i = 0; i < nk; i++) if (kinds[i] == kind) ok = true;
        if (!ok) kind = kinds[0];
    } else kind = kinds[rr(0, nk)];
    memset(&event, 0, sizeof event);
    event.on = true; event.id = ++event_ids; event.kind = kind;
    if (kind == EV_RAIN) {
        event.until = now + RAIN_SECS;
        for (int i = 0; i < nants; i++) {                     /* (everyone outside hurries in) */
            Ant *a = &ants[i];
            if (a->role == GUARD || !outside(a) || a->carry) continue;
            come_in(a); a->wait = 0;
            int best = 0; for (int k = 1; k < F->nent; k++) if (fabsf(F->nx[F->ent[k][0]] - a->x) < fabsf(F->nx[F->ent[best][0]] - a->x)) best = k;
            walk_to(a, F->ent[best][1], rest(2), NULL, 0);
        }
        say("IT'S RAINING!", "The ants hurry inside and close the doors with little plugs of sand, to keep the water out.", NULL, false);
    } else if (kind == EV_BEETLE) {
        float ex = F->nx[F->ent[0][0]];
        event.x = ex - GX0 > GX1 - ex ? GX0 + 20 : GX1 - 20;
        event.dir = event.x < ex ? 1 : -1; event.coming = true;
        Ant *g = the_guard();
        sayf("A BEETLE!", g, false, "A beetle is creeping towards the nest. Watch %s the guard!", g ? g->name : "the guard");
    } else if (kind == EV_CAVEIN) {
        int n = caves[rr(0, nc)];
        event.node = n; event.x = F->nx[n]; event.y = F->ny[n] + TUNNEL_R - 1; event.left = event.total = 6;
        for (int i = 0; i < 3; i++) fresh_add(F->nx[n] + (i - 1) * 6, F->ny[n]);
        sparkle(F->nx[n], F->ny[n], 0.8f);
        say("OH NO, A CAVE-IN!", "Some sand fell into a tunnel. The diggers rush over to clear it, one load at a time.", NULL, false);
    } else {
        float ex = F->nx[F->ent[0][0]], x = (float)uni(GX0 + 60, GX1 - 60);
        if (fabsf(x - ex) < 120) x = ex + copysignf(160, (GX0 + GX1) / 2.0f - ex);
        Crumb *c = add_crumb(x, STRAWBERRY, 14);
        event.crumb = c ? c->id : 0;
        say("A STRAWBERRY!", "A big strawberry fell in the grass. It's far too big for one ant: can the scouts find it?", NULL, false);
    }
    strip_dirty = true; strip_at = -1e9;
}

static void end_event(void)
{
    event.on = false;
    event_at = now_() + uni(EVENT_EVERY[0], EVENT_EVERY[1]);
    strip_dirty = true; strip_at = -1e9;
}

static void event_tick(float dt)
{
    double now = now_();
    if (!event.on) { if (now >= event_at) start_event(); return; }
    if (event.kind == EV_RAIN && now >= event.until) {
        say("THE RAIN STOPPED", "The diggers take the plugs out of the doors, and the ants go back outside.", NULL, false);
        end_event();
    } else if (event.kind == EV_BEETLE) {
        Ant *g = the_guard();
        if (event.coming) {
            event.x += event.dir * 14 * dt; event.phase += dt * 7;
            if (g && fabsf(g->x - event.x) < 24) {
                event.coming = false; event.dir = -event.dir; event.turned = now;
                sayf("GO AWAY, BEETLE!", g, false, "%s the guard opens its big jaws, and the beetle turns round.", g->name);
            } else if (!g && fabsf(event.x - F->nx[F->ent[0][0]]) < 30) { event.coming = false; event.dir = -event.dir; event.turned = now; }
        } else {
            event.x += event.dir * 34 * dt; event.phase += dt * 14;
            if (!(GX0 + 14 < event.x && event.x < GX1 - 14)) {
                sayf("PHEW!", g, false, "%s chased the beetle away. The nest is safe!", g ? g->name : "The guard");
                end_event();
            }
        }
    } else if (event.kind == EV_STRAWBERRY && !live(event.crumb)) {
        say("ALL GONE!", "The whole strawberry is in the pantry now. Lots of ants working together carried it all.", NULL, false);
        end_event();
    }
}

/* ---- Settings: speed, facts, colours, a new farm */
static void show_page(const char *title, const char *sub, kbutton *b, int n, int boxes[][4])
{
    k_page(&screen, title, sub, b, n, GOLD, GOLD_TEXT, 1, boxes);
    afx_show(0, 0, 0, 0); afx_forget(); kp_present();
}

static int choose(const char *title, const char *sub, kbutton *b, int n, double timeout)
{
    int boxes[K_PAGE_MAX][4];
    show_page(title, sub, b, n, boxes);
    double start = now_(); ktaps taps; k_taps_start(&taps);
    while (now_() - start < timeout && !quit_) {
        int k = k_taps_poll(&taps, boxes, n);
        if (k >= 0) return k;
        if (k_sim > 0) return -1;
        kp_sleep(0.03);
    }
    return -1;
}

static bool restart_;
static void speed_label(char *b, int n) { snprintf(b, (size_t)n, "Speed: %s", speed_busy() ? "Busy" : "Calm"); }
static void speed_tap(void) { k_conf_set(&conf, "antfarm.conf", "SPEED", speed_busy() ? "calm" : "busy"); }
static void facts_label(char *b, int n) { snprintf(b, (size_t)n, "Ant facts: %s", facts_on() ? "On" : "Off"); }
static void facts_tap(void) { k_conf_set(&conf, "antfarm.conf", "FACTS", facts_on() ? "0" : "1"); }
static void colors_label(char *b, int n) { snprintf(b, (size_t)n, "Colour-coded ants: %s", colors_on() ? "On" : "Off"); }
static void colors_tap(void) { k_conf_set(&conf, "antfarm.conf", "COLORS", colors_on() ? "0" : "1"); }
static void new_label(char *b, int n) { snprintf(b, (size_t)n, "Start a new farm\xE2\x80\xA6"); }
static void new_tap(void)
{
    kbutton c[2] = { { "new", "Yes: a new farm" }, { "close", "No, keep this one" } };
    if (choose("Start a new farm?", "The tunnels, the hill and every ant but ten go", c, 2, 60) == 0) restart_ = true;
}
static void show_settings(void) { afx_show(0, 0, 0, 0); afx_forget(); kp_present(); }

static void settings(void)
{
    static const koption opts[] = { { "speed", speed_label, speed_tap }, { "facts", facts_label, facts_tap },
                                    { "colors", colors_label, colors_tap }, { "new", new_label, new_tap } };
    farm_save();
    restart_ = false;
    k_settings(&screen, show_settings, opts, 4, GOLD, GOLD_TEXT);
    hold_shown = -1;
    if (restart_) new_farm(true);
    else draw_all();
}

/* the hold bar (press and hold for Settings), k of it filled, under the strip */
static void draw_hold(float k)
{
    static uint32_t under[160 * 3]; static bool kept;
    const int x0 = GX0 + 12, y0 = GY0 + 96, w = 160, h = 3;
    int fill = k > 0 ? (int)lroundf(w * k) : -1;
    if (fill == hold_shown) return;
    if (hold_shown < 0 && !kept) {                             /* (what's under it, to put back) */
        for (int y = 0; y < h; y++) memcpy(under + y * w, screen.px + (size_t)(y0 + y) * screen.stride + x0, (size_t)w * 4);
        kept = true;
    }
    hold_shown = fill;
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        uint32_t p = under[y * w + x];
        if (fill >= 0) p = x < fill ? 0xf4eedeu : k_rgb(k_r(p) * 140 >> 8, k_g(p) * 140 >> 8, k_b(p) * 140 >> 8);
        screen.px[(size_t)(y0 + y) * screen.stride + x0 + x] = p;
    }
    if (fill < 0) kept = false;
    afx_show(x0, y0, w, h);
}

/* ---- the frame */
static void draw_frame(void)
{
    afx_ants_clear();
    double now = now_();
    bool colors = colors_on();
    while (trail_n && now - trail[trail_h].t > TRAIL_SECS) { trail_h = (trail_h + 1) % TRAIL_MAX; trail_n--; }
    for (int i = 0; i < trail_n; i++) { int k = (trail_h + i) % TRAIL_MAX; afx_ant(trail[k].x, trail[k].y, 0, (float)(1 - (now - trail[k].t) / TRAIL_SECS), 1, 0, 0, 9); }
    while (F->nfresh && now - F->fresh[0].t >= 60) { memmove(F->fresh, F->fresh + 1, sizeof(Fresh) * (size_t)(F->nfresh - 1)); F->nfresh--; }
    for (int i = 0; i < F->nfresh; i++) afx_ant(F->fresh[i].x, F->fresh[i].y + 3, 0, (float)(now - F->fresh[i].t), 1, 0, 0, 6);
    for (int i = 0; i < F->npantry; i++) { Food *p = &F->pantry[i]; afx_ant(p->x, p->y, 0.3f * ((int)p->x % 5 - 2), 0, 1.0f, 0, p->rgb, 5); }
    if (event.on && event.kind == EV_CAVEIN) afx_ant(event.x, event.y, 0, 0, (float)event.left / event.total, 0, 0, 13);
    for (int i = 0; i < F->nbrood; i++) {
        Brood *b = &F->brood[i];
        if (b->carried) continue;
        afx_ant(b->x, b->y, 0.2f * ((int)(b->x * 7) % 5 - 2), 0, 1.0f, 0, 0, 2 + b->stage);
    }
    Ant *top = news.on && now < news_until ? news.ant : NULL;
    afx_ant(queen.x, queen.y, queen.ang, queen.phase, ANT_SIZE, 0, 0, 1);
    afx_style(colors ? GOLD : 0, 0, top == &queen);
    for (int pass = 0; pass < 2; pass++)                         /* (the one ringed on top) */
        for (int i = 0; i < nants; i++) {
            Ant *a = &ants[i];
            if ((a == top) != pass) continue;
            afx_ant(a->x, a->y, a->ang, a->phase, ANT_SIZE, a->carry, a->carry_rgb, a->kind);
            afx_style(colors ? ROLE_COLORS[a->role] : 0, a->has_born ? (float)(1 - (now - a->born) / CALLOW_SECS) : 0, a == top);
            if (a->role == GUARD && now < a->greeting_until) {
                float x = a->x + cosf(a->ang) * 9 * ANT_SIZE / 1.25f, y = a->y + sinf(a->ang) * 9 * ANT_SIZE / 1.25f - 6;
                afx_ant(x, y, 0, (float)((a->greeting_until - now) / 0.8), 1, 0, 0, 7);
            }
        }
    if (event.on && event.kind == EV_BEETLE) afx_ant(event.x, surface_y(event.x) - LIFT - 1, event.dir > 0 ? 0 : (float)PI, event.phase, 1.4f, 0, 0, 12);
    if (raining()) afx_rain(now);
    int keep = 0;
    for (int i = 0; i < nsparkles; i++) if (now - sparkles[i].t < SPARKLE_SECS) sparkles[keep++] = sparkles[i];
    nsparkles = keep;
    for (int i = 0; i < nsparkles; i++) afx_ant(sparkles[i].x, sparkles[i].y, 0, (float)((now - sparkles[i].t) / SPARKLE_SECS), sparkles[i].size, 0, 0, 10);
    if (top) { afx_ant(top->x, top->y, 0, (float)now, (top == &queen ? 19 : 13) * ANT_SIZE, 0, GOLD, 8); afx_style(0, 0, 1); }
    afx_frame();
}

/* ---- running */
static int event_kind(const char *s)
{
    return !strcmp(s, "rain") ? EV_RAIN : !strcmp(s, "beetle") ? EV_BEETLE : !strcmp(s, "cavein") ? EV_CAVEIN : !strcmp(s, "strawberry") ? EV_STRAWBERRY : -1;
}

int antfarm_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    if ((e = getenv("ANT_EVENT_EVERY")) && *e) sscanf(e, "%lf,%lf", &EVENT_EVERY[0], &EVENT_EVERY[1]);
    if (k_sim > 0 && (e = getenv("ANT_BROOD_X")) && *e) BROOD_X = atof(e);
    if ((e = getenv("ANT_EVENTS")) && *e) {
        char buf[128]; snprintf(buf, sizeof buf, "%s", e);
        for (char *t = strtok(buf, ","); t && norder < 16; t = strtok(NULL, ",")) { int k = event_kind(t); if (k >= 0) event_order[norder++] = k; }
    }
    k_conf_read(&conf, "antfarm.conf");
    k_conf_read(&device, "../device.conf");
    k_seed(&R, (e = getenv("APP_SEED")) && *e ? (uint64_t)atoll(e) : (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    F = malloc(sizeof *F);
    if (!F) { printf("antfarm: no memory for the farm\n"); return 1; }
    afx_limit(GY1);                                             /* (the ants: never over the bar) */
    if (afx_open((e = getenv("ANT_FB")) && *e ? e : "/dev/fb0") != 0) { printf("antfarm: couldn't open the screen\n"); return 1; }
    afx_rotate(kp_rotated());                                   /* (the screen upside down: Device settings > Display) */
    screen = k_view(afx_background(), W, H, W);
    afx_sand(GX0, SURF, GX1, GY1);
    fact_i = rr(0, NFACTS); fact_at = now_();
    event_at = now_() + uni(EVENT_EVERY[0], EVENT_EVERY[1]);
    place();
    part = daypart();
    food_kind = rr(0, 8);
    food_at = now_() + uni(FOOD_SOON[0], FOOD_SOON[1]);
    saved_at = now_();
    if (farm_load()) {}
    else if (farm_import()) farm_save();                       /* (farm.json stays: antfarm.py could still read it) */
    else new_farm(false);
    draw_all();
    make_ants();

    const float frame = 1.0f / FPS;
    int last_min = -1; double light_at = -1e9;
    while (!quit_) {
        double t0 = now_();
        if (k_sim > 0 && t0 >= k_sim) break;
        kpress ev[4]; int nev = k_presses(&presses, ev, 4);
        bool hold = false;
        for (int i = 0; i < nev; i++) if (ev[i].kind == K_HOLD) hold = true;
        if (hold) { draw_hold(0); settings(); continue; }
        draw_hold(k_hold_frac(&presses));
        ktm lt; k_local(k_wall(), &lt);
        int pt = daypart(); bool nt = pt == NIGHT;
        float spd = speed() * (nt ? 0.6f : 1.0f);
        if (pt != part) {
            draw_all();
            if (pt == DAY) say("GOOD MORNING!", "The sun is up. The ants wake up, and the foragers go out to look for breakfast.", NULL, false);
            else if (pt == DUSK && part == DAY) say("GOOD EVENING", "It's getting dark. Soon the ants will snuggle up together for the night.", NULL, false);
            else if (nt) say("NIGHT-NIGHT", "Most of the ants sleep close to the queen. A few nurses stay up to look after the babies.", &queen, false);
            part = pt;
        }
        dig_tokens = fmin(3.0, dig_tokens + frame * DIGS_PER_HOUR / 3600.0 * (nt ? 0.3 : 1.0) * (speed_busy() ? 1.6 : 1.0));
        for (int i = 0; i < nants; i++) step_ant(&ants[i], frame, spd);
        queen.ang = 0.25f * sinf((float)(now_() * 0.3)); queen.phase += frame * 0.4f;
        drop_food();
        event_tick(frame);
        brood_tick(frame * (k_sim > 0 ? (float)BROOD_X : 1));
        if (now_() - fact_at > FACT_SECS) { fact_i++; fact_at = now_(); strip_dirty = true; }
        int m = lt.hour * 60 + lt.min;
        if (m != last_min) { last_min = m; strip_dirty = true; }
        const char *head, *body;
        bool any = panel_text(&head, &body);
        if (any != shown_any || (any && (strcmp(head, shown_head) || strcmp(body, shown_body)))) strip_dirty = true;
        draw_strip(false);
        draw_frame();
        kp_present();
        if (now_() - saved_at > kp_autosave() && k_sim <= 0) { farm_save(); saved_at = now_(); }
        if (k_sim <= 0 && now_() - light_at >= 60) {           /* (the backlight: the device's day and night brightness) */
            light_at = now_();
            k_conf_read(&device, "../device.conf");
            bool dim = k_is_night(&device, k_wall());
            kp_backlight(atoi(k_conf_get(&device, dim ? "NIGHT_BRIGHTNESS" : "DAY_BRIGHTNESS", dim ? "30" : "100")));
        }
        if (k_sim > 0) k_advance(frame);
        else kp_sleep(frame - (now_() - t0));
    }
    farm_save();
    return 0;
}
