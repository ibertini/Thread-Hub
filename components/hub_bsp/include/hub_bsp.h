#pragma once

#include <stdbool.h>
#include <stdint.h>
#include <time.h>
#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    bool pmu_ready;
    bool vbus_present;
    bool battery_present;
    bool charging;
    uint16_t battery_mv;
    uint8_t battery_pct;
    char charger_state[20];
} hub_power_info_t;

/**
 * @brief Initialize AXP2101 PMU, CO5300 480x480 AMOLED display, CST9220 touch,
 *        PCF85063A hardware RTC, and LVGL 9 adapter.
 */
esp_err_t hub_bsp_init(uint8_t initial_brightness);

/**
 * @brief Acquire LVGL rendering lock (timeout_ms < 0 waits forever).
 */
bool hub_bsp_lvgl_lock(int timeout_ms);

/**
 * @brief Release LVGL rendering lock.
 */
void hub_bsp_lvgl_unlock(void);

/**
 * @brief Set AMOLED brightness percentage (0..100).
 */
esp_err_t hub_bsp_set_brightness(uint8_t percent);

/**
 * @brief Get current active brightness percentage (0..100).
 */
uint8_t hub_bsp_get_brightness(void);

/**
 * @brief Notify BSP of user interaction (resets AMOLED auto-dim timer & wakes screen).
 */
void hub_bsp_notify_activity(void);

/**
 * @brief Update auto-dim configuration (target active brightness & idle timeout).
 */
void hub_bsp_set_power_policy(uint8_t active_brightness, uint16_t dim_timeout_sec);

/**
 * @brief Periodic 1-second hook (called from LVGL timer) to apply AMOLED auto-dim safely.
 */
void hub_bsp_tick_1s(void);

/**
 * @brief Read current power / battery status from AXP2101 PMU.
 */
esp_err_t hub_bsp_get_power_info(hub_power_info_t *out);

/**
 * @brief Sync system clock from PCF85063A RTC on boot (before SNTP arrives).
 */
esp_err_t hub_bsp_rtc_load_to_system(void);

/**
 * @brief Write current system local time into PCF85063A hardware RTC (called after SNTP sync).
 */
esp_err_t hub_bsp_rtc_sync_from_system(void);

/**
 * @brief Get active LVGL display handle.
 */
lv_display_t *hub_bsp_get_display(void);

#ifdef __cplusplus
}
#endif
