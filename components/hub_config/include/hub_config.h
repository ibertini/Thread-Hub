#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HUB_MAX_TICKERS       6
#define HUB_STR_SHORT         32
#define HUB_STR_MED           64
#define HUB_STR_LONG          128
#define HUB_STR_TOKEN         224

typedef struct {
    char symbol[20];
    char label[20];
} hub_ticker_cfg_t;

typedef struct {
    // Wi-Fi
    char wifi_ssid[HUB_STR_SHORT + 1];
    char wifi_pass[HUB_STR_MED + 1];
    char timezone[HUB_STR_MED];

    // Weather (Open-Meteo)
    char weather_city[HUB_STR_SHORT];
    char weather_lat[16];
    char weather_lon[16];
    uint16_t weather_interval_min;

    // Markets (Yahoo Finance)
    hub_ticker_cfg_t tickers[HUB_MAX_TICKERS];
    uint16_t markets_interval_min;

    // Home Assistant bridge (optional)
    bool ha_enabled;
    char ha_url[HUB_STR_LONG];
    char ha_token[HUB_STR_TOKEN];

    // MQTT bridge (optional)
    bool mqtt_enabled;
    char mqtt_uri[HUB_STR_LONG];
    char mqtt_user[HUB_STR_SHORT];
    char mqtt_pass[HUB_STR_MED];
    char mqtt_prefix[HUB_STR_SHORT];

    // Display
    uint8_t brightness;
    uint16_t dim_timeout_sec;

    // Thread BR preferences
    bool thread_auto_start;
    char thread_net_name[20];
    uint8_t thread_channel;
    uint16_t thread_panid;
} hub_config_t;

/**
 * @brief Initialize NVS and load hub configuration (falling back to Kconfig defaults).
 */
esp_err_t hub_config_init(void);

/**
 * @brief Get a thread-safe snapshot of the current configuration.
 */
void hub_config_get(hub_config_t *out);

/**
 * @brief Update and persist the full configuration to NVS.
 */
esp_err_t hub_config_save(const hub_config_t *cfg);

/**
 * @brief Reset configuration to factory defaults and clear NVS entries.
 */
esp_err_t hub_config_reset(void);

#ifdef __cplusplus
}
#endif
