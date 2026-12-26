#include "hub_config.h"

#include <stdlib.h>
#include <string.h>
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "nvs.h"
#include "nvs_flash.h"

static const char *TAG = "hub_config";
static const char *NVS_NS = "hub_cfg";
static const char *NVS_KEY_BLOB = "cfg_v1";

static hub_config_t s_cfg;
static SemaphoreHandle_t s_lock;

static void load_defaults(hub_config_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));

    strlcpy(cfg->wifi_ssid, CONFIG_HUB_WIFI_SSID, sizeof(cfg->wifi_ssid));
    strlcpy(cfg->wifi_pass, CONFIG_HUB_WIFI_PASSWORD, sizeof(cfg->wifi_pass));
    strlcpy(cfg->timezone, CONFIG_HUB_TIMEZONE, sizeof(cfg->timezone));

    strlcpy(cfg->weather_city, CONFIG_HUB_WEATHER_CITY, sizeof(cfg->weather_city));
    strlcpy(cfg->weather_lat, CONFIG_HUB_WEATHER_LAT, sizeof(cfg->weather_lat));
    strlcpy(cfg->weather_lon, CONFIG_HUB_WEATHER_LON, sizeof(cfg->weather_lon));
    cfg->weather_interval_min = CONFIG_HUB_WEATHER_INTERVAL_MIN;

    static const hub_ticker_cfg_t k_default_tickers[HUB_MAX_TICKERS] = {
        {"FTSEMIB.MI", "FTSE MIB"},
        {"^GSPC",      "S&P 500"},
        {"^IXIC",      "NASDAQ"},
        {"^GDAXI",     "DAX 40"},
        {"^STOXX50E",  "EURO STOXX"},
        {"BTC-USD",    "Bitcoin"},
    };
    memcpy(cfg->tickers, k_default_tickers, sizeof(k_default_tickers));
    cfg->markets_interval_min = CONFIG_HUB_MARKETS_INTERVAL_MIN;

    strlcpy(cfg->ha_url, CONFIG_HUB_HA_URL, sizeof(cfg->ha_url));
    strlcpy(cfg->ha_token, CONFIG_HUB_HA_TOKEN, sizeof(cfg->ha_token));
    cfg->ha_enabled = (cfg->ha_url[0] != '\0' && cfg->ha_token[0] != '\0');

    strlcpy(cfg->mqtt_uri, CONFIG_HUB_MQTT_URI, sizeof(cfg->mqtt_uri));
    strlcpy(cfg->mqtt_user, CONFIG_HUB_MQTT_USER, sizeof(cfg->mqtt_user));
    strlcpy(cfg->mqtt_pass, CONFIG_HUB_MQTT_PASS, sizeof(cfg->mqtt_pass));
    strlcpy(cfg->mqtt_prefix, CONFIG_HUB_MQTT_PREFIX, sizeof(cfg->mqtt_prefix));
    cfg->mqtt_enabled = (cfg->mqtt_uri[0] != '\0');

    cfg->brightness = CONFIG_HUB_DEFAULT_BRIGHTNESS;
    cfg->dim_timeout_sec = CONFIG_HUB_DIM_TIMEOUT_SEC;

    cfg->thread_auto_start = CONFIG_HUB_THREAD_AUTO_START;
    strlcpy(cfg->thread_net_name, CONFIG_HUB_THREAD_NETWORK_NAME, sizeof(cfg->thread_net_name));
    cfg->thread_channel = CONFIG_HUB_THREAD_CHANNEL;
    cfg->thread_panid = CONFIG_HUB_THREAD_PANID;
}

esp_err_t hub_config_init(void)
{
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "Erasing NVS due to %s", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    if (err != ESP_OK) {
        return err;
    }

    if (!s_lock) {
        s_lock = xSemaphoreCreateMutex();
        if (!s_lock) {
            return ESP_ERR_NO_MEM;
        }
    }

    load_defaults(&s_cfg);

    nvs_handle_t nvs;
    if (nvs_open(NVS_NS, NVS_READONLY, &nvs) == ESP_OK) {
        size_t len = sizeof(s_cfg);
        hub_config_t *stored = malloc(sizeof(hub_config_t));
        if (stored && nvs_get_blob(nvs, NVS_KEY_BLOB, stored, &len) == ESP_OK && len == sizeof(s_cfg)) {
            s_cfg = *stored;
            // Ensure sensible bounds after loading
            if (s_cfg.brightness < 10 || s_cfg.brightness > 100) {
                s_cfg.brightness = 85;
            }
            if (s_cfg.weather_interval_min < 5) {
                s_cfg.weather_interval_min = 15;
            }
            if (s_cfg.markets_interval_min < 2) {
                s_cfg.markets_interval_min = 5;
            }
            if (s_cfg.thread_channel < 11 || s_cfg.thread_channel > 26) {
                s_cfg.thread_channel = 15;
            }
            ESP_LOGI(TAG, "Loaded saved configuration from NVS (city=%s, ssid=%s)",
                     s_cfg.weather_city, s_cfg.wifi_ssid[0] ? s_cfg.wifi_ssid : "<unset>");
        } else {
            ESP_LOGI(TAG, "Using default configuration");
        }
        free(stored);
        nvs_close(nvs);
    }

    return ESP_OK;
}

void hub_config_get(hub_config_t *out)
{
    if (!out) {
        return;
    }
    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(500)) == pdTRUE) {
        *out = s_cfg;
        xSemaphoreGive(s_lock);
    } else {
        *out = s_cfg;
    }
}

esp_err_t hub_config_save(const hub_config_t *cfg)
{
    if (!cfg) {
        return ESP_ERR_INVALID_ARG;
    }
    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(500)) == pdTRUE) {
        s_cfg = *cfg;
        xSemaphoreGive(s_lock);
    } else {
        s_cfg = *cfg;
    }

    nvs_handle_t nvs;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &nvs);
    if (err != ESP_OK) {
        return err;
    }
    err = nvs_set_blob(nvs, NVS_KEY_BLOB, cfg, sizeof(*cfg));
    if (err == ESP_OK) {
        err = nvs_commit(nvs);
    }
    nvs_close(nvs);
    ESP_LOGI(TAG, "Configuration saved to NVS (%s)", esp_err_to_name(err));
    return err;
}

esp_err_t hub_config_reset(void)
{
    nvs_handle_t nvs;
    if (nvs_open(NVS_NS, NVS_READWRITE, &nvs) == ESP_OK) {
        nvs_erase_all(nvs);
        nvs_commit(nvs);
        nvs_close(nvs);
    }
    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(500)) == pdTRUE) {
        load_defaults(&s_cfg);
        xSemaphoreGive(s_lock);
    }
    ESP_LOGW(TAG, "Configuration reset to defaults");
    return ESP_OK;
}
