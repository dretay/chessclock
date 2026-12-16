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
#define FPS 20
#define RECIPE_SECONDS 6
#define FINISHED_SECONDS 10
static const int HOLD[4] = { 26, 91, 186, 94 };
#define INK 0xfff7e8u
#define SOFT_INK 0xc4cdcau
#define PAPER 0x141a1cu
#define GOLD 0xffc479u
#define ACCENT 0xb7da9eu

#include "../fx/voxelfx.h"
static const char *const MATERIALS[NMATERIALS] = {
    "Oak log", "Oak planks", "Stone", "Stone bricks",
    "Copper ingot", "Block of copper", "Birch log", "Birch planks",
    "Spruce log", "Spruce planks", "Brick", "Bricks",
    "Sand", "Sandstone", "Red sand", "Red sandstone",
    "Snowball", "Snow block", "Prismarine shard", "Prismarine crystals",
    "Prismarine", "Sea lantern", "Nether quartz", "Block of quartz",
    "Iron ingot", "Block of iron", "Gold ingot", "Block of gold",
    "Lapis lazuli", "Block of lapis lazuli", "Andesite", "Polished andesite",
    "Grass",
};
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

static void rrect_outline(kimg *d, float x0, float y0, float x1, float y1, float r, uint32_t fill, uint32_t outline)
{
    k_rrect(d, x0, y0, x1, y1, r, outline); k_rrect(d, x0 + 1, y0 + 1, x1 - 1, y1 - 1, r - 1, fill);
}

/* ---------------------------------------------------------------- the app */
static krng R;
static kshuffle order;
static int project_no = -1, builds;
static const char *title; static int terrain;
static Block plan[256]; static int nplan;
static int bill_m[NMATERIALS], bill_n[NMATERIALS], nbill;   /* (the materials, in the order they first come) */
static const Recipe *recipes[16]; static int nrec;
static double started;
static kimg screen, background, image;
static bool have_previous; static int previous[7];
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

static void new_project(void)
{
    project_no = k_shuffle_next(&order); builds++;                /* (the builds in a random order) */
    title = PROJECTS[project_no].title; terrain = PROJECTS[project_no].terrain;
    nplan = 0; nbill = 0;
    for (int i = 0; i < PROJECTS[project_no].n && nplan < 256; i++) {
        const uint8_t *b = BLOCKS[PROJECTS[project_no].first + i];
        plan[nplan] = (Block){ b[0], b[1], b[2], b[3] }; nplan++;
        int k = 0; while (k < nbill && bill_m[k] != b[3]) k++;
        if (k == nbill) { bill_m[nbill] = b[3]; bill_n[nbill++] = 0; }
        bill_n[k]++;
    }
    qsort(plan, (size_t)nplan, sizeof plan[0], by_build);
    nrec = 0;
    for (int i = 0; i < nrecipes; i++) if (bill_of(RECIPES[i].material)) recipes[nrec++] = &RECIPES[i];
    started = k_now();
    have_previous = false;
}

static void draw_recipe(kimg *d, const Recipe *r, int filled)
{
    k_text(d, 598, 34, "Crafting recipe", k_font(18, true), INK, "la");
    for (int slot = 0; slot < 9; slot++) {
        int x = 598 + slot % 3 * 40, y = 100 + slot / 3 * 40, ing = -1;
        rrect_outline(d, x, y, x + 35, y + 35, 5, PAPER, 0x475354);
        for (int i = 0; i < filled && i < r->nslots; i++) if (r->slot[i] == slot) ing = r->ingredient[i];
        if (ing >= 0) {
            bool thin = ing == COPPER_INGOT || ing == IRON_INGOT || ing == GOLD_INGOT || ing == BRICK;
            voxel_icon(d->px, x + 18, y + (thin ? 9 : 5), 13, ing);
        }
    }
    float xy[4] = { 721, 158, 733, 158 }; k_line(d, xy, 2, 2, GOLD);
    float tri[6] = { 733, 153, 741, 158, 733, 163 }; k_poly(d, tri, 3, GOLD);
    if (filled == r->nslots) voxel_icon(d->px, 763, 140, 18, r->material);
    char s[96]; snprintf(s, sizeof s, "%d \xC3\x97 %s", r->output, MATERIALS[r->material]);
    const kfont *of = k_font(15, true);
    if (k_textlength(of, s) > 175) of = k_font(13, true);
    k_text(d, 598, 238, s, of, INK, "la");
    int batches = (bill_of(r->material) + r->output - 1) / r->output;
    snprintf(s, sizeof s, "Batches needed: %d", batches); k_text(d, 598, 265, s, k_font(13, false), SOFT_INK, "la");
    k_text(d, 598, 305, "FOR THIS BUILD", k_font(11, true), GOLD, "la");
    int index = 0;
    while (index < nrec && recipes[index] != r) index++;
    snprintf(s, sizeof s, "Recipe %d of %d", index + 1, nrec);
    k_text(d, 598, 400, s, k_font(15, true), INK, "la");
    k_text(d, 598, 430, "Model preview", k_font(13, false), SOFT_INK, "la");
    int seen[9], amount[9], ns = 0;
    for (int i = 0; i < r->nslots; i++) {
        int k = 0; while (k < ns && seen[k] != r->ingredient[i]) k++;
        if (k == ns) { seen[ns] = r->ingredient[i]; amount[ns++] = 0; }
        amount[k]++;
    }
    for (int i = 0; i < ns; i++) {
        int y = 327 + i * 22;
        voxel_icon(d->px, 606, y, 8, seen[i]);
        snprintf(s, sizeof s, "%d \xC3\x97 %s", amount[i] * batches, MATERIALS[seen[i]]);
        k_text(d, 622, y, s, k_font(13, false), SOFT_INK, "la");
    }
}

