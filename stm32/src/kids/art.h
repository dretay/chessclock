#pragma once
#include <stdint.h>

// Decode a built-in baseline JPEG into an XRGB8888 work surface.
int kids_decode(uint32_t *dest, int stride, int w, int h, const uint8_t *src, int size);
