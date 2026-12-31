// Tells the MQTT broker what the toy hears, for Home Assistant and python/.
#pragma once

#include "cJSON.h"

typedef void (*publish_fn_t)(cJSON *out);

// Before pet_start(). Adds the entities of Home Assistant.
void publish_init(void);
// In app_start. From then on, sends what `state` adds to pet/<id>/hunt every
// smooth_ms, but at most every 200 ms.
void publish_start(publish_fn_t state);
// Sends it now. Does nothing before publish_start().
void publish_now(void);
