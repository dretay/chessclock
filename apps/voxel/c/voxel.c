/*
 * Voxel builds in C: voxel.py on the kit (kit/), the app on the frame (and a microcontroller's). A crafting recipe
 * filled in, then a build going up block by block, then the next build. The build plans are projects.py's, made
 * into a table by make_projects.py (projects_gen.h). Its functions are voxel.py's, under the same names.
 *
 * Not the same as voxel.py: its own random numbers (krng), so the builds come in another order.
 * Environment as voxel.py's: VOXEL_FB (the screen), APP_SIM, APP_NOW, APP_SEED, APP_DATA.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "kit.h"
#include "kit_port.h"
#include "kfx.h"
#include "projects_gen.h"

#define W KIT_W
#define H KIT_H
#define FPS 8
#define RECIPE_SECONDS 6
#define FINISHED_SECONDS 10
static const int HOLD[4] = { 26, 80, 186, 83 };
#define BLOCK 20
#define INK 0x233933u
#define SOFT_INK 0x445a51u
#define PAPER 0xf9f3dcu
#define ACCENT 0xb7da9eu

enum { OAK_LOG, OAK_PLANKS, STONE, STONE_BRICKS, COPPER_INGOT, BLOCK_OF_COPPER, BIRCH_LOG, BIRCH_PLANKS, SPRUCE_LOG, SPRUCE_PLANKS,
       BRICK, BRICKS, SAND, SANDSTONE, RED_SAND, RED_SANDSTONE, SNOWBALL, SNOW_BLOCK, PRISMARINE_SHARD, PRISMARINE_CRYSTALS,
       PRISMARINE, SEA_LANTERN, NETHER_QUARTZ, BLOCK_OF_QUARTZ, IRON_INGOT, BLOCK_OF_IRON, GOLD_INGOT, BLOCK_OF_GOLD,
       LAPIS_LAZULI, BLOCK_OF_LAPIS, ANDESITE, POLISHED_ANDESITE, GRASS, NMATERIALS };
static const struct { const char *name; uint32_t rgb; } MATERIALS[NMATERIALS] = {
    { "Oak log", 0x8e633a }, { "Oak planks", 0xdca55b }, { "Stone", 0x99a3a8 }, { "Stone bricks", 0x799497 },
    { "Copper ingot", 0xda875d }, { "Block of copper", 0xc66e4c }, { "Birch log", 0xb0a884 }, { "Birch planks", 0xeccf88 },
    { "Spruce log", 0x644a35 }, { "Spruce planks", 0x9e6f4a }, { "Brick", 0xb26650 }, { "Bricks", 0xa8503e },
    { "Sand", 0xe1c993 }, { "Sandstone", 0xdcbb70 }, { "Red sand", 0xdb8c52 }, { "Red sandstone", 0xbe6a3a },
    { "Snowball", 0xe9f7fb }, { "Snow block", 0xdeeff5 }, { "Prismarine shard", 0x4da38e }, { "Prismarine crystals", 0xa6e5d3 },
    { "Prismarine", 0x499183 }, { "Sea lantern", 0xbcf3dc }, { "Nether quartz", 0xf1e6da }, { "Block of quartz", 0xebe0cc },
    { "Iron ingot", 0xbdc7cb }, { "Block of iron", 0xadbdc4 }, { "Gold ingot", 0xfbcf50 }, { "Block of gold", 0xebb533 },
    { "Lapis lazuli", 0x446dbf }, { "Block of lapis lazuli", 0x3f5bac }, { "Andesite", 0x969692 }, { "Polished andesite", 0xa09c90 },
    { "Grass", 0x8aae6b },
};
enum { T_GRASS, T_DESERT, T_SNOW, T_WATER, T_CREEK };
static const uint32_t TERRAIN[5] = { 0x8aae6b, 0xe1c993, 0xc9e2ef, 0x61a2af, 0x8aae6b };

/* a recipe: what it makes, its slots (slot, ingredient), how many */
typedef struct { int material, nslots, slot[9], ingredient[9], output; } Recipe;
static Recipe RECIPES[16]; static int nrecipes;
static void recipe(int ingredient, int material, const int *slots, int n, int output)
{
    Recipe *r = &RECIPES[nrecipes++];
    r->material = material; r->nslots = n; r->output = output;
    for (int i = 0; i < n; i++) { r->slot[i] = slots[i]; r->ingredient[i] = ingredient; }
}
static void recipes_init(void)
{
    static const int ONE[1] = { 4 }, SQUARE[4] = { 0, 1, 3, 4 }, FULL[9] = { 0, 1, 2, 3, 4, 5, 6, 7, 8 };
    recipe(OAK_LOG, OAK_PLANKS, ONE, 1, 4); recipe(STONE, STONE_BRICKS, SQUARE, 4, 4); recipe(COPPER_INGOT, BLOCK_OF_COPPER, FULL, 9, 1);
    recipe(BIRCH_LOG, BIRCH_PLANKS, ONE, 1, 4); recipe(SPRUCE_LOG, SPRUCE_PLANKS, ONE, 1, 4); recipe(BRICK, BRICKS, SQUARE, 4, 1);
    recipe(SAND, SANDSTONE, SQUARE, 4, 1); recipe(RED_SAND, RED_SANDSTONE, SQUARE, 4, 1); recipe(SNOWBALL, SNOW_BLOCK, SQUARE, 4, 1);
    recipe(PRISMARINE_SHARD, PRISMARINE, SQUARE, 4, 1);
    recipe(PRISMARINE_SHARD, SEA_LANTERN, FULL, 9, 1);
    for (int i = 0; i < 9; i++) if (i != 0 && i != 2 && i != 6 && i != 8) RECIPES[nrecipes - 1].ingredient[i] = PRISMARINE_CRYSTALS;
    recipe(NETHER_QUARTZ, BLOCK_OF_QUARTZ, SQUARE, 4, 1); recipe(IRON_INGOT, BLOCK_OF_IRON, FULL, 9, 1); recipe(GOLD_INGOT, BLOCK_OF_GOLD, FULL, 9, 1);
    recipe(LAPIS_LAZULI, BLOCK_OF_LAPIS, FULL, 9, 1); recipe(ANDESITE, POLISHED_ANDESITE, SQUARE, 4, 4);
}

