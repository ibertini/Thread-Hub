#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    HUB_PAGE_HOME = 0,
    HUB_PAGE_DEVICES,
    HUB_PAGE_MARKETS,
    HUB_PAGE_WEATHER,
    HUB_PAGE_THREAD,
    HUB_PAGE_SETTINGS,
    HUB_PAGE_COUNT
} hub_ui_page_t;

/**
 * @brief Build the multi-screen LVGL 9 touch UI and start the periodic UI refresh timer.
 *        Must be called after hub_bsp_init().
 */
esp_err_t hub_ui_init(void);

/**
 * @brief Programmatically switch active screen (animated swipe).
 */
void hub_ui_go_to_page(hub_ui_page_t page);

#ifdef __cplusplus
}
#endif
