idf_component_register(
    SRCS "hub_devices.c"
    INCLUDE_DIRS "include"
    REQUIRES nvs_flash espressif__cjson esp_http_client mbedtls espressif__mqtt hub_config hub_wifi hub_thread_br
)
