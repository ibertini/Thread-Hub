#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool stack_started;
    bool br_initialized;
    bool thread_enabled;
    bool nat64_active;
    bool commissioner_active;
    char role[16];            // "Disabled", "Detached", "Child", "Router", "Leader"
    char network_name[20];
    uint8_t channel;
    uint16_t pan_id;
    uint16_t rloc16;
    uint8_t child_count;
    uint8_t neighbor_count;
    int8_t avg_rssi;
    char ext_addr_hex[20];    // 16 hex chars
    char ba_id_hex[36];       // 32 hex chars (Border Agent ID)
    char mesh_local_ip[48];
    char dataset_tlv_hex[512];
} hub_thread_status_t;

/**
 * @brief Start the native single-chip OpenThread stack on ESP32-C6 (with Wi-Fi/802.15.4 coex).
 *        Note: esp_vfs_eventfd_register() must be called before this.
 */
esp_err_t hub_thread_br_init(void);

/**
 * @brief Attach Wi-Fi STA netif as backbone and initialize Border Router services
 *        (IPv6 Border Routing, NAT64, mDNS/SRP proxy for Matter-over-Thread).
 *        Safe to call repeatedly on Wi-Fi reconnect.
 */
esp_err_t hub_thread_br_on_wifi_connected(void);

/**
 * @brief Enable or disable the Thread interface and mesh operation.
 */
esp_err_t hub_thread_br_set_enabled(bool enable);

/**
 * @brief Form a brand new Thread Operational Dataset using current hub_config settings.
 */
esp_err_t hub_thread_br_form_new_network(void);

/**
 * @brief Open Thread Commissioner pairing window (allows new Thread/Matter joiners for 180s).
 */
esp_err_t hub_thread_br_open_commissioning(const char *pskd, uint16_t timeout_sec);

/**
 * @brief Send a CoAP PUT request to a Thread mesh device IPv6 address (e.g. "/light", payload "1"/"0").
 */
esp_err_t hub_thread_br_coap_put(const char *ipv6_addr, const char *uri_path, const char *payload);

/**
 * @brief Read a thread-safe snapshot of current Thread Border Router status and active dataset.
 */
void hub_thread_br_get_status(hub_thread_status_t *out);

#ifdef __cplusplus
}
#endif
