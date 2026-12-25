idf_component_register(
    SRCS "hub_wifi.c"
    INCLUDE_DIRS "include"
    REQUIRES esp_wifi esp_netif esp_event lwip espressif__mdns hub_config hub_bsp
)
