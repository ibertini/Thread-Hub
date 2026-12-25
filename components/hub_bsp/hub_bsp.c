#include "hub_bsp.h"

#include <string.h>
#include <sys/time.h>
#include "driver/i2c_master.h"
#include "dev_display_lcd.h"
#include "dev_lcd_touch.h"
#include "esp_board_device.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_lv_adapter.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "pcf85063a.h"
#include "waveshare_amoled.h"

static const char *TAG = "hub_bsp";

static esp_lcd_panel_io_handle_t s_panel_io = NULL;
static lv_display_t *s_display = NULL;
static i2c_master_dev_handle_t s_pmu = NULL;
static pcf85063a_dev_t *s_rtc = NULL;

static uint8_t s_active_brightness = 85;
static uint8_t s_current_brightness = 85;
static uint16_t s_dim_timeout_sec = 120;
static bool s_is_dimmed = false;
static int64_t s_last_activity_us = 0;

/* CO5300/SH8601 AMOLED updates require even start/end pixel-pair alignment. */
static void amoled_align_area_cb(lv_event_t *event)
{
    lv_area_t *area = lv_event_get_param(event);
    if (!area) {
        return;
    }
    area->x1 &= ~1;
    area->y1 &= ~1;
    area->x2 |= 1;
    area->y2 |= 1;
}

static void touch_activity_cb(lv_event_t *event)
{
    (void)event;
    hub_bsp_notify_activity();
}

static void power_policy_task(void *arg)
{
    (void)arg;
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        if (s_dim_timeout_sec == 0 || !s_panel_io) {
            continue;
        }
        int64_t idle_sec = (esp_timer_get_time() - s_last_activity_us) / 1000000LL;
        if (!s_is_dimmed && idle_sec >= s_dim_timeout_sec) {
            s_is_dimmed = true;
            uint8_t dim_level = s_active_brightness > 25 ? 18 : 8;
            if (hub_bsp_lvgl_lock(200)) {
                (void)hub_bsp_set_brightness(dim_level);
                hub_bsp_lvgl_unlock();
            }
        }
    }
}

esp_err_t hub_bsp_set_brightness(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }
    if (!s_panel_io) {
        return ESP_ERR_INVALID_STATE;
    }
    esp_err_t err = waveshare_amoled_set_brightness(s_panel_io, percent);
    if (err == ESP_OK) {
        s_current_brightness = percent;
    }
    return err;
}

uint8_t hub_bsp_get_brightness(void)
{
    return s_active_brightness;
}

void hub_bsp_notify_activity(void)
{
    s_last_activity_us = esp_timer_get_time();
    if (s_is_dimmed && s_panel_io) {
        s_is_dimmed = false;
        (void)hub_bsp_set_brightness(s_active_brightness);
    }
}

void hub_bsp_set_power_policy(uint8_t active_brightness, uint16_t dim_timeout_sec)
{
    if (active_brightness < 10) {
        active_brightness = 10;
    }
    if (active_brightness > 100) {
        active_brightness = 100;
    }
    s_active_brightness = active_brightness;
    s_dim_timeout_sec = dim_timeout_sec;
    s_is_dimmed = false;
    s_last_activity_us = esp_timer_get_time();
    if (s_panel_io) {
        (void)hub_bsp_set_brightness(s_active_brightness);
    }
}

bool hub_bsp_lvgl_lock(int timeout_ms)
{
    return esp_lv_adapter_lock(timeout_ms) == ESP_OK;
}

void hub_bsp_lvgl_unlock(void)
{
    esp_lv_adapter_unlock();
}

lv_display_t *hub_bsp_get_display(void)
{
    return s_display;
}

