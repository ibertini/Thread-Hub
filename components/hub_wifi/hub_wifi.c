#include "hub_wifi.h"

#include <string.h>
#include <time.h>
#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif_sntp.h"
#include "esp_sntp.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/timers.h"
#include "hub_bsp.h"
#include "hub_config.h"
#include "mdns.h"

static const char *TAG = "hub_wifi";

static esp_netif_t *s_sta_netif = NULL;
static esp_netif_t *s_ap_netif = NULL;
static SemaphoreHandle_t s_lock = NULL;
static TimerHandle_t s_reconnect_timer = NULL;
static hub_wifi_status_t s_status;
static hub_wifi_event_cb_t s_conn_cb = NULL;
static int s_retry_count = 0;
static bool s_sntp_started = false;
static bool s_mdns_started = false;

static void apply_timezone(const char *tz)
{
    if (tz && tz[0]) {
        setenv("TZ", tz, 1);
        tzset();
    }
}

static void sntp_sync_cb(struct timeval *tv)
{
    (void)tv;
    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        s_status.sntp_synced = true;
        xSemaphoreGive(s_lock);
    }
    ESP_LOGI(TAG, "SNTP time synchronized");
    (void)hub_bsp_rtc_sync_from_system();
}

static void start_sntp_once(void)
{
    if (s_sntp_started) {
        return;
    }
    s_sntp_started = true;
    esp_sntp_config_t sntp_cfg = ESP_NETIF_SNTP_DEFAULT_CONFIG("pool.ntp.org");
    sntp_cfg.sync_cb = sntp_sync_cb;
    esp_netif_sntp_init(&sntp_cfg);
}

static void start_mdns_once(void)
{
    if (s_mdns_started) {
        return;
    }
    if (mdns_init() == ESP_OK) {
        s_mdns_started = true;
        mdns_hostname_set(CONFIG_HUB_MDNS_HOSTNAME);
        mdns_instance_name_set("ESP32-C6 Thread-Hub AMOLED");
        mdns_service_add("ThreadHub Web", "_http", "_tcp", 80, NULL, 0);
        ESP_LOGI(TAG, "mDNS started: http://%s.local", CONFIG_HUB_MDNS_HOSTNAME);
    } else {
        ESP_LOGW(TAG, "mDNS init failed");
    }
}

static void configure_softap(void)
{
    wifi_config_t ap_cfg = {0};
    strlcpy((char *)ap_cfg.ap.ssid, CONFIG_HUB_AP_SSID, sizeof(ap_cfg.ap.ssid));
    ap_cfg.ap.ssid_len = (uint8_t)strlen(CONFIG_HUB_AP_SSID);
    ap_cfg.ap.max_connection = 4;
    ap_cfg.ap.authmode = WIFI_AUTH_OPEN;
    ap_cfg.ap.channel = 6;
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));

    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        s_status.ap_active = true;
        strlcpy(s_status.ap_ssid, CONFIG_HUB_AP_SSID, sizeof(s_status.ap_ssid));
        strlcpy(s_status.ap_ip_str, "192.168.4.1", sizeof(s_status.ap_ip_str));
        xSemaphoreGive(s_lock);
    }
    ESP_LOGI(TAG, "Setup AP active: SSID='%s' IP=192.168.4.1", CONFIG_HUB_AP_SSID);
}

static void reconnect_timer_cb(TimerHandle_t timer)
{
    (void)timer;
    esp_wifi_connect();
}

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data)
{
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        hub_config_t cfg;
        hub_config_get(&cfg);
        if (cfg.wifi_ssid[0] != '\0') {
            esp_wifi_connect();
        }
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        bool was_connected = false;
        if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
            was_connected = s_status.connected;
            s_status.connected = false;
            s_status.rssi = 0;
            s_status.ip_str[0] = '\0';
            xSemaphoreGive(s_lock);
        }
        if (was_connected && s_conn_cb) {
            s_conn_cb(false);
        }

        s_retry_count++;
        ESP_LOGW(TAG, "Wi-Fi disconnected (retry #%d)", s_retry_count);
        if (s_retry_count == 5) {
            ESP_LOGW(TAG, "Enabling fallback setup AP after 5 failed retries");
            esp_wifi_set_mode(WIFI_MODE_APSTA);
            configure_softap();
        }
        if (s_reconnect_timer) {
            xTimerChangePeriod(s_reconnect_timer, pdMS_TO_TICKS(s_retry_count > 5 ? 10000 : 3000), 0);
            xTimerStart(s_reconnect_timer, 0);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = (ip_event_got_ip_t *)data;
        s_retry_count = 0;

        wifi_ap_record_t ap_info = {0};
        int8_t rssi = 0;
        if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
            rssi = ap_info.rssi;
        }

        if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
            s_status.connected = true;
            s_status.rssi = rssi;
            esp_ip4addr_ntoa(&ev->ip_info.ip, s_status.ip_str, sizeof(s_status.ip_str));
            xSemaphoreGive(s_lock);
        }

        ESP_LOGI(TAG, "Wi-Fi connected, IP: %s (RSSI %d dBm)", s_status.ip_str, rssi);

        // Request IPv6 link-local address on STA interface (required for Thread Border Routing)
        esp_netif_create_ip6_linklocal(s_sta_netif);

        start_sntp_once();
        start_mdns_once();

        if (s_conn_cb) {
            s_conn_cb(true);
        }
    }
}

