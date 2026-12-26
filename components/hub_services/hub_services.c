#include "hub_services.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "hub_wifi.h"

static const char *TAG = "hub_services";

#define HTTP_BUF_SIZE         8192
#define EVT_REFRESH_WEATHER   (1U << 0)
#define EVT_REFRESH_MARKETS   (1U << 1)

static SemaphoreHandle_t s_lock = NULL;
static EventGroupHandle_t s_events = NULL;
static hub_weather_data_t s_weather;
static hub_markets_data_t s_markets;

const char *hub_weather_code_to_it(int code)
{
    switch (code) {
    case 0:  return "Sereno";
    case 1:  return "Preval. sereno";
    case 2:  return "Poco nuvoloso";
    case 3:  return "Nuvoloso";
    case 45:
    case 48: return "Nebbia";
    case 51:
    case 53:
    case 55: return "Pioviggine";
    case 56:
    case 57: return "Pioggia gelata";
    case 61: return "Pioggia debole";
    case 63: return "Pioggia";
    case 65: return "Pioggia forte";
    case 66:
    case 67: return "Pioggia gelata";
    case 71:
    case 73:
    case 75:
    case 77: return "Neve";
    case 80:
    case 81:
    case 82: return "Rovesci";
    case 85:
    case 86: return "Neve intensa";
    case 95: return "Temporale";
    case 96:
    case 99: return "Temp. grandine";
    default: return "Variabile";
    }
}

static void date_to_weekday_it(const char *ymd, char *out, size_t out_len)
{
    static const char *const k_days[] = {"Dom", "Lun", "Mar", "Mer", "Gio", "Ven", "Sab"};
    int y = 0, m = 0, d = 0;
    if (sscanf(ymd, "%d-%d-%d", &y, &m, &d) == 3 && y >= 1970 && m >= 1 && m <= 12 && d >= 1 && d <= 31) {
        struct tm t = {0};
        t.tm_year = y - 1900;
        t.tm_mon = m - 1;
        t.tm_mday = d;
        t.tm_hour = 12;
        if (mktime(&t) != (time_t)-1 && t.tm_wday >= 0 && t.tm_wday <= 6) {
            strlcpy(out, k_days[t.tm_wday], out_len);
            return;
        }
    }
    strlcpy(out, "---", out_len);
}

static void url_encode_symbol(const char *src, char *dst, size_t dst_len)
{
    size_t j = 0;
    for (size_t i = 0; src[i] != '\0' && j + 4 < dst_len; ++i) {
        unsigned char c = (unsigned char)src[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.' || c == '~') {
            dst[j++] = (char)c;
        } else {
            int n = snprintf(dst + j, dst_len - j, "%%%02X", c);
            if (n > 0) {
                j += (size_t)n;
            }
        }
    }
    dst[j] = '\0';
}

