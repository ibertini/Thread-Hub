idf_component_register(
    SRCS "hub_thread_br.c"
    INCLUDE_DIRS "include"
    REQUIRES openthread esp_coex esp_netif esp_event nvs_flash hub_config hub_wifi
)
