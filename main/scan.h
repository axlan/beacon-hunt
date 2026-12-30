// Listens for Bluetooth beacons.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "cJSON.h"
#include "esp_err.h"
#include "match.h"

esp_err_t ble_scan_start(void);

// From now on, ble_scan_next() returns only this beacon's readings.
esp_err_t ble_scan_select(const beacon_t *b);

// The latest reading of the selected beacon in dBm. False if there is none since
// the last call.
bool ble_scan_next(int *rssi);

// Adds everything heard in the last 10 seconds.
void ble_scan_nearby(cJSON *array);