static uint32_t tint(uint32_t rgb, float f)
{
    int r = (int)(k_r(rgb) * f), g = (int)(k_g(rgb) * f), b = (int)(k_b(rgb) * f);
    return k_rgb(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
}

static void poly(kimg *d, const float *xy, int n, uint32_t fill, uint32_t outline)
{
    k_poly(d, xy, n, fill); k_poly_outline(d, xy, n, outline);
}

static void cube(kimg *d, float x, float y, int size, uint32_t color, bool highlight, int thickness)
{
    float rise = (float)(size / 2), height = thickness ? (float)thickness : (float)size;
    uint32_t edge = tint(color, 0.64f);
    float lx = x - size, ly = y + rise, rx = x + size, ry = y + rise, fx = x, fy = y + size, bx = x, by = y + size + height;
    float a[8] = { lx, ly, fx, fy, bx, by, lx, ly + height }; poly(d, a, 4, tint(color, 0.83f), edge);
    float b[8] = { fx, fy, rx, ry, rx, ry + height, bx, by }; poly(d, b, 4, tint(color, 0.68f), edge);
    float c[8] = { x, y, rx, ry, fx, fy, lx, ly }; poly(d, c, 4, tint(color, 1.16f), highlight ? 0xfff2ae : edge);
}

static void rrect_outline(kimg *d, float x0, float y0, float x1, float y1, float r, uint32_t fill, uint32_t outline)
{
    k_rrect(d, x0, y0, x1, y1, r, outline); k_rrect(d, x0 + 1, y0 + 1, x1 - 1, y1 - 1, r - 1, fill);
}

/* ---------------------------------------------------------------- the app */
static krng R;
static kshuffle order;
static int project_no = -1, builds;
static const char *title; static int terrain;
typedef struct { int x, y, z, m, i; } Block;
static Block plan[256]; static int nplan;
static int bill_m[NMATERIALS], bill_n[NMATERIALS], nbill;   /* (the materials, in the order they first come) */
static const Recipe *recipes[16]; static int nrec;
static double started;
static kimg screen, background, image;
static bool have_previous; static int previous[6];
static float hold_k;
static volatile int quit_;
void voxel_stop(void) { quit_ = 1; }

static int bill_of(int m) { for (int i = 0; i < nbill; i++) if (bill_m[i] == m) return bill_n[i]; return 0; }

static int by_build(const void *a, const void *b)            /* (z, x + y, then (x, y, z)) */
{
    const Block *p = a, *q = b;
    if (p->z != q->z) return p->z - q->z;
    if (p->x + p->y != q->x + q->y) return (p->x + p->y) - (q->x + q->y);
    if (p->x != q->x) return p->x - q->x;
    if (p->y != q->y) return p->y - q->y;
    return p->z - q->z;
}
static int by_sum(const void *a, const void *b)              /* (stable: x + y + z, then where it was) */
{
    const Block *p = a, *q = b;
    int s = (p->x + p->y + p->z) - (q->x + q->y + q->z);
    return s ? s : p->i - q->i;
}

static void anchor(int x, int y, int z, float *ax, float *ay) { *ax = 251.0f + (x - y) * BLOCK; *ay = 252.0f + (x + y) * (BLOCK / 2) - z * BLOCK; }

static void draw_background(void)
{
    kimg *d = &background;
    k_fill(d, PAPER);
    k_rrect(d, 18, 86, 566, 459, 18, 0xdae8c4);
    k_rrect(d, 582, 86, 781, 459, 18, 0xe8e0c2);
    Block cells[11 * 7]; int n = 0;
    for (int x = -1; x < 10; x++) for (int y = -1; y < 6; y++) { cells[n] = (Block){ x, y, 0, 0, n }; n++; }
    qsort(cells, (size_t)n, sizeof cells[0], by_sum);
    for (int i = 0; i < n; i++) {
        int x = cells[i].x, y = cells[i].y, t = terrain == T_CREEK && 2 <= x && x <= 6 ? T_WATER : terrain;
        uint32_t color = tint(TERRAIN[t], 0.92f + (((x * 11 + y * 7) % 5 + 5) % 5) * 0.035f);
        float ax, ay; anchor(x, y, -1, &ax, &ay);
        cube(d, ax, ay, BLOCK, color, false, 0);
    }
    k_text(d, 27, 58, title, k_font(16, true), SOFT_INK, "la");
    char s[32]; snprintf(s, sizeof s, "Build no. %d", builds);
    k_text(d, 777, 60, s, k_font(13, false), SOFT_INK, "ra");
}

static void new_project(void)
{
    project_no = k_shuffle_next(&order); builds++;                /* (the builds in a random order) */
    title = PROJECTS[project_no].title; terrain = PROJECTS[project_no].terrain;
    nplan = 0; nbill = 0;
    for (int i = 0; i < PROJECTS[project_no].n && nplan < 256; i++) {
        const uint8_t *b = BLOCKS[PROJECTS[project_no].first + i];
        plan[nplan] = (Block){ b[0], b[1], b[2], b[3], nplan }; nplan++;
        int k = 0; while (k < nbill && bill_m[k] != b[3]) k++;
        if (k == nbill) { bill_m[nbill] = b[3]; bill_n[nbill++] = 0; }
        bill_n[k]++;
    }
    qsort(plan, (size_t)nplan, sizeof plan[0], by_build);
    for (int i = 0; i < nplan; i++) plan[i].i = i;
    nrec = 0;
    for (int i = 0; i < nrecipes; i++) if (bill_of(RECIPES[i].material)) recipes[nrec++] = &RECIPES[i];
    started = k_now();
    have_previous = false;
    draw_background();
}

static void draw_recipe(kimg *d, const Recipe *r, int filled)
{
    k_text(d, 598, 105, "Crafting recipe", k_font(18, true), INK, "la");
    for (int slot = 0; slot < 9; slot++) {
        int x = 600 + slot % 3 * 33, y = 166 + slot / 3 * 33, ing = -1;
        rrect_outline(d, x, y, x + 29, y + 29, 4, PAPER, 0xcbc2a2);
        for (int i = 0; i < filled && i < r->nslots; i++) if (r->slot[i] == slot) ing = r->ingredient[i];
        if (ing >= 0) {
            bool thin = ing == COPPER_INGOT || ing == IRON_INGOT || ing == GOLD_INGOT || ing == BRICK;
            cube(d, x + 15, y + (thin ? 8 : 5), 10, MATERIALS[ing].rgb, false, thin ? 4 : 0);
        }
    }
    float xy[4] = { 706, 212, 725, 212 }; k_line(d, xy, 2, 2, SOFT_INK);
    float tri[6] = { 725, 207, 733, 212, 725, 217 }; k_poly(d, tri, 3, SOFT_INK);
    if (filled == r->nslots) cube(d, 752, 194, 13, MATERIALS[r->material].rgb, false, 0);
    char s[96]; snprintf(s, sizeof s, "%d \xC3\x97 %s", r->output, MATERIALS[r->material].name);
    const kfont *of = k_font(15, true);
    if (k_textlength(of, s) > 175) of = k_font(13, true);
    k_text(d, 598, 281, s, of, INK, "la");
    int batches = (bill_of(r->material) + r->output - 1) / r->output;
    snprintf(s, sizeof s, "Batches needed: %d", batches); k_text(d, 598, 307, s, k_font(13, false), SOFT_INK, "la");
    k_text(d, 598, 336, "Ingredients for this build", k_font(13, true), INK, "la");
    int seen[9], amount[9], ns = 0;
    for (int i = 0; i < r->nslots; i++) {
        int k = 0; while (k < ns && seen[k] != r->ingredient[i]) k++;
        if (k == ns) { seen[ns] = r->ingredient[i]; amount[ns++] = 0; }
        amount[k]++;
    }
    for (int i = 0; i < ns; i++) {
        int y = 360 + i * 22;
        k_rrect(d, 599, y + 3, 608, y + 12, 2, MATERIALS[seen[i]].rgb);
        snprintf(s, sizeof s, "%d \xC3\x97 %s", amount[i] * batches, MATERIALS[seen[i]].name);
        k_text(d, 614, y, s, k_font(12, false), SOFT_INK, "la");
    }
}

static void paint_hold(void)
{
    static khold h;
    h.kept = false; h.shown = -1;                            /* (over the picture as it is now) */
    if (k_hold_bar(&screen, HOLD, hold_k, &h)) kfx_show(HOLD[0], HOLD[1], HOLD[2] - HOLD[0], HOLD[3] - HOLD[1]);
}

static void draw(const Recipe *r, int filled, int count, bool finished, const ktm *minute)
{
    kimg *d = &image;
    k_paste(d, &background, 0, 0);
    char s[64]; snprintf(s, sizeof s, "%d:%02d %s", minute->hour % 12 ? minute->hour % 12 : 12, minute->min, minute->hour >= 12 ? "PM" : "AM");
    k_text(d, 22, -6, s, k_font(54, true), INK, "la");
    if (r) draw_recipe(d, r, filled);
    else {
        k_text(d, 598, 105, finished ? "Build complete" : "Building", k_font(18, true), INK, "la");
        for (int i = 0; i < nbill; i++) {
            int y = 148 + i * 40, placed = 0;
            for (int j = 0; j < count; j++) if (plan[j].m == bill_m[i]) placed++;
            cube(d, 612, y, 11, MATERIALS[bill_m[i]].rgb, false, 0);
            k_text(d, 633, y, MATERIALS[bill_m[i]].name, k_font(13, true), INK, "la");
            snprintf(s, sizeof s, "%d / %d", placed, bill_n[i]); k_text(d, 633, y + 20, s, k_font(13, false), SOFT_INK, "la");
        }
        snprintf(s, sizeof s, "%d / %d blocks", count, nplan); k_text(d, 598, 344, s, k_font(15, true), INK, "la");
        k_rrect(d, 598, 373, 765, 383, 5, PAPER);
        if (count) {
            int end = 598 + (int)fmax(4, rint(167.0 * count / nplan));
            k_rrect(d, 598, 373, end, 383, 5, 0x64916c);
        }
    }
    int latest = count && !finished ? count - 1 : -1;
    static Block shown[256];
    memcpy(shown, plan, sizeof(Block) * (size_t)count);
    qsort(shown, (size_t)count, sizeof shown[0], by_sum);
    for (int i = 0; i < count; i++) {
        float ax, ay; anchor(shown[i].x, shown[i].y, shown[i].z, &ax, &ay);
        cube(d, ax, ay, BLOCK, MATERIALS[shown[i].m].rgb, shown[i].i == latest, 0);
    }
    k_paste(&screen, d, 0, 0);
    kfx_show(0, 0, 0, 0); kfx_forget();
    if (hold_k > 0) paint_hold();
}

static void step(float dt)
{
    double elapsed = k_now() - started, crafting = nrec * RECIPE_SECONDS, building = nplan / 5.0;
    if (elapsed >= crafting + building + FINISHED_SECONDS) { new_project(); elapsed = 0; crafting = nrec * RECIPE_SECONDS; building = nplan / 5.0; }
    const Recipe *r = NULL; int filled = 0, count = 0; bool finished = false;
    if (elapsed < crafting) {
        r = recipes[(int)(elapsed / RECIPE_SECONDS)];
        filled = (int)(fmod(elapsed, RECIPE_SECONDS) * 3); if (filled > r->nslots) filled = r->nslots;
    } else {
        finished = elapsed >= crafting + building;
        count = finished ? nplan : (int)((elapsed - crafting) * 5);
        if (count > nplan) count = nplan;
    }
    ktm minute; k_local(k_wall(), &minute);
    int key[6] = { r ? (int)(r - RECIPES) : -1, filled, count, finished, minute.hour, minute.min };
    if (!have_previous || memcmp(key, previous, sizeof key)) { draw(r, filled, count, finished, &minute); memcpy(previous, key, sizeof key); have_previous = true; }
}

static void draw_hold(float k)
{
    if (k != hold_k) { hold_k = k; paint_hold(); }
}

/* ---- Settings: the next build */
static void next_label(char *b, int n) { snprintf(b, (size_t)n, "Skip to next build"); }
static void next_tap(void) { new_project(); }
static void show_page(void) { kfx_show(0, 0, 0, 0); kfx_forget(); kp_present(); }
static void settings(void)
{
    static const koption opts[] = { { "next", next_label, next_tap } };
    k_settings(&screen, show_page, opts, 1, ACCENT, INK);
    have_previous = false;
}

int voxel_main(void)
{
    const char *e;
    kp_start();
    if ((e = getenv("APP_SIM")) && *e) k_sim = atof(e);
    k_seed(&R, (e = getenv("APP_SEED")) && *e ? (uint64_t)atoll(e) : (uint64_t)(kp_utc() * 1000) ^ 0x5DEECE66Dull);
    if (kfx_open((e = getenv("VOXEL_FB")) && *e ? e : "/dev/fb0") != 0) { printf("voxel: couldn't open the screen\n"); return 1; }
    kfx_rotate(kp_rotated());                                   /* (the screen upside down: Device settings > Display) */
    screen = kfx_screen();
    background = k_new(W, H); image = k_new(W, H);
    if (!background.px || !image.px) { printf("voxel: no memory\n"); return 1; }
    recipes_init();
    k_shuffle_init(&order, NPROJECTS, &R);
    new_project();
    step(0);
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    return 0;
}