static esp_err_t https_get_json(const char *url, char *buf, size_t buf_size, int *out_status)
{
    if (out_status) {
        *out_status = 0;
    }

    esp_http_client_config_t cfg = {
        .url = url,
        .timeout_ms = 12000,
        .crt_bundle_attach = esp_crt_bundle_attach,
        .buffer_size = 2048,
        .buffer_size_tx = 1024,
        .user_agent = "Mozilla/5.0 (compatible; ThreadHub/1.0)",
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        return ESP_ERR_NO_MEM;
    }

    esp_err_t err = esp_http_client_open(client, 0);
    if (err != ESP_OK) {
        esp_http_client_cleanup(client);
        return err;
    }

    (void)esp_http_client_fetch_headers(client);
    int status = esp_http_client_get_status_code(client);
    if (out_status) {
        *out_status = status;
    }

    size_t total = 0;
    while (total + 1 < buf_size) {
        int r = esp_http_client_read(client, buf + total, (int)(buf_size - 1 - total));
        if (r < 0) {
            err = ESP_FAIL;
            break;
        }
        if (r == 0) {
            break;
        }
        total += (size_t)r;
    }
    buf[total] = '\0';

    esp_http_client_close(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        return err;
    }
    if (status != 200 || total == 0) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

static void geocode_city_if_needed(hub_config_t *cfg, char *buf, size_t buf_size)
{
    if ((cfg->weather_lat[0] != '\0' && cfg->weather_lon[0] != '\0') || cfg->weather_city[0] == '\0') {
        return;
    }
    char enc_city[64];
    url_encode_symbol(cfg->weather_city, enc_city, sizeof(enc_city));
    char url[192];
    snprintf(url, sizeof(url),
             "https://geocoding-api.open-meteo.com/v1/search?name=%s&count=1&language=it&format=json",
             enc_city);

    int status = 0;
    if (https_get_json(url, buf, buf_size, &status) != ESP_OK) {
        ESP_LOGW(TAG, "Geocoding failed for '%s' (HTTP %d)", cfg->weather_city, status);
        return;
    }
    cJSON *root = cJSON_Parse(buf);
    if (!root) {
        return;
    }
    cJSON *results = cJSON_GetObjectItem(root, "results");
    cJSON *r0 = cJSON_IsArray(results) ? cJSON_GetArrayItem(results, 0) : NULL;
    if (cJSON_IsObject(r0)) {
        cJSON *lat = cJSON_GetObjectItem(r0, "latitude");
        cJSON *lon = cJSON_GetObjectItem(r0, "longitude");
        cJSON *name = cJSON_GetObjectItem(r0, "name");
        if (cJSON_IsNumber(lat) && cJSON_IsNumber(lon)) {
            snprintf(cfg->weather_lat, sizeof(cfg->weather_lat), "%.4f", lat->valuedouble);
            snprintf(cfg->weather_lon, sizeof(cfg->weather_lon), "%.4f", lon->valuedouble);
            if (cJSON_IsString(name) && name->valuestring[0]) {
                strlcpy(cfg->weather_city, name->valuestring, sizeof(cfg->weather_city));
            }
            (void)hub_config_save(cfg);
            ESP_LOGI(TAG, "Geocoded '%s' -> lat=%s lon=%s",
                     cfg->weather_city, cfg->weather_lat, cfg->weather_lon);
        }
    }
    cJSON_Delete(root);
}

static hub_config_t s_svc_cfg;
static hub_weather_data_t s_svc_wx;

static void fetch_weather(char *buf, size_t buf_size)
{
    hub_config_get(&s_svc_cfg);
    geocode_city_if_needed(&s_svc_cfg, buf, buf_size);

    if (s_svc_cfg.weather_lat[0] == '\0' || s_svc_cfg.weather_lon[0] == '\0') {
        strlcpy(s_svc_cfg.weather_lat, CONFIG_HUB_WEATHER_LAT, sizeof(s_svc_cfg.weather_lat));
        strlcpy(s_svc_cfg.weather_lon, CONFIG_HUB_WEATHER_LON, sizeof(s_svc_cfg.weather_lon));
    }

    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
        s_weather.fetching = true;
        strlcpy(s_weather.city, s_svc_cfg.weather_city, sizeof(s_weather.city));
        xSemaphoreGive(s_lock);
    }

    char url[320];
    snprintf(url, sizeof(url),
             "https://api.open-meteo.com/v1/forecast?latitude=%s&longitude=%s"
             "&current=temperature_2m,relative_humidity_2m,apparent_temperature,weather_code,wind_speed_10m,is_day"
             "&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max"
             "&timezone=auto&forecast_days=%d",
             s_svc_cfg.weather_lat, s_svc_cfg.weather_lon, HUB_WEATHER_DAYS);

    int status = 0;
    esp_err_t err = https_get_json(url, buf, buf_size, &status);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Open-Meteo request failed (err=%s, http=%d)", esp_err_to_name(err), status);
        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
            s_weather.fetching = false;
            snprintf(s_weather.last_error, sizeof(s_weather.last_error), "HTTP %d", status);
            xSemaphoreGive(s_lock);
        }
        return;
    }

    cJSON *root = cJSON_Parse(buf);
    if (!root) {
        ESP_LOGW(TAG, "Failed to parse Open-Meteo JSON");
        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
            s_weather.fetching = false;
            strlcpy(s_weather.last_error, "JSON error", sizeof(s_weather.last_error));
            xSemaphoreGive(s_lock);
        }
        return;
    }

    memset(&s_svc_wx, 0, sizeof(s_svc_wx));
    strlcpy(s_svc_wx.city, s_svc_cfg.weather_city, sizeof(s_svc_wx.city));
    hub_weather_data_t *next = &s_svc_wx;

    cJSON *cur = cJSON_GetObjectItem(root, "current");
    if (cJSON_IsObject(cur)) {
        cJSON *v;
        if ((v = cJSON_GetObjectItem(cur, "temperature_2m")) && cJSON_IsNumber(v)) {
            next->temp_c = (float)v->valuedouble;
            next->valid = true;
        }
        if ((v = cJSON_GetObjectItem(cur, "apparent_temperature")) && cJSON_IsNumber(v)) {
            next->feels_like_c = (float)v->valuedouble;
        }
        if ((v = cJSON_GetObjectItem(cur, "relative_humidity_2m")) && cJSON_IsNumber(v)) {
            next->humidity_pct = v->valueint;
        }
        if ((v = cJSON_GetObjectItem(cur, "wind_speed_10m")) && cJSON_IsNumber(v)) {
            next->wind_kmh = (float)v->valuedouble;
        }
        if ((v = cJSON_GetObjectItem(cur, "weather_code")) && cJSON_IsNumber(v)) {
            next->weather_code = v->valueint;
        }
        if ((v = cJSON_GetObjectItem(cur, "is_day")) && cJSON_IsNumber(v)) {
            next->is_day = (v->valueint != 0);
        }
    }

    cJSON *daily = cJSON_GetObjectItem(root, "daily");
    if (cJSON_IsObject(daily)) {
        cJSON *times = cJSON_GetObjectItem(daily, "time");
        cJSON *codes = cJSON_GetObjectItem(daily, "weather_code");
        cJSON *tmax = cJSON_GetObjectItem(daily, "temperature_2m_max");
        cJSON *tmin = cJSON_GetObjectItem(daily, "temperature_2m_min");
        cJSON *pprob = cJSON_GetObjectItem(daily, "precipitation_probability_max");

        for (int i = 0; i < HUB_WEATHER_DAYS; ++i) {
            cJSON *ti = cJSON_IsArray(times) ? cJSON_GetArrayItem(times, i) : NULL;
            cJSON *ci = cJSON_IsArray(codes) ? cJSON_GetArrayItem(codes, i) : NULL;
            cJSON *hi = cJSON_IsArray(tmax) ? cJSON_GetArrayItem(tmax, i) : NULL;
            cJSON *lo = cJSON_IsArray(tmin) ? cJSON_GetArrayItem(tmin, i) : NULL;
            cJSON *pi = cJSON_IsArray(pprob) ? cJSON_GetArrayItem(pprob, i) : NULL;

            if (cJSON_IsString(ti)) {
                strlcpy(next->daily[i].date, ti->valuestring, sizeof(next->daily[i].date));
                if (i == 0) {
                    strlcpy(next->daily[i].day_short, "Oggi", sizeof(next->daily[i].day_short));
                } else {
                    date_to_weekday_it(ti->valuestring, next->daily[i].day_short,
                                       sizeof(next->daily[i].day_short));
                }
            }
            if (cJSON_IsNumber(ci)) next->daily[i].weather_code = ci->valueint;
            if (cJSON_IsNumber(hi)) next->daily[i].temp_max = (float)hi->valuedouble;
            if (cJSON_IsNumber(lo)) next->daily[i].temp_min = (float)lo->valuedouble;
            if (cJSON_IsNumber(pi)) next->daily[i].precip_prob = (uint8_t)pi->valueint;
        }
    }

    cJSON_Delete(root);

    if (next->valid) {
        time(&next->updated_at);
        ESP_LOGI(TAG, "Weather updated (%s): %.1f C, %s, RH %d%%",
                 next->city, next->temp_c, hub_weather_code_to_it(next->weather_code), next->humidity_pct);
    }

    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
        if (next->valid) {
            s_weather = *next;
        } else {
            s_weather.fetching = false;
            strlcpy(s_weather.last_error, "Dati incompleti", sizeof(s_weather.last_error));
        }
        xSemaphoreGive(s_lock);
    }
}