esp_err_t hub_bsp_get_power_info(hub_power_info_t *out)
{
    if (!out) {
        return ESP_ERR_INVALID_ARG;
    }
    memset(out, 0, sizeof(*out));
    strlcpy(out->charger_state, "n/a", sizeof(out->charger_state));

    if (!s_pmu) {
        return ESP_ERR_INVALID_STATE;
    }

    static const char *const k_states[] = {
        "tri-state", "pre-charge", "fast-chg", "cv-chg",
        "full", "idle", "unknown", "unknown"
    };

    const uint8_t regs[] = {0x00, 0x01, 0x34, 0x35, 0xA4};
    uint8_t vals[sizeof(regs)] = {0};
    for (size_t i = 0; i < sizeof(regs); ++i) {
        esp_err_t err = i2c_master_transmit_receive(s_pmu, &regs[i], 1, &vals[i], 1, 100);
        if (err != ESP_OK) {
            return err;
        }
    }

    out->pmu_ready = true;
    out->vbus_present = (vals[0] & (1U << 5)) != 0;
    out->battery_present = (vals[0] & (1U << 3)) != 0;
    out->charging = ((vals[1] >> 5) & 0x03) == 0x01;
    strlcpy(out->charger_state, k_states[vals[1] & 0x07], sizeof(out->charger_state));
    out->battery_mv = (uint16_t)(((vals[2] & 0x1F) << 8) | vals[3]);

    if (out->battery_present && out->battery_mv > 2500) {
        if (vals[4] <= 100 && vals[4] > 0) {
            out->battery_pct = vals[4];
        } else if (out->battery_mv >= 4150) {
            out->battery_pct = 100;
        } else if (out->battery_mv <= 3300) {
            out->battery_pct = 0;
        } else {
            out->battery_pct = (uint8_t)(((out->battery_mv - 3300) * 100) / (4150 - 3300));
        }
    } else {
        out->battery_present = false;
        out->battery_pct = 0;
    }

    return ESP_OK;
}

esp_err_t hub_bsp_rtc_load_to_system(void)
{
    if (!s_rtc) {
        return ESP_ERR_INVALID_STATE;
    }
    pcf85063a_datetime_t dt = {0};
    esp_err_t err = pcf85063a_get_time_date(s_rtc, &dt);
    if (err != ESP_OK) {
        return err;
    }
    if (dt.year < 2024 || dt.year > 2099 || dt.month < 1 || dt.month > 12 || dt.day < 1 || dt.day > 31) {
        ESP_LOGW(TAG, "RTC contains uninitialized date (%04d-%02d-%02d)", dt.year, dt.month, dt.day);
        return ESP_ERR_INVALID_RESPONSE;
    }

    struct tm tm_val = {0};
    tm_val.tm_year = dt.year - 1900;
    tm_val.tm_mon = dt.month - 1;
    tm_val.tm_mday = dt.day;
    tm_val.tm_hour = dt.hour;
    tm_val.tm_min = dt.min;
    tm_val.tm_sec = dt.sec;
    tm_val.tm_isdst = -1;

    time_t epoch = mktime(&tm_val);
    if (epoch > 0) {
        struct timeval tv = {.tv_sec = epoch, .tv_usec = 0};
        settimeofday(&tv, NULL);
        ESP_LOGI(TAG, "Loaded system clock from PCF85063A RTC: %04d-%02d-%02d %02d:%02d:%02d",
                 dt.year, dt.month, dt.day, dt.hour, dt.min, dt.sec);
    }
    return ESP_OK;
}

esp_err_t hub_bsp_rtc_sync_from_system(void)
{
    if (!s_rtc) {
        return ESP_ERR_INVALID_STATE;
    }
    time_t now = 0;
    time(&now);
    struct tm tm_val = {0};
    localtime_r(&now, &tm_val);
    if (tm_val.tm_year + 1900 < 2024) {
        return ESP_ERR_INVALID_STATE;
    }

    pcf85063a_datetime_t dt = {
        .year = (uint16_t)(tm_val.tm_year + 1900),
        .month = (uint8_t)(tm_val.tm_mon + 1),
        .day = (uint8_t)tm_val.tm_mday,
        .dotw = (uint8_t)tm_val.tm_wday,
        .hour = (uint8_t)tm_val.tm_hour,
        .min = (uint8_t)tm_val.tm_min,
        .sec = (uint8_t)tm_val.tm_sec,
    };
    esp_err_t err = pcf85063a_set_time_date(s_rtc, dt);
    if (err == ESP_OK) {
        ESP_LOGI(TAG, "Synced PCF85063A RTC from NTP: %04d-%02d-%02d %02d:%02d:%02d",
                 dt.year, dt.month, dt.day, dt.hour, dt.min, dt.sec);
    }
    return err;
}

