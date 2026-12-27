#include "heat.h"

#include <math.h>
#include <string.h>

void heat_sample(heat_t *h, int rssi, uint32_t now_ms, uint32_t smooth_ms)
{
    if (!h->heard || !smooth_ms) {
        h->rssi = rssi;
    } else {
        float weight = 1 - expf(-(float)(now_ms - h->at) / smooth_ms);
        // Several samples can arrive at the same moment.
        if (weight < 0.02f) weight = 0.02f;
        h->rssi += weight * (rssi - h->rssi);
    }
    h->heard = true;
    h->at = now_ms;
}

float heat_level(heat_t *h, uint32_t now_ms, uint32_t lost_ms, int far, int near)
{
    if (h->heard && now_ms - h->at > lost_ms) h->heard = false;
    if (!h->heard) return -1;
    if (near <= far) near = far + 1;
    float level = (h->rssi - far) / (near - far);
    return level < 0 ? 0 : level > 1 ? 1 : level;
}

void bar_fill(uint8_t *leds, size_t n, float level, uint8_t brightness, uint32_t now_ms)
{
    memset(leds, 0, n);
    if (!n) return;
    if (level < 0) {
        leds[now_ms / 25 % n] = brightness / 4 + 1;
        return;
    }
    float lit = level * n;
    if (lit < 1) lit = 1;  // heard, but far away
    size_t full = (size_t)lit;
    if (full > n) full = n;
    memset(leds, brightness, full);
    // Squared, because the eye sees low brightness as brighter than it is.
    if (full < n) leds[full] = (uint8_t)(brightness * (lit - full) * (lit - full));
}
