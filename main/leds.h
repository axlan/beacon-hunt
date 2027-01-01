// 4 TM1926D chips in series, with 12 outputs each. One LED on each output, except
// for the last 6 of the last chip, which have none.
#pragma once

#include <stdint.h>

#include "esp_err.h"

#define LED_OUTPUTS (4 * 12)
#define LED_COUNT 42

esp_err_t leds_init(void);

// Brightness of each LED, in the order OUTR1, OUTG1, OUTB1, OUTR2 ... OUTB4 of
// the first chip, then the next one.
esp_err_t leds_show(const uint8_t leds[LED_COUNT]);
