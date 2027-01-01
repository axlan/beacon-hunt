// A scavenger hunt toy: the closer the selected beacon, the longer the bar of
// LEDs. The button selects the next beacon, whose icon is on the display.
#include <stdatomic.h>
#include <string.h>

#include "beacons.h"
#include "clock.h"
#include "display.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_pet.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "heat.h"
#include "leds.h"
#include "publish.h"
#include "scan.h"
#include "sdkconfig.h"

static const char *TAG = "hunt";
#define FRAME_MS 40

// Otherwise a long period would have to end first.
static void smooth_changed(const char *key) { publish_now(); }

static const pet_setting_t SETTINGS[] = {
    {.key = "rssi_far", .type = PET_INT, .help = "Signal in dBm at which the bar is empty", .def = "-95", .min = -120, .max = -1},
    {.key = "rssi_near", .type = PET_INT, .help = "Signal in dBm at which the bar is full", .def = "-45", .min = -120, .max = -1},
    {.key = "brightness", .type = PET_INT, .help = "Brightness of the LEDs", .def = "40", .min = 1, .max = 255},
    {.key = "smooth_ms", .type = PET_INT, .help = "Longer is steadier but slower", .def = "1000", .min = 0, .max = 10000, .on_change = smooth_changed},
    {.key = "lost_ms", .type = PET_INT, .help = "Silence after which a beacon counts as out of range", .def = "5000", .min = 500, .max = 60000},
};

// Between the commands and the game task.
static atomic_int s_target;               // index of the selected beacon
static atomic_int s_rssi, s_level;        // smoothed dBm and percent, -1: not heard
static atomic_int s_test_led = -1;
static atomic_uint s_test_until;
static pet_health_t s_health = -1;

static bool button_down(void) { return gpio_get_level(CONFIG_HUNT_BUTTON_GPIO) == 0; }

// The reply of the command "hunt", and what is published.
static void add_state(cJSON *out)
{
    int target = s_target, level = s_level;
    cJSON_AddNumberToObject(out, "target", target);
    cJSON_AddStringToObject(out, "label", BEACONS[target].label);
    cJSON_AddBoolToObject(out, "heard", level >= 0);
    if (level >= 0) {
        cJSON_AddNumberToObject(out, "rssi", s_rssi);
        cJSON_AddNumberToObject(out, "percent", level);
    }
    cJSON_AddNumberToObject(out, "beacons", BEACON_COUNT);
    cJSON_AddNumberToObject(out, "smooth_ms", pet_get_int("smooth_ms"));
}

static esp_err_t cmd_hunt(const cJSON *args, cJSON *result, void *ctx)
{
    const cJSON *target = cJSON_GetObjectItem(args, "target");
    if (target) {
        if (target->valueint < 0 || target->valueint >= BEACON_COUNT) return ESP_ERR_INVALID_ARG;
        s_target = target->valueint;
        s_level = -1;
    }
    add_state(result);
    return ESP_OK;
}
static const pet_arg_t HUNT_ARGS[] = {{"target", PET_INT, "Select this beacon, counting from 0", false}};

static esp_err_t cmd_nearby(const cJSON *args, cJSON *result, void *ctx)
{
    ble_scan_nearby(cJSON_AddArrayToObject(result, "beacons"));
    return ESP_OK;
}

static esp_err_t cmd_led(const cJSON *args, cJSON *result, void *ctx)
{
    int i = cJSON_GetObjectItem(args, "index")->valueint;
    if (i < 0 || i >= LED_COUNT) return ESP_ERR_INVALID_ARG;
    s_test_until = now_ms() + 3000;
    s_test_led = i;
    return ESP_OK;
}
static const pet_arg_t LED_ARGS[] = {{"index", PET_INT, "0 to 41", true}};

static const pet_command_t COMMANDS[] = {
    {.name = "hunt", .help = "Show or select what is being searched for", .args = HUNT_ARGS, .arg_count = 1, .handler = cmd_hunt},
    {.name = "nearby", .help = "List the Bluetooth devices heard in the last 10 seconds", .handler = cmd_nearby},
    {.name = "led", .help = "Light one LED for 3 seconds, to check the wiring", .args = LED_ARGS, .arg_count = 1, .handler = cmd_led},
};

static void select_beacon(int target)
{
    const beacon_t *b = &BEACONS[target];
    ESP_LOGI(TAG, "searching for %s", b->label);
    ble_scan_select(b);
    static screen_t screen;
    memset(screen, 0, sizeof(screen));
    draw_icon(screen, b->icon, (SCREEN_W - 4 * ICON_SIZE) / 2, 0, 4);
    display_show(screen);  // without a display, the bar still works
}

// True once for every press. Two equal looks in a row make it a press or a
// release, which hides that the contacts bounce.
static bool button_pressed(void)
{
    static bool last_confirmed, last_look;
    bool look = button_down(), pressed = false;
    if (look == last_look && look != last_confirmed) {
        last_confirmed = look;
        pressed = last_confirmed;
    }
    last_look = look;
    return pressed;
}

static void game_task(void *arg)
{
    heat_t heat = {0};
    int shown_target = -1;  // none yet, so that the first one is selected
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        if (button_pressed()) s_target = (s_target + 1) % BEACON_COUNT;
        int target = s_target;
        bool changed = target != shown_target;
        if (changed) {
            heat = (heat_t){0};
            select_beacon(target);
            shown_target = target;
        }

        uint32_t now = now_ms();
        int rssi, smooth = pet_get_int("smooth_ms");
        while (ble_scan_next(&rssi)) heat_sample(&heat, rssi, now, smooth);
        float level = heat_level(&heat, now, pet_get_int("lost_ms"), pet_get_int("rssi_far"), pet_get_int("rssi_near"));
        s_rssi = (int)heat.rssi;
        s_level = level < 0 ? -1 : (int)(level * 100);
        if (changed) publish_now();

        uint8_t leds[LED_COUNT] = {0};
        uint8_t brightness = pet_get_int("brightness");
        if (s_test_led >= 0 && (int32_t)(s_test_until - now) > 0) {
            leds[s_test_led] = brightness;
        } else {
            s_test_led = -1;
            bar_fill(leds, LED_COUNT, level, brightness, now);
        }
        leds_show(leds);
        pet_health_feed(s_health);
        // Counts from the previous wake-up, so that the pace stays even.
        xTaskDelayUntil(&wake, pdMS_TO_TICKS(FRAME_MS));
    }
}

static void app_start(void)
{
    ESP_ERROR_CHECK(leds_init());
    esp_err_t err = display_init();
    if (err != ESP_OK) ESP_LOGE(TAG, "playing without a display: %s", esp_err_to_name(err));
    ESP_ERROR_CHECK(ble_scan_start());
    xTaskCreatePinnedToCore(game_task, "game", 4096, NULL, 6, NULL, portNUM_PROCESSORS - 1);
    publish_start(add_state);
}

void app_main(void)
{
    s_health = pet_health_register("game");
    pet_health_set_timeout(s_health, 10000);
    gpio_config_t button = {
        .pin_bit_mask = 1ULL << CONFIG_HUNT_BUTTON_GPIO, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&button);

    for (size_t i = 0; i < sizeof(SETTINGS) / sizeof(SETTINGS[0]); i++) pet_register_setting(&SETTINGS[i]);
    for (size_t i = 0; i < sizeof(COMMANDS) / sizeof(COMMANDS[0]); i++) pet_register_command(&COMMANDS[i]);
    publish_init();
    ESP_ERROR_CHECK(pet_start(app_start));
}