static bool fetch_single_ticker(const hub_ticker_cfg_t *tcfg, hub_market_item_t *out,
                                char *buf, size_t buf_size)
{
    memset(out, 0, sizeof(*out));
    strlcpy(out->symbol, tcfg->symbol, sizeof(out->symbol));
    strlcpy(out->label, tcfg->label[0] ? tcfg->label : tcfg->symbol, sizeof(out->label));

    char encoded[48];
    url_encode_symbol(tcfg->symbol, encoded, sizeof(encoded));

    char url[192];
    snprintf(url, sizeof(url),
             "https://query1.finance.yahoo.com/v8/finance/chart/%s?interval=1d&range=1mo",
             encoded);

    int status = 0;
    esp_err_t err = https_get_json(url, buf, buf_size, &status);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Yahoo Finance failed for %s (err=%s, http=%d)",
                 tcfg->symbol, esp_err_to_name(err), status);
        return false;
    }

    cJSON *root = cJSON_Parse(buf);
    if (!root) {
        ESP_LOGW(TAG, "JSON parse error for %s", tcfg->symbol);
        return false;
    }

    bool ok = false;
    cJSON *chart = cJSON_GetObjectItem(root, "chart");
    cJSON *results = cJSON_IsObject(chart) ? cJSON_GetObjectItem(chart, "result") : NULL;
    cJSON *res0 = cJSON_IsArray(results) ? cJSON_GetArrayItem(results, 0) : NULL;
    cJSON *meta = cJSON_IsObject(res0) ? cJSON_GetObjectItem(res0, "meta") : NULL;

    if (cJSON_IsObject(meta)) {
        cJSON *price = cJSON_GetObjectItem(meta, "regularMarketPrice");
        cJSON *chg_pct = cJSON_GetObjectItem(meta, "regularMarketChangePercent");
        cJSON *prev = cJSON_GetObjectItem(meta, "previousClose");
        if (!cJSON_IsNumber(prev)) {
            prev = cJSON_GetObjectItem(meta, "chartPreviousClose");
        }
        cJSON *curr = cJSON_GetObjectItem(meta, "currency");

        if (cJSON_IsNumber(price)) {
            out->price = price->valuedouble;
            if (cJSON_IsString(curr)) {
                strlcpy(out->currency, curr->valuestring, sizeof(out->currency));
            }
            if (cJSON_IsNumber(chg_pct)) {
                out->change_pct = chg_pct->valuedouble;
                if (cJSON_IsNumber(prev) && prev->valuedouble > 0.0) {
                    out->change_abs = out->price - prev->valuedouble;
                }
            } else if (cJSON_IsNumber(prev) && prev->valuedouble > 0.0) {
                out->change_abs = out->price - prev->valuedouble;
                out->change_pct = (out->change_abs / prev->valuedouble) * 100.0;
            }
            out->valid = true;
            ok = true;
        }
    }

    // Extract downsampled close prices for sparkline
    cJSON *ind = cJSON_IsObject(res0) ? cJSON_GetObjectItem(res0, "indicators") : NULL;
    cJSON *quote = cJSON_IsObject(ind) ? cJSON_GetObjectItem(ind, "quote") : NULL;
    cJSON *q0 = cJSON_IsArray(quote) ? cJSON_GetArrayItem(quote, 0) : NULL;
    cJSON *closes = cJSON_IsObject(q0) ? cJSON_GetObjectItem(q0, "close") : NULL;
    if (ok && cJSON_IsArray(closes)) {
        float tmp[40];
        int n = 0;
        int arr_sz = cJSON_GetArraySize(closes);
        for (int i = 0; i < arr_sz && n < 40; ++i) {
            cJSON *pt = cJSON_GetArrayItem(closes, i);
            if (cJSON_IsNumber(pt)) {
                tmp[n++] = (float)pt->valuedouble;
            }
        }
        if (n > 0) {
            int target = n < HUB_SPARKLINE_POINTS ? n : HUB_SPARKLINE_POINTS;
            for (int i = 0; i < target; ++i) {
                int idx = (target == 1) ? 0 : (i * (n - 1)) / (target - 1);
                out->sparkline[i] = tmp[idx];
            }
            out->sparkline_count = (uint8_t)target;
        }
    }

    cJSON_Delete(root);
    return ok;
}

