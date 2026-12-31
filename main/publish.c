#include "publish.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "beacons.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_pet.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "publish";
#define SHORTEST_MS 200

static TaskHandle_t s_task;

#define SENSOR "\"stat_t\":\"{base}/hunt\",\"avty_t\":\"{base}/status\""

static void add_entity(const char *id, const char *json)
{
    esp_err_t err = pet_ha_add_entity(id, json);
    if (err != ESP_OK && err != ESP_ERR_NOT_SUPPORTED) ESP_LOGE(TAG, "entity %s: %s", id, esp_err_to_name(err));
}

// The options are the labels, so they are only known here.
static char *select_json(void)
{
    cJSON *o = cJSON_CreateObject();
    cJSON_AddStringToObject(o, "p", "select");
    cJSON_AddStringToObject(o, "name", "Beacon");
    cJSON_AddStringToObject(o, "ic", "mdi:map-search");
    cJSON_AddStringToObject(o, "stat_t", "{base}/hunt");
    cJSON_AddStringToObject(o, "val_tpl", "{{ value_json.label }}");
    cJSON_AddStringToObject(o, "avty_t", "{base}/status");
    cJSON_AddStringToObject(o, "cmd_t", "{base}/cmd/hunt");
    cJSON *options = cJSON_AddArrayToObject(o, "ops");
    for (int i = 0; i < BEACON_COUNT; i++) cJSON_AddItemToArray(options, cJSON_CreateString(BEACONS[i].label));
    char *list = cJSON_PrintUnformatted(options), *command = NULL;
    if (list && asprintf(&command, "{\"target\": {{ %s.index(value) }} }", list) >= 0) {
        cJSON_AddStringToObject(o, "cmd_tpl", command);
        free(command);
    }
    free(list);
    char *json = cJSON_PrintUnformatted(o);
    cJSON_Delete(o);
    return json;
}

void publish_init(void)
{
    // "None" makes the value unknown.
    add_entity("beacon_rssi", "{\"p\":\"sensor\",\"name\":\"Beacon signal\",\"dev_cla\":\"signal_strength\","
                              "\"unit_of_meas\":\"dBm\",\"stat_cla\":\"measurement\"," SENSOR ","
                              "\"val_tpl\":\"{{ value_json.rssi if value_json.heard else None }}\"}");
    add_entity("closeness", "{\"p\":\"sensor\",\"name\":\"Closeness\",\"ic\":\"mdi:thermometer\","
                            "\"unit_of_meas\":\"%\",\"stat_cla\":\"measurement\"," SENSOR ","
                            "\"val_tpl\":\"{{ value_json.percent if value_json.heard else 0 }}\"}");
    add_entity("heard", "{\"p\":\"binary_sensor\",\"name\":\"Beacon heard\",\"ic\":\"mdi:bluetooth\"," SENSOR ","
                        "\"val_tpl\":\"{{ 'ON' if value_json.heard else 'OFF' }}\"}");
    // Kept forever, as it is not copied.
    char *json = select_json();
    if (json) add_entity("beacon", json);
}

// A task of its own, because sending can wait for the network, and the LEDs must not.
static void publish_task(void *arg)
{
    publish_fn_t state = (publish_fn_t)arg;
    char topic[64];
    pet_topic(topic, sizeof(topic), "hunt");
    for (;;) {
        if (pet_mqtt_connected()) {
            cJSON *o = cJSON_CreateObject();
            state(o);
            char *json = cJSON_PrintUnformatted(o);
            cJSON_Delete(o);
            // Not retained, so that nobody takes an old reading for a new one.
            if (json) pet_mqtt_publish(topic, json, strlen(json), 0, false);
            free(json);
        }
        int ms = pet_get_int("smooth_ms");
        ulTaskNotifyTake(pdTRUE, pdMS_TO_TICKS(ms < SHORTEST_MS ? SHORTEST_MS : ms));
    }
}

void publish_start(publish_fn_t state)
{
    // The stack is for TLS, if the broker uses it.
    if (xTaskCreate(publish_task, "publish", 6144, (void *)state, 3, &s_task) != pdPASS) ESP_LOGE(TAG, "no memory");
}

void publish_now(void)
{
    if (s_task) xTaskNotifyGive(s_task);
}
