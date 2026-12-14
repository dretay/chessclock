/* What apps/system/fx/vacfx.c needs on the STM32 (it includes this when built with VACFX_MCU): files come from the
 * scene packs (SDRAM and internal flash: src/countdown/pack.h), the engine draws into the firmware's frame and reports
 * what changed (vfx_mcu_span), and free() leaves the packs' own data alone (the engine uses pack images in place, and
 * frees what it loaded). See src/countdown/port.c. */
#pragma once
#include <stddef.h>
#include <stdint.h>
#include <time.h>

void *vfx_mcu_find(const char *name, size_t *len);   /* a pack entry by file name (any directory part ignored) */
void *vfx_mcu_out(void);                             /* the engine's frame, W x H RGB565 (VFX_PIX16) */
void vfx_mcu_span(int y, int x0, int x1);            /* row y changed from x0 to x1 inclusive (kp_present sends it) */
void vfx_mcu_free(void *p);
int vfx_mcu_access(const char *path);                /* 0 if a pack has that file, else -1 */

#define free(p) vfx_mcu_free(p)
#ifndef F_OK
#define F_OK 0
#endif
#define access(path, mode) vfx_mcu_access(path)

#ifndef CLOCK_MONOTONIC
#define CLOCK_MONOTONIC 1
#endif
int clock_gettime(clockid_t clock_id, struct timespec *tp);
