#include "leds.h"

#include <string.h>

#include "driver/rmt_encoder.h"
#include "driver/rmt_tx.h"
#include "esp_check.h"
#include "sdkconfig.h"

static const char *TAG = "leds";
static rmt_channel_handle_t s_tx;
static rmt_encoder_handle_t s_encoder;

esp_err_t leds_init(void)
{
    rmt_tx_channel_config_t tx = {
        .gpio_num = CONFIG_HUNT_LED_GPIO,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 20 * 1000 * 1000,  // 50 ns
        // Room for all 384 bits of a frame, so that delays caused by the radio
        // cannot interrupt it.
        .mem_block_symbols = 384,
        .trans_queue_depth = 1,
    };
    ESP_RETURN_ON_ERROR(rmt_new_tx_channel(&tx, &s_tx), TAG, "RMT");
    // From the datasheet: 1200 ns per bit, high for 350 ns (0) or 750 ns (1).
    rmt_bytes_encoder_config_t bits = {
        .bit0 = {.level0 = 1, .duration0 = 7, .level1 = 0, .duration1 = 17},
        .bit1 = {.level0 = 1, .duration0 = 15, .level1 = 0, .duration1 = 9},
        .flags.msb_first = 1,
    };
    ESP_RETURN_ON_ERROR(rmt_new_bytes_encoder(&bits, &s_encoder), TAG, "encoder");
    return rmt_enable(s_tx);
}

// The chips take over the new values once the line has been low for 500 us. The
// time until the next frame provides that.
esp_err_t leds_show(const uint8_t leds[LED_COUNT])
{
    // In use until it has been sent. Outputs without an LED stay 0.
    static uint8_t frame[LED_OUTPUTS];
    ESP_RETURN_ON_ERROR(rmt_tx_wait_all_done(s_tx, 20), TAG, "still sending");
    memcpy(frame, leds, LED_COUNT);
    rmt_transmit_config_t once = {.loop_count = 0};
    return rmt_transmit(s_tx, s_encoder, frame, sizeof(frame), &once);
}
