// Draws icons for the SSD1306. Pure C, host-tested.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define SCREEN_W 128
#define SCREEN_H 64
#define ICON_SIZE 16  // icons are 16 strings of 16 characters, where '#' is lit

// In the display's own format: 8 rows of pixels to a byte, the lowest bit on top.
typedef uint8_t screen_t[SCREEN_W * SCREEN_H / 8];

// Draws an icon with every pixel as a square of `scale` pixels.
void draw_icon(screen_t s, const char *const *icon, int x, int y, int scale);
