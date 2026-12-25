#include <stdio.h>
#include "esp_log.h"
#include "esp_system.h"
#include "esp_vfs_eventfd.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "hub_bsp.h"
#include "hub_config.h"
#include "hub_devices.h"
#include "hub_services.h"
#include "hub_thread_br.h"
#include "hub_ui.h"
#include "hub_web.h"
#include "hub_wifi.h"

static const char *TAG = "thread_hub";

static void on_wifi_connection_change(bool connected)
{
    if (connected) {
        ESP_LOGI(TAG, "Wi-Fi online -> activating Thread Border Router, bridges & data feeds");
        (void)hub_thread_br_on_wifi_connected();
        hub_devices_on_network_ready();
        hub_services_request_all_refresh();
    } else {
        ESP_LOGW(TAG, "Wi-Fi offline -> Thread mesh continues locally");
    }
}

void app_main(void)
{
    ESP_LOGI(TAG, "=== ESP32-C6 Thread-Hub AMOLED 2.16 Booting ===");
    ESP_LOGI(TAG, "Initial free SRAM: %lu KB", (unsigned long)(esp_get_free_heap_size() / 1024));

    // Required by OpenThread native radio, netif, task queue, and border router
    esp_vfs_eventfd_config_t eventfd_cfg = {
        .max_fds = 6,
    };
    ESP_ERROR_CHECK(esp_vfs_eventfd_register(&eventfd_cfg));

    // 1. Load NVS configuration
    ESP_ERROR_CHECK(hub_config_init());
    hub_config_t cfg;
    hub_config_get(&cfg);

    // 2. Initialize hardware BSP (AXP2101 PMU, PCF85063A RTC, CO5300 480x480 AMOLED, CST9220 Touch)
    ESP_ERROR_CHECK(hub_bsp_init(cfg.brightness));
    hub_bsp_set_power_policy(cfg.brightness, cfg.dim_timeout_sec);
    (void)hub_bsp_rtc_load_to_system();

    // 3. Initialize Smart Hub device registry & Weather/Markets services
    ESP_ERROR_CHECK(hub_devices_init());
    ESP_ERROR_CHECK(hub_services_init());

    // 4. Bring up multi-screen LVGL 9 touch UI immediately for responsive boot experience
    ESP_ERROR_CHECK(hub_ui_init());

    // 5. Initialize Wi-Fi STA/AP + mDNS + SNTP
    ESP_ERROR_CHECK(hub_wifi_init(on_wifi_connection_change));

    // 6. Start Web Configuration Portal & Home Assistant OTBR REST API
    ESP_ERROR_CHECK(hub_web_start());

    // 7. Start native single-chip OpenThread / Matter Border Router stack
    esp_err_t ot_err = hub_thread_br_init();
    if (ot_err != ESP_OK) {
        ESP_LOGE(TAG, "OpenThread stack init failed: %s", esp_err_to_name(ot_err));
    }

    // If Wi-Fi already came up while OpenThread was starting, attach backbone now
    hub_wifi_status_t wifi;
    hub_wifi_get_status(&wifi);
    if (wifi.connected) {
        (void)hub_thread_br_on_wifi_connected();
        hub_devices_on_network_ready();
        hub_services_request_all_refresh();
    }

    ESP_LOGI(TAG, "=== Thread-Hub ready! Free SRAM: %lu KB ===",
             (unsigned long)(esp_get_free_heap_size() / 1024));
}