esp_err_t hub_wifi_init(hub_wifi_event_cb_t on_connection_change)
{
    s_conn_cb = on_connection_change;
    memset(&s_status, 0, sizeof(s_status));

    if (!s_lock) {
        s_lock = xSemaphoreCreateMutex();
        if (!s_lock) {
            return ESP_ERR_NO_MEM;
        }
    }

    hub_config_t cfg;
    hub_config_get(&cfg);
    apply_timezone(cfg.timezone);

    ESP_ERROR_CHECK(esp_netif_init());
    esp_err_t loop_err = esp_event_loop_create_default();
    if (loop_err != ESP_OK && loop_err != ESP_ERR_INVALID_STATE) {
        return loop_err;
    }

    s_sta_netif = esp_netif_create_default_wifi_sta();
    s_ap_netif = esp_netif_create_default_wifi_ap();
    (void)s_ap_netif;

    wifi_init_config_t wifi_init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&wifi_init_cfg));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL));

    s_reconnect_timer = xTimerCreate("wifi_reconn", pdMS_TO_TICKS(3000), pdFALSE, NULL, reconnect_timer_cb);

    if (cfg.wifi_ssid[0] != '\0') {
        wifi_config_t sta_cfg = {0};
        strlcpy((char *)sta_cfg.sta.ssid, cfg.wifi_ssid, sizeof(sta_cfg.sta.ssid));
        strlcpy((char *)sta_cfg.sta.password, cfg.wifi_pass, sizeof(sta_cfg.sta.password));
        sta_cfg.sta.threshold.authmode =
            (cfg.wifi_pass[0] != '\0') ? WIFI_AUTH_WPA_WPA2_PSK : WIFI_AUTH_OPEN;
        sta_cfg.sta.pmf_cfg.capable = true;
        sta_cfg.sta.pmf_cfg.required = false;

        strlcpy(s_status.ssid, cfg.wifi_ssid, sizeof(s_status.ssid));

        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
        ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
        ESP_ERROR_CHECK(esp_wifi_start());
        // Required for Wi-Fi + IEEE 802.15.4 software coexistence on single-chip ESP32-C6
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_ps(WIFI_PS_MIN_MODEM));
        ESP_LOGI(TAG, "Connecting to Wi-Fi SSID '%s'...", cfg.wifi_ssid);
    } else {
        ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
        configure_softap();
        ESP_ERROR_CHECK(esp_wifi_start());
        start_mdns_once();
        ESP_LOGI(TAG, "No Wi-Fi configured -> started setup SoftAP '%s'", CONFIG_HUB_AP_SSID);
    }

    return ESP_OK;
}

esp_err_t hub_wifi_reconnect(void)
{
    static hub_config_t cfg;
    hub_config_get(&cfg);
    apply_timezone(cfg.timezone);

    if (cfg.wifi_ssid[0] == '\0') {
        return hub_wifi_start_setup_ap();
    }

    wifi_config_t sta_cfg = {0};
    strlcpy((char *)sta_cfg.sta.ssid, cfg.wifi_ssid, sizeof(sta_cfg.sta.ssid));
    strlcpy((char *)sta_cfg.sta.password, cfg.wifi_pass, sizeof(sta_cfg.sta.password));
    sta_cfg.sta.threshold.authmode =
        (cfg.wifi_pass[0] != '\0') ? WIFI_AUTH_WPA_WPA2_PSK : WIFI_AUTH_OPEN;
    sta_cfg.sta.pmf_cfg.capable = true;
    sta_cfg.sta.pmf_cfg.required = false;

    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        strlcpy(s_status.ssid, cfg.wifi_ssid, sizeof(s_status.ssid));
        s_status.connected = false;
        s_status.ap_active = false;
        s_status.ip_str[0] = '\0';
        xSemaphoreGive(s_lock);
    }

    s_retry_count = 0;
    (void)esp_wifi_stop();
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
    esp_err_t err = esp_wifi_start();
    if (err == ESP_OK) {
        ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_ps(WIFI_PS_MIN_MODEM));
    }
    ESP_LOGI(TAG, "Reconnecting Wi-Fi STA to '%s' (err=%s)", cfg.wifi_ssid, esp_err_to_name(err));
    return err;
}

esp_err_t hub_wifi_start_setup_ap(void)
{
    ESP_ERROR_CHECK_WITHOUT_ABORT(esp_wifi_set_mode(WIFI_MODE_APSTA));
    configure_softap();
    return ESP_OK;
}

void hub_wifi_get_status(hub_wifi_status_t *out)
{
    if (!out) {
        return;
    }
    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        if (s_status.connected) {
            wifi_ap_record_t ap_info = {0};
            if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
                s_status.rssi = ap_info.rssi;
            }
        }
        *out = s_status;
        xSemaphoreGive(s_lock);
    } else {
        *out = s_status;
    }
}

esp_netif_t *hub_wifi_get_sta_netif(void)
{
    return s_sta_netif;
}