static void paint_hold(void)
{
    static khold h;
    h.kept = false; h.shown = -1;                            /* (over the picture as it is now) */
    if (k_hold_bar(&screen, HOLD, hold_k, &h)) kfx_show(HOLD[0], HOLD[1], HOLD[2] - HOLD[0], HOLD[3] - HOLD[1]);
}

static void draw(const Recipe *r, int filled, int count, bool finished, int lift, const ktm *minute)
{
    kimg *d = &image;
    /* During a recipe only the right panel changes. */
    bool preview = r && have_previous && previous[0] >= 0 && previous[4] == minute->hour && previous[5] == minute->min;
    if (preview) {
        for (int y = 0; y < H; y++) {
            int off = y * W + 576;
            memcpy(d->px + off, background.px + off, (W - 576) * sizeof(uint32_t));
        }
    } else {
        k_paste(d, &background, 0, 0);
    }
    char s[64]; snprintf(s, sizeof s, "%d:%02d %s", minute->hour % 12 ? minute->hour % 12 : 12, minute->min, minute->hour >= 12 ? "PM" : "AM");
    if (!preview) k_text(d, 22, -6, s, k_font(54, true), INK, "la");
    if (!preview) k_text(d, 25, 61, title, k_font(16, true), INK, "la");
    snprintf(s, sizeof s, "BUILD   %03d", builds);
    k_text(d, 598, 15, s, k_font(11, true), GOLD, "la");
    if (r) draw_recipe(d, r, filled);
    else {
        k_text(d, 598, 34, finished ? "Build complete" : "Building", k_font(18, true), INK, "la");
        for (int i = 0; i < nbill; i++) {
            int y = 101 + i * 54, placed = 0;
            for (int j = 0; j < count; j++) if (plan[j].m == bill_m[i]) placed++;
            voxel_icon(d->px, 614, y + 3, 15, bill_m[i]);
            k_text(d, 640, y, MATERIALS[bill_m[i]], k_font(k_textlength(k_font(13, true), MATERIALS[bill_m[i]]) > 149 ? 12 : 13, true), INK, "la");
            snprintf(s, sizeof s, "%d / %d", placed, bill_n[i]); k_text(d, 640, y + 20, s, k_font(13, false), SOFT_INK, "la");
        }
        snprintf(s, sizeof s, "%d / %d blocks", count, nplan); k_text(d, 598, 400, s, k_font(15, true), INK, "la");
        k_rrect(d, 598, 434, 778, 442, 4, 0x3a4241);
        if (count) {
            int end = 598 + (int)fmax(4, rint(180.0 * count / nplan));
            k_rrect(d, 598, 434, end, 442, 4, GOLD);
        }
    }
    if (!preview) voxel_model(d->px, terrain, plan, nplan, r ? nplan : count, lift >= 0);
    k_paste(&screen, d, 0, 0);
    if (lift >= 0) voxel_place(screen.px, NULL, lift, NULL);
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
        count = finished ? nplan : 1 + (int)((elapsed - crafting) * 5);
        if (count > nplan) count = nplan;
    }
    ktm minute; k_local(k_wall(), &minute);
    double phase = (elapsed - crafting) * 5 - (count - 1);
    int lift = r || finished ? -1 : (int)fmax(0, round(13 - 23 * phase * phase));
    int key[7] = { r ? (int)(r - RECIPES) : -1, filled, count, finished, minute.hour, minute.min, lift };
    if (!have_previous || memcmp(key, previous, sizeof key - sizeof key[6])) {
        draw(r, filled, count, finished, lift, &minute);
    } else if (lift >= 0 && lift != previous[6]) {
        int box[4];
        voxel_place(screen.px, image.px, lift, box);
        kfx_show(box[0], box[1], box[2], box[3]);
    }
    memcpy(previous, key, sizeof key);
    have_previous = true;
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
    k_settings(&screen, show_page, opts, 1, ACCENT, 0x233933);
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
    if (voxel_bench(background.px, NULL, 0)) return 1;
    recipes_init();
    k_shuffle_init(&order, NPROJECTS, &R);
    new_project();
    step(0);
    k_hands_off(FPS, step, settings, draw_hold, &quit_);
    return 0;
}
