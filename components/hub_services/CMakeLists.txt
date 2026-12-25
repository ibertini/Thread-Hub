idf_component_register(
    SRCS "hub_services.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_http_client mbedtls espressif__cjson esp_timer hub_config hub_wifi
)
