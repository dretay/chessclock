/* Night sky's data (c/skydata.c, made by tools/make_sky_c.py from skydata.py and stories.py). */
#pragma once
#include <stdint.h>

/* stars, brightest first: ra*100, dec*100, mag*100, colour index (B-V)*100 each */
extern const int32_t SKY_STARS[];
extern const int SKY_NSTARS;
typedef struct { int i; const char *name; } SkyName;              /* a star's name, by its index */
extern const SkyName SKY_NAMES[];
extern const int SKY_NNAMES;
/* the star pictures' stick figures: each its polylines (SKY_POLYS[first..first+n]), each its points (ra, dec) */
typedef struct { int first, n; } SkyPoly;
typedef struct { const char *abbr; int first, n; } SkyFig;
extern const float SKY_LINE_PTS[][2];
extern const SkyPoly SKY_POLYS[];
extern const SkyFig SKY_FIGS[];
extern const int SKY_NFIGS;
typedef struct { const char *abbr, *name; float ra, dec; } SkyCon;   /* its name, where its label goes */
extern const SkyCon SKY_CONS[];
extern const int SKY_NCONS;
typedef struct { const char *abbr, *title, *story, *find; } SkyStory;
extern const SkyStory SKY_STORIES[];
extern const int SKY_NSTORIES;
extern const char *const SKY_PLANET_STORIES[5][2];                /* name, story */
extern const char *const SKY_MOON_STORY, *const SKY_SUN_UP;
