#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_netif.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool connected;
    bool ap_active;
    bool sntp_synced;
    int8_t rssi;
    char ssid[33];
    char ip_str[16];
    char ap_ssid[33];
    char ap_ip_str[16];
} hub_wifi_status_t;

typedef void (*hub_wifi_event_cb_t)(bool connected);

/**
 * @brief Initialize TCP/IP stack, default event loop, Wi-Fi STA/AP, mDNS, and SNTP.
 */
esp_err_t hub_wifi_init(hub_wifi_event_cb_t on_connection_change);

/**
 * @brief Apply updated Wi-Fi credentials from hub_config and reconnect.
 */
esp_err_t hub_wifi_reconnect(void);

/**
 * @brief Enable SoftAP setup portal (ThreadHub-Setup @ 192.168.4.1) alongside STA.
 */
esp_err_t hub_wifi_start_setup_ap(void);

/**
 * @brief Get thread-safe snapshot of Wi-Fi status.
 */
void hub_wifi_get_status(hub_wifi_status_t *out);

/**
 * @brief Return the default Wi-Fi STA netif handle (used by OpenThread Border Router).
 */
esp_netif_t *hub_wifi_get_sta_netif(void);

#ifdef __cplusplus
}
#endif
