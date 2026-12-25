#pragma once

#include "hub_ui.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* OLED-optimized true-black dark palette */
#define UI_COL_BG           lv_color_hex(0x000000)
#define UI_COL_SURFACE      lv_color_hex(0x101622)
#define UI_COL_SURFACE_ALT  lv_color_hex(0x172030)
#define UI_COL_BORDER       lv_color_hex(0x233044)
#define UI_COL_TEXT         lv_color_hex(0xF1F5F9)
#define UI_COL_MUTED        lv_color_hex(0x8899B0)
#define UI_COL_ACCENT       lv_color_hex(0x00E0A8)  // Emerald teal
#define UI_COL_CYAN         lv_color_hex(0x38BDF8)  // Sky blue
#define UI_COL_AMBER        lv_color_hex(0xF59E0B)  // Warm amber
#define UI_COL_RED          lv_color_hex(0xFF5C77)  // Coral red
#define UI_COL_PURPLE       lv_color_hex(0xA78BFA)  // Violet

#define UI_TOPBAR_H         44
#define UI_DOCK_H           58
#define UI_CONTENT_H        (480 - UI_TOPBAR_H - UI_DOCK_H)

typedef struct {
    lv_style_t card;
    lv_style_t card_active;
    lv_style_t btn_primary;
    lv_style_t btn_secondary;
    lv_style_t btn_danger;
    lv_style_t pill;
} ui_styles_t;

const ui_styles_t *ui_theme_get(void);
void ui_theme_init(void);

/* Page builders & periodic updaters */
void ui_page_home_create(lv_obj_t *parent);
void ui_page_home_update(void);

void ui_page_devices_create(lv_obj_t *parent);
void ui_page_devices_update(void);

void ui_page_markets_create(lv_obj_t *parent);
void ui_page_markets_update(void);

void ui_page_weather_create(lv_obj_t *parent);
void ui_page_weather_update(void);

void ui_page_thread_create(lv_obj_t *parent);
void ui_page_thread_update(void);

void ui_page_settings_create(lv_obj_t *parent);
void ui_page_settings_update(void);

#ifdef __cplusplus
}
#endif
