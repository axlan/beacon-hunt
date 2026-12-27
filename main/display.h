#pragma once

#include "draw.h"
#include "esp_err.h"

esp_err_t display_init(void);
esp_err_t display_show(const screen_t s);
