#include "draw.h"

void draw_icon(screen_t s, const char *const *icon, int x, int y, int scale)
{
    for (int py = 0; py < ICON_SIZE * scale; py++) {
        for (int px = 0; px < ICON_SIZE * scale; px++) {
            int sx = x + px, sy = y + py;
            if (sx < 0 || sx >= SCREEN_W || sy < 0 || sy >= SCREEN_H) continue;
            if (icon[py / scale][px / scale] == '#') s[sy / 8 * SCREEN_W + sx] |= 1 << sy % 8;
        }
    }
}
