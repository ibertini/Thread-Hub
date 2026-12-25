idf_component_register(
    SRCS "app_main.c"
    INCLUDE_DIRS "."
    REQUIRES
        vfs
        hub_config
        hub_bsp
        hub_wifi
        hub_thread_br
        hub_devices
        hub_services
        hub_web
        hub_ui
)
