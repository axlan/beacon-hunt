idf_component_register(
    SRCS "main.c" "scan.c" "leds.c" "display.c" "beacons.c" "publish.c"
         "game/match.c" "game/heat.c" "game/draw.c"
    INCLUDE_DIRS "." "game"
    PRIV_REQUIRES bt esp_driver_gpio esp_driver_i2c esp_driver_rmt esp_lcd esp_timer)