static void fetch_markets(char *buf, size_t buf_size)
{
    static hub_market_item_t item;
    hub_config_get(&s_svc_cfg);

    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
        s_markets.fetching = true;
        xSemaphoreGive(s_lock);
    }

    int success_count = 0;
    for (int i = 0; i < HUB_MAX_TICKERS; ++i) {
        if (s_svc_cfg.tickers[i].symbol[0] == '\0') {
            continue;
        }
        bool ok = fetch_single_ticker(&s_svc_cfg.tickers[i], &item, buf, buf_size);
        if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
            if (ok) {
                s_markets.items[i] = item;
                s_markets.any_valid = true;
                success_count++;
            } else if (!s_markets.items[i].valid) {
                strlcpy(s_markets.items[i].symbol, s_svc_cfg.tickers[i].symbol, sizeof(s_markets.items[i].symbol));
                strlcpy(s_markets.items[i].label, s_svc_cfg.tickers[i].label, sizeof(s_markets.items[i].label));
            }
            if ((uint8_t)(i + 1) > s_markets.count) {
                s_markets.count = (uint8_t)(i + 1);
            }
            xSemaphoreGive(s_lock);
        }
        // Yield between TLS handshakes so Wi-Fi/Thread coexistence stays responsive
        vTaskDelay(pdMS_TO_TICKS(350));
    }

    if (xSemaphoreTake(s_lock, pdMS_TO_TICKS(200)) == pdTRUE) {
        s_markets.fetching = false;
        if (success_count > 0) {
            time(&s_markets.updated_at);
            s_markets.last_error[0] = '\0';
        } else {
            strlcpy(s_markets.last_error, "Rete non disponibile", sizeof(s_markets.last_error));
        }
        xSemaphoreGive(s_lock);
    }

    ESP_LOGI(TAG, "Markets updated (%d/%d tickers)", success_count, HUB_MAX_TICKERS);
}

