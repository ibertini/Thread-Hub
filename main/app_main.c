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

static void wifi_online_init_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(500));
    ESP_LOGI(TAG, "Wi-Fi online -> activating Thread Border Router, bridges & data feeds");
    esp_err_t err = hub_thread_br_on_wifi_connected();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Thread BR start returned %s", esp_err_to_name(err));
    }
    hub_devices_on_network_ready();
    hub_services_request_all_refresh();
    vTaskDelete(NULL);
}

static void on_wifi_connection_change(bool connected)
{
    if (connected) {
        xTaskCreate(wifi_online_init_task, "wifi_on", 5120, NULL, 4, NULL);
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
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_vfs_eventfd_register(&eventfd_cfg));

    // 1. Load NVS configuration
    ESP_ERROR_CHECK(hub_config_init());
    hub_config_t cfg;
    hub_config_get(&cfg);

    // 2. Initialize Wi-Fi STA/AP + mDNS + SNTP first (so AP/STA state & locks are ready for UI)
    esp_err_t wifi_err = hub_wifi_init(on_wifi_connection_change);
    if (wifi_err != ESP_OK) {
        ESP_LOGE(TAG, "hub_wifi_init failed: %s", esp_err_to_name(wifi_err));
    }
    ESP_LOGI(TAG, "After Wi-Fi init, free SRAM: %lu KB", (unsigned long)(esp_get_free_heap_size() / 1024));

    // 3. Start Web Configuration Portal & Home Assistant OTBR REST API
    esp_err_t web_err = hub_web_start();
    if (web_err != ESP_OK) {
        ESP_LOGE(TAG, "hub_web_start failed: %s", esp_err_to_name(web_err));
    }

    // 4. Initialize Smart Hub device registry & Weather/Markets services
    ESP_ERROR_CHECK_WITHOUT_ABORT(hub_devices_init());
    ESP_ERROR_CHECK_WITHOUT_ABORT(hub_services_init());

    // 5. Initialize hardware BSP (AXP2101 PMU, PCF85063A RTC, CO5300 480x480 AMOLED, CST9220 Touch)
    esp_err_t bsp_err = hub_bsp_init(cfg.brightness);
    if (bsp_err == ESP_OK) {
        hub_bsp_set_power_policy(cfg.brightness, cfg.dim_timeout_sec);
        (void)hub_bsp_rtc_load_to_system();

        // 6. Bring up multi-screen LVGL 9 touch UI
        esp_err_t ui_err = hub_ui_init();
        if (ui_err != ESP_OK) {
            ESP_LOGE(TAG, "hub_ui_init failed: %s", esp_err_to_name(ui_err));
        }
    } else {
        ESP_LOGE(TAG, "hub_bsp_init failed: %s (Web Portal still active)", esp_err_to_name(bsp_err));
    }
    ESP_LOGI(TAG, "After BSP + UI init, free SRAM: %lu KB", (unsigned long)(esp_get_free_heap_size() / 1024));

    // 7. Start native Thread/Matter Border Router ONLY when Wi-Fi STA is connected
    //    (Avoids SoftAP + 802.15.4 coexistence conflict during initial ThreadHub-Setup provisioning)
    hub_wifi_status_t wifi;
    hub_wifi_get_status(&wifi);
    if (wifi.connected) {
        esp_err_t ot_err = hub_thread_br_on_wifi_connected();
        if (ot_err != ESP_OK) {
            ESP_LOGW(TAG, "OpenThread BR start deferred: %s", esp_err_to_name(ot_err));
        }
        hub_devices_on_network_ready();
        hub_services_request_all_refresh();
    } else {
        ESP_LOGI(TAG, "Setup AP / waiting for Wi-Fi -> OpenThread BR will auto-start on STA connect");
    }

    ESP_LOGI(TAG, "=== Thread-Hub ready! Free SRAM: %lu KB ===",
             (unsigned long)(esp_get_free_heap_size() / 1024));
}
