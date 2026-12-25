#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "esp_err.h"
#include "hub_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define HUB_WEATHER_DAYS      4
#define HUB_SPARKLINE_POINTS  20

typedef struct {
    char date[12];       // "YYYY-MM-DD"
    char day_short[8];   // "Lun", "Mar", ...
    int weather_code;
    float temp_min;
    float temp_max;
    uint8_t precip_prob;
} hub_weather_day_t;

typedef struct {
    bool valid;
    bool fetching;
    char city[HUB_STR_SHORT];
    float temp_c;
    float feels_like_c;
    int humidity_pct;
    float wind_kmh;
    int weather_code;
    bool is_day;
    hub_weather_day_t daily[HUB_WEATHER_DAYS];
    time_t updated_at;
    char last_error[48];
} hub_weather_data_t;

typedef struct {
    bool valid;
    char symbol[20];
    char label[20];
    char currency[8];
    double price;
    double change_abs;
    double change_pct;
    float sparkline[HUB_SPARKLINE_POINTS];
    uint8_t sparkline_count;
} hub_market_item_t;

typedef struct {
    bool any_valid;
    bool fetching;
    hub_market_item_t items[HUB_MAX_TICKERS];
    uint8_t count;
    time_t updated_at;
    char last_error[48];
} hub_markets_data_t;

/**
 * @brief Start background Weather (Open-Meteo) and Markets (Yahoo Finance) service task.
 */
esp_err_t hub_services_init(void);

/**
 * @brief Request an immediate asynchronous refresh of weather data.
 */
void hub_services_request_weather_refresh(void);

/**
 * @brief Request an immediate asynchronous refresh of stock market data.
 */
void hub_services_request_markets_refresh(void);

/**
 * @brief Request immediate refresh of both weather and markets (e.g. on Wi-Fi connect or config change).
 */
void hub_services_request_all_refresh(void);

/**
 * @brief Get thread-safe snapshot of latest weather data.
 */
void hub_services_get_weather(hub_weather_data_t *out);

/**
 * @brief Get thread-safe snapshot of latest stock market data.
 */
void hub_services_get_markets(hub_markets_data_t *out);

/**
 * @brief Map WMO weather code to concise Italian condition label.
 */
const char *hub_weather_code_to_it(int wmo_code);

#ifdef __cplusplus
}
#endif
