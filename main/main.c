// A scavenger hunt toy: the closer the selected beacon, the longer the bar of
// LEDs. The button selects the next beacon, whose icon is on the display.
#include <stdatomic.h>
#include <string.h>

#include "beacons.h"
#include "display.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_pet.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "heat.h"
#include "leds.h"
#include "scan.h"
#include "sdkconfig.h"

static const char *TAG = "hunt";
#define FRAME_MS 40

static const pet_setting_t RSSI_FAR = {
    .key = "rssi_far", .type = PET_INT, .help = "Signal in dBm at which the bar is empty", .def = "-95", .min = -120, .max = -1,
};
static const pet_setting_t RSSI_NEAR = {
    .key = "rssi_near", .type = PET_INT, .help = "Signal in dBm at which the bar is full", .def = "-45", .min = -120, .max = -1,
};
static const pet_setting_t BRIGHTNESS = {
    .key = "brightness", .type = PET_INT, .help = "Brightness of the LEDs", .def = "40", .min = 1, .max = 255,
};
static const pet_setting_t SMOOTH_MS = {
    .key = "smooth_ms", .type = PET_INT, .help = "Longer is steadier but slower", .def = "1000", .min = 0, .max = 10000,
};
static const pet_setting_t LOST_MS = {
    .key = "lost_ms", .type = PET_INT, .help = "Silence after which a beacon counts as out of range", .def = "5000", .min = 500, .max = 60000,
};

// Between the commands and the game task.
static atomic_int s_target;               // index of the selected beacon
static atomic_int s_rssi, s_level;        // smoothed dBm and percent, -1: not heard
static atomic_int s_test_led = -1;
static atomic_uint s_test_until;

static uint32_t now_ms(void) { return (uint32_t)(esp_timer_get_time() / 1000); }
static bool button_down(void) { return gpio_get_level(CONFIG_HUNT_BUTTON_GPIO) == 0; }

static esp_err_t cmd_hunt(const cJSON *args, cJSON *result, void *ctx)
{
    const cJSON *target = cJSON_GetObjectItem(args, "target");
    if (target) {
        if (target->valueint < 0 || target->valueint >= BEACON_COUNT) return ESP_ERR_INVALID_ARG;
        s_target = target->valueint;
        s_level = -1;
    }
    cJSON_AddNumberToObject(result, "target", s_target);
    cJSON_AddStringToObject(result, "label", BEACONS[s_target].label);
    cJSON_AddBoolToObject(result, "heard", s_level >= 0);
    if (s_level >= 0) {
        cJSON_AddNumberToObject(result, "rssi", s_rssi);
        cJSON_AddNumberToObject(result, "percent", s_level);
    }
    return ESP_OK;
}
static const pet_arg_t HUNT_ARGS[] = {{"target", PET_INT, "Select this beacon, counting from 0", false}};
static const pet_command_t HUNT = {
    .name = "hunt", .help = "Show or select what is being searched for", .args = HUNT_ARGS, .arg_count = 1, .handler = cmd_hunt,
};

static esp_err_t cmd_nearby(const cJSON *args, cJSON *result, void *ctx)
{
    ble_scan_nearby(cJSON_AddArrayToObject(result, "beacons"));
    return ESP_OK;
}
static const pet_command_t NEARBY = {
    .name = "nearby", .help = "List the Bluetooth devices heard in the last 10 seconds", .handler = cmd_nearby,
};

static esp_err_t cmd_led(const cJSON *args, cJSON *result, void *ctx)
{
    int i = cJSON_GetObjectItem(args, "index")->valueint;
    if (i < 0 || i >= LED_COUNT) return ESP_ERR_INVALID_ARG;
    s_test_until = now_ms() + 3000;
    s_test_led = i;
    return ESP_OK;
}
static const pet_arg_t LED_ARGS[] = {{"index", PET_INT, "0 to 83", true}};
static const pet_command_t LED = {
    .name = "led", .help = "Light one LED for 3 seconds, to check the wiring", .args = LED_ARGS, .arg_count = 1, .handler = cmd_led,
};

static void select_beacon(int target, heat_t *heat)
{
    const beacon_t *b = &BEACONS[target];
    ESP_LOGI(TAG, "searching for %s", b->label);
    *heat = (heat_t){0};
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
    static bool down, last;
    bool look = button_down(), pressed = false;
    if (look == last && look != down) {
        down = look;
        pressed = down;
    }
    last = look;
    return pressed;
}

static void game_task(void *arg)
{
    pet_health_t health = (pet_health_t)(intptr_t)arg;
    heat_t heat = {0};
    int shown = -1;
    TickType_t wake = xTaskGetTickCount();
    for (;;) {
        if (button_pressed()) s_target = (s_target + 1) % BEACON_COUNT;
        int target = s_target;
        if (target != shown) select_beacon(shown = target, &heat);

        uint32_t now = now_ms();
        int rssi, smooth = pet_get_int("smooth_ms");
        while (ble_scan_next(&rssi)) heat_sample(&heat, rssi, now, smooth);
        float level = heat_level(&heat, now, pet_get_int("lost_ms"), pet_get_int("rssi_far"), pet_get_int("rssi_near"));
        s_rssi = (int)heat.rssi;
        s_level = level < 0 ? -1 : (int)(level * 100);

        uint8_t leds[LED_COUNT] = {0};
        uint8_t brightness = pet_get_int("brightness");
        if (s_test_led >= 0 && (int32_t)(s_test_until - now) > 0) {
            leds[s_test_led] = brightness;
        } else {
            s_test_led = -1;
            bar_fill(leds, LED_COUNT, level, brightness, now);
        }
        leds_show(leds);
        pet_health_feed(health);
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
    pet_health_t health = pet_health_register("game", 5000);
    xTaskCreatePinnedToCore(game_task, "game", 4096, (void *)(intptr_t)health, 6, NULL, portNUM_PROCESSORS - 1);
}

void app_main(void)
{
    gpio_config_t button = {
        .pin_bit_mask = 1ULL << CONFIG_HUNT_BUTTON_GPIO, .mode = GPIO_MODE_INPUT, .pull_up_en = GPIO_PULLUP_ENABLE,
    };
    gpio_config(&button);

    pet_register_setting(&RSSI_FAR);
    pet_register_setting(&RSSI_NEAR);
    pet_register_setting(&BRIGHTNESS);
    pet_register_setting(&SMOOTH_MS);
    pet_register_setting(&LOST_MS);
    pet_register_command(&HUNT);
    pet_register_command(&NEARBY);
    pet_register_command(&LED);
    pet_config_t cfg = PET_DEFAULTS("beacon-hunt", NULL);
    cfg.app_start = app_start;
    ESP_ERROR_CHECK(pet_start(&cfg));
}