esp_err_t hub_bsp_init(uint8_t initial_brightness)
{
    s_active_brightness = (initial_brightness >= 10 && initial_brightness <= 100) ? initial_brightness : 85;
    s_last_activity_us = esp_timer_get_time();

    // 1. Initialize AXP2101 Power Management Unit first (provides ALDO3 for AMOLED)
    ESP_RETURN_ON_ERROR(esp_board_device_init("axp2101_power_manager"), TAG, "Init AXP2101 failed");
    void *pmu_handle = NULL;
    if (esp_board_device_get_handle("axp2101_power_manager", &pmu_handle) == ESP_OK) {
        s_pmu = (i2c_master_dev_handle_t)pmu_handle;
    }

    // 2. Initialize PCF85063A hardware RTC (non-fatal if absent)
    if (esp_board_device_init("rtc_pcf85063a") == ESP_OK) {
        void *rtc_handle = NULL;
        if (esp_board_device_get_handle("rtc_pcf85063a", &rtc_handle) == ESP_OK) {
            s_rtc = (pcf85063a_dev_t *)rtc_handle;
        }
    } else {
        ESP_LOGW(TAG, "PCF85063A RTC init skipped/unavailable");
    }

    // 3. Initialize LVGL adapter
    esp_lv_adapter_config_t adapter_cfg = ESP_LV_ADAPTER_DEFAULT_CONFIG();
    adapter_cfg.task_stack_size = 6144;
    adapter_cfg.task_priority = 5;
    ESP_RETURN_ON_ERROR(esp_lv_adapter_init(&adapter_cfg), TAG, "Init LVGL adapter failed");

    // 4. Initialize CO5300/SH8601 480x480 QSPI AMOLED panel
    ESP_RETURN_ON_ERROR(esp_board_device_init("display_lcd"), TAG, "Init AMOLED display failed");
    void *lcd_handle = NULL;
    void *lcd_cfg = NULL;
    ESP_RETURN_ON_ERROR(esp_board_device_get_handle("display_lcd", &lcd_handle), TAG, "Get LCD handle failed");
    ESP_RETURN_ON_ERROR(esp_board_device_get_config("display_lcd", &lcd_cfg), TAG, "Get LCD config failed");

    const dev_display_lcd_handles_t *lcd = (const dev_display_lcd_handles_t *)lcd_handle;
    const dev_display_lcd_config_t *geometry = (const dev_display_lcd_config_t *)lcd_cfg;

    /* Use 40-line partial buffer (480*40*2 = 38.4 KB) to preserve ESP32-C6 SRAM
       for concurrent Wi-Fi 6 + OpenThread Border Router + HTTPS TLS sessions. */
    const esp_lv_adapter_display_config_t display_cfg = {
        .panel = lcd->panel_handle,
        .panel_io = lcd->io_handle,
        .profile = {
            .interface = ESP_LV_ADAPTER_PANEL_IF_OTHER,
            .rotation = ESP_LV_ADAPTER_ROTATE_0,
            .hor_res = geometry->lcd_width,
            .ver_res = geometry->lcd_height,
            .buffer_height = 40,
            .use_psram = false,
            .enable_ppa_accel = false,
            .require_double_buffer = false,
        },
        .tear_avoid_mode = ESP_LV_ADAPTER_TEAR_AVOID_MODE_NONE,
    };

    s_display = esp_lv_adapter_register_display(&display_cfg);
    ESP_RETURN_ON_FALSE(s_display != NULL, ESP_FAIL, TAG, "Register LVGL display failed");
    lv_display_add_event_cb(s_display, amoled_align_area_cb, LV_EVENT_INVALIDATE_AREA, NULL);

    // 5. Initialize CST9220/CST9217 capacitive touch controller
    ESP_RETURN_ON_ERROR(esp_board_device_init("lcd_touch"), TAG, "Init CST9220 touch failed");
    void *touch_handle = NULL;
    ESP_RETURN_ON_ERROR(esp_board_device_get_handle("lcd_touch", &touch_handle), TAG, "Get touch handle failed");
    const dev_lcd_touch_handles_t *touch = (const dev_lcd_touch_handles_t *)touch_handle;
    const esp_lv_adapter_touch_config_t touch_cfg =
        ESP_LV_ADAPTER_TOUCH_DEFAULT_CONFIG(s_display, touch->touch_handle);
    lv_indev_t *indev = esp_lv_adapter_register_touch(&touch_cfg);
    ESP_RETURN_ON_FALSE(indev != NULL, ESP_FAIL, TAG, "Register LVGL touch failed");
    lv_indev_add_event_cb(indev, touch_activity_cb, LV_EVENT_PRESSED, NULL);

    s_panel_io = lcd->io_handle;
    ESP_RETURN_ON_ERROR(hub_bsp_set_brightness(s_active_brightness), TAG, "Set initial brightness failed");
    ESP_RETURN_ON_ERROR(esp_lv_adapter_start(), TAG, "Start LVGL adapter failed");

    xTaskCreate(power_policy_task, "bsp_pwr", 2560, NULL, 2, NULL);
    ESP_LOGI(TAG, "ESP32-C6-Touch-AMOLED-2.16 BSP ready (%ux%u)", geometry->lcd_width, geometry->lcd_height);
    return ESP_OK;
}