static void services_task(void *arg)
{
    (void)arg;
    int64_t last_weather_us = -1;
    int64_t last_markets_us = -1;

    while (true) {
        EventBits_t bits = xEventGroupWaitBits(
            s_events, EVT_REFRESH_WEATHER | EVT_REFRESH_MARKETS,
            pdTRUE, pdFALSE, pdMS_TO_TICKS(5000));

        hub_wifi_status_t wifi;
        hub_wifi_get_status(&wifi);
        if (!wifi.connected) {
            continue;
        }

        hub_config_get(&s_svc_cfg);
        int64_t now_us = esp_timer_get_time();

        bool due_weather = (bits & EVT_REFRESH_WEATHER) != 0 ||
                           last_weather_us < 0 ||
                           (now_us - last_weather_us) >= ((int64_t)s_svc_cfg.weather_interval_min * 60LL * 1000000LL);
        bool due_markets = (bits & EVT_REFRESH_MARKETS) != 0 ||
                           last_markets_us < 0 ||
                           (now_us - last_markets_us) >= ((int64_t)s_svc_cfg.markets_interval_min * 60LL * 1000000LL);

        if (!due_weather && !due_markets) {
            continue;
        }

        // Brief settle delay on first fetch after Wi-Fi connect so Thread BR finishes cleanly
        if (last_weather_us < 0 && last_markets_us < 0) {
            vTaskDelay(pdMS_TO_TICKS(2500));
        }

        char *http_buf = malloc(HTTP_BUF_SIZE);
        if (!http_buf) {
            ESP_LOGE(TAG, "Out of heap for HTTPS buffer");
            vTaskDelay(pdMS_TO_TICKS(5000));
            continue;
        }

        if (due_weather) {
            fetch_weather(http_buf, HTTP_BUF_SIZE);
            last_weather_us = esp_timer_get_time();
        }
        if (due_markets) {
            fetch_markets(http_buf, HTTP_BUF_SIZE);
            last_markets_us = esp_timer_get_time();
        }

        free(http_buf);
    }
}

