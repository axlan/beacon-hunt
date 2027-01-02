#include "display.h"

#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_ssd1306.h"
#include "sdkconfig.h"

static const char *TAG = "display";
static esp_lcd_panel_handle_t s_panel;

esp_err_t display_init(void)
{
    i2c_master_bus_config_t bus_cfg = {
        .i2c_port = -1,
        .sda_io_num = CONFIG_HUNT_SDA_GPIO,
        .scl_io_num = CONFIG_HUNT_SCL_GPIO,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = true,
    };
    i2c_master_bus_handle_t bus;
    ESP_RETURN_ON_ERROR(i2c_new_master_bus(&bus_cfg, &bus), TAG, "I2C");
    ESP_RETURN_ON_ERROR(i2c_master_probe(bus, CONFIG_HUNT_DISPLAY_ADDRESS, 100), TAG, "nothing at address 0x%02x",
                        CONFIG_HUNT_DISPLAY_ADDRESS);

    esp_lcd_panel_io_i2c_config_t io_cfg = {
        .dev_addr = CONFIG_HUNT_DISPLAY_ADDRESS,
        .scl_speed_hz = 400 * 1000,
        .control_phase_bytes = 1,
        .dc_bit_offset = 6,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    esp_lcd_panel_io_handle_t io;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_i2c(bus, &io_cfg, &io), TAG, "I2C device");
    esp_lcd_panel_dev_config_t dev = {.reset_gpio_num = -1, .bits_per_pixel = 1};
    esp_lcd_panel_handle_t panel;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_ssd1306(io, &dev, &panel), TAG, "SSD1306");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel), TAG, "reset");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(panel), TAG, "init");
    // Turned by 180 degrees, as the display is mounted. Its yellow rows are then on top.
    ESP_RETURN_ON_ERROR(esp_lcd_panel_mirror(panel, true, true), TAG, "mirror");
    s_panel = panel;
    // The display powers up with random contents.
    ESP_RETURN_ON_ERROR(display_show((const screen_t){0}), TAG, "clear");
    return esp_lcd_panel_disp_on_off(panel, true);
}

esp_err_t display_show(const screen_t s)
{
    if (!s_panel) return ESP_ERR_INVALID_STATE;
    return esp_lcd_panel_draw_bitmap(s_panel, 0, 0, SCREEN_W, SCREEN_H, s);
}
