idf_component_register(
    SRCS
        "hub_ui.c"
        "ui_page_home.c"
        "ui_page_devices.c"
        "ui_page_markets.c"
        "ui_page_weather.c"
        "ui_page_thread.c"
        "ui_page_settings.c"
    INCLUDE_DIRS "include"
    REQUIRES lvgl esp_timer hub_bsp hub_config hub_devices hub_services hub_thread_br hub_wifi
)
