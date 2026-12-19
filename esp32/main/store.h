/* Small files (kit_port.h's kp_load and kp_save), in NVS: each app's own, and the device's ("../NAME": shared by all). */
#pragma once
#include <stdbool.h>
void store_init(void);
int store_load(const char *name, void *buf, int max);       /* bytes read (a longer file: its first max), -1: none */
bool store_save(const char *name, const void *buf, int len); /* (empty: deleted) */
