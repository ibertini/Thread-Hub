idf_component_register(
    SRCS "hub_web.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_http_server espressif__cjson hub_bsp hub_config hub_devices hub_services hub_thread_br hub_wifi
)
