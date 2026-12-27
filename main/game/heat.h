// Turns signal strength into a steady "how hot". Pure C, host-tested.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    bool heard;
    float rssi;   // smoothed, in dBm
    uint32_t at;  // time of the last sample
} heat_t;

// Single readings jump by 10 dB or more. This averages over about `smooth_ms`,
// however often the beacon sends.
void heat_sample(heat_t *h, int rssi, uint32_t now_ms, uint32_t smooth_ms);

// 0 at `far` dBm or below, 1 at `near` or above. Negative without a sample in
// the last `lost_ms`, after which the next sample starts afresh.
float heat_level(heat_t *h, uint32_t now_ms, uint32_t lost_ms, int far, int near);

// Lights `level` of the bar, with a dimmed last LED for the steps in between.
// A negative level shows one faint LED moving along the bar: still searching.
void bar_fill(uint8_t *leds, size_t n, float level, uint8_t brightness, uint32_t now_ms);
