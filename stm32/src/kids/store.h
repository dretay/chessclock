/* Small files in internal flash (src/kids/store.c): kit_port's kp_load and kp_save on the board */
#pragma once
#include <stdbool.h>
int store_load(const char *name, void *buf, int max);           /* bytes read, or -1: none */
bool store_save(const char *name, const void *buf, int len);     /* (names up to 16 characters) */
