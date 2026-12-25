idf_component_register(
    SRCS "hub_bsp.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_board_manager esp_lvgl_adapter lvgl waveshare_boards pcf85063a esp_timer esp_driver_i2c
)