esp_err_t hub_services_init(void)
{
    memset(&s_weather, 0, sizeof(s_weather));
    memset(&s_markets, 0, sizeof(s_markets));

    hub_config_get(&s_svc_cfg);
    strlcpy(s_weather.city, s_svc_cfg.weather_city, sizeof(s_weather.city));
    s_markets.count = HUB_MAX_TICKERS;
    for (int i = 0; i < HUB_MAX_TICKERS; ++i) {
        strlcpy(s_markets.items[i].symbol, s_svc_cfg.tickers[i].symbol, sizeof(s_markets.items[i].symbol));
        strlcpy(s_markets.items[i].label, s_svc_cfg.tickers[i].label, sizeof(s_markets.items[i].label));
    }

    s_lock = xSemaphoreCreateMutex();
    s_events = xEventGroupCreate();
    if (!s_lock || !s_events) {
        return ESP_ERR_NO_MEM;
    }

    BaseType_t ok = xTaskCreate(services_task, "hub_services", 9216, NULL, 3, NULL);
    return ok == pdPASS ? ESP_OK : ESP_ERR_NO_MEM;
}

void hub_services_request_weather_refresh(void)
{
    if (s_events) {
        xEventGroupSetBits(s_events, EVT_REFRESH_WEATHER);
    }
}

void hub_services_request_markets_refresh(void)
{
    if (s_events) {
        xEventGroupSetBits(s_events, EVT_REFRESH_MARKETS);
    }
}

void hub_services_request_all_refresh(void)
{
    hub_config_t *cfg = malloc(sizeof(hub_config_t));
    if (cfg) {
        hub_config_get(cfg);
        if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
            if (cfg->weather_city[0] != '\0') {
                strlcpy(s_weather.city, cfg->weather_city, sizeof(s_weather.city));
            }
            for (int i = 0; i < HUB_MAX_TICKERS; ++i) {
                if (cfg->tickers[i].symbol[0] != '\0') {
                    strlcpy(s_markets.items[i].symbol, cfg->tickers[i].symbol, sizeof(s_markets.items[i].symbol));
                    strlcpy(s_markets.items[i].label,
                            cfg->tickers[i].label[0] ? cfg->tickers[i].label : cfg->tickers[i].symbol,
                            sizeof(s_markets.items[i].label));
                }
            }
            xSemaphoreGive(s_lock);
        }
        free(cfg);
    }
    if (s_events) {
        xEventGroupSetBits(s_events, EVT_REFRESH_WEATHER | EVT_REFRESH_MARKETS);
    }
}

void hub_services_get_weather(hub_weather_data_t *out)
{
    if (!out) {
        return;
    }
    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        *out = s_weather;
        xSemaphoreGive(s_lock);
    } else {
        *out = s_weather;
    }
}

void hub_services_get_markets(hub_markets_data_t *out)
{
    if (!out) {
        return;
    }
    if (s_lock && xSemaphoreTake(s_lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        *out = s_markets;
        xSemaphoreGive(s_lock);
    } else {
        *out = s_markets;
    }
}
