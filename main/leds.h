// 7 TM1926D chips in series, with one LED on each of their 12 outputs.
#pragma once

#include <stdint.h>

#include "esp_err.h"

#define LED_COUNT (7 * 12)

esp_err_t leds_init(void);

// Brightness of each LED, in the order OUTR1, OUTG1, OUTB1, OUTR2 ... OUTB4 of
// the first chip, then the next one.
esp_err_t leds_show(const uint8_t leds[LED_COUNT]);
