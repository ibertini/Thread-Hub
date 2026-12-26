#include "ui_internal.h"

#include <stdio.h>
#include <time.h>
#include "esp_log.h"
#include "hub_bsp.h"
#include "hub_devices.h"
#include "hub_thread_br.h"
#include "hub_wifi.h"

static const char *TAG = "hub_ui";

static ui_styles_t s_styles;
static lv_obj_t *s_tileview = NULL;
static lv_obj_t *s_tiles[HUB_PAGE_COUNT];
static lv_obj_t *s_dock_btns[HUB_PAGE_COUNT];
static lv_obj_t *s_dock_lbls[HUB_PAGE_COUNT];

static lv_obj_t *s_top_time = NULL;
static lv_obj_t *s_top_title = NULL;
static lv_obj_t *s_top_tbr_dot = NULL;
static lv_obj_t *s_top_wifi = NULL;
static lv_obj_t *s_top_pwr = NULL;
static hub_ui_page_t s_cur_page = HUB_PAGE_HOME;

static const char *const k_page_titles[HUB_PAGE_COUNT] = {
    "DASHBOARD", "DISPOSITIVI", "BORSE VALORI", "METEO", "THREAD / MATTER", "SISTEMA"
};

static const char *const k_dock_icons[HUB_PAGE_COUNT] = {
    LV_SYMBOL_HOME, LV_SYMBOL_POWER, LV_SYMBOL_SHUFFLE, LV_SYMBOL_IMAGE, LV_SYMBOL_WIFI, LV_SYMBOL_SETTINGS
};

static const char *const k_dock_names[HUB_PAGE_COUNT] = {
    "Home", "Smart", "Borse", "Meteo", "Thread", "Setup"
};

void ui_theme_init(void)
{
    lv_style_init(&s_styles.card);
    lv_style_set_bg_color(&s_styles.card, UI_COL_SURFACE);
    lv_style_set_bg_opa(&s_styles.card, LV_OPA_COVER);
    lv_style_set_border_color(&s_styles.card, UI_COL_BORDER);
    lv_style_set_border_width(&s_styles.card, 1);
    lv_style_set_radius(&s_styles.card, 16);
    lv_style_set_pad_all(&s_styles.card, 12);

    lv_style_init(&s_styles.card_active);
    lv_style_set_bg_color(&s_styles.card_active, lv_color_hex(0x0E2420));
    lv_style_set_bg_opa(&s_styles.card_active, LV_OPA_COVER);
    lv_style_set_border_color(&s_styles.card_active, UI_COL_ACCENT);
    lv_style_set_border_width(&s_styles.card_active, 2);
    lv_style_set_radius(&s_styles.card_active, 16);
    lv_style_set_pad_all(&s_styles.card_active, 12);

    lv_style_init(&s_styles.btn_primary);
    lv_style_set_bg_color(&s_styles.btn_primary, UI_COL_ACCENT);
    lv_style_set_bg_opa(&s_styles.btn_primary, LV_OPA_COVER);
    lv_style_set_text_color(&s_styles.btn_primary, lv_color_hex(0x041A15));
    lv_style_set_radius(&s_styles.btn_primary, 12);
    lv_style_set_border_width(&s_styles.btn_primary, 0);
    lv_style_set_pad_hor(&s_styles.btn_primary, 12);
    lv_style_set_pad_ver(&s_styles.btn_primary, 8);

    lv_style_init(&s_styles.btn_secondary);
    lv_style_set_bg_color(&s_styles.btn_secondary, UI_COL_SURFACE_ALT);
    lv_style_set_bg_opa(&s_styles.btn_secondary, LV_OPA_COVER);
    lv_style_set_text_color(&s_styles.btn_secondary, UI_COL_TEXT);
    lv_style_set_border_color(&s_styles.btn_secondary, UI_COL_BORDER);
    lv_style_set_border_width(&s_styles.btn_secondary, 1);
    lv_style_set_radius(&s_styles.btn_secondary, 12);
    lv_style_set_pad_hor(&s_styles.btn_secondary, 12);
    lv_style_set_pad_ver(&s_styles.btn_secondary, 8);

    lv_style_init(&s_styles.btn_danger);
    lv_style_set_bg_color(&s_styles.btn_danger, UI_COL_RED);
    lv_style_set_bg_opa(&s_styles.btn_danger, LV_OPA_COVER);
    lv_style_set_text_color(&s_styles.btn_danger, lv_color_hex(0xFFFFFF));
    lv_style_set_radius(&s_styles.btn_danger, 12);
    lv_style_set_border_width(&s_styles.btn_danger, 0);
    lv_style_set_pad_hor(&s_styles.btn_danger, 12);
    lv_style_set_pad_ver(&s_styles.btn_danger, 8);

    lv_style_init(&s_styles.pill);
    lv_style_set_bg_color(&s_styles.pill, UI_COL_SURFACE_ALT);
    lv_style_set_bg_opa(&s_styles.pill, LV_OPA_COVER);
    lv_style_set_radius(&s_styles.pill, LV_RADIUS_CIRCLE);
    lv_style_set_pad_hor(&s_styles.pill, 8);
    lv_style_set_pad_ver(&s_styles.pill, 3);
    lv_style_set_border_width(&s_styles.pill, 0);
}

const ui_styles_t *ui_theme_get(void)
{
    return &s_styles;
}

static void update_dock_selection(hub_ui_page_t page)
{
    s_cur_page = page;
    if (s_top_title) {
        lv_label_set_text(s_top_title, k_page_titles[page]);
    }
    for (int i = 0; i < HUB_PAGE_COUNT; ++i) {
        bool active = (i == (int)page);
        if (s_dock_btns[i]) {
            lv_obj_set_style_bg_color(s_dock_btns[i], active ? lv_color_hex(0x132C28) : lv_color_hex(0x090D14), 0);
            lv_obj_set_style_border_color(s_dock_btns[i], active ? UI_COL_ACCENT : lv_color_hex(0x141C2A), 0);
            lv_obj_set_style_text_color(s_dock_btns[i], active ? UI_COL_ACCENT : UI_COL_MUTED, 0);
        }
        if (s_dock_lbls[i]) {
            lv_obj_set_style_text_color(s_dock_lbls[i], active ? UI_COL_ACCENT : UI_COL_MUTED, 0);
        }
    }
}

void hub_ui_go_to_page(hub_ui_page_t page)
{
    if (page >= HUB_PAGE_COUNT || !s_tileview) {
        return;
    }
    hub_bsp_notify_activity();
    lv_tileview_set_tile_by_index(s_tileview, (uint32_t)page, 0, LV_ANIM_ON);
    update_dock_selection(page);
}

static void dock_btn_cb(lv_event_t *e)
{
    hub_ui_page_t page = (hub_ui_page_t)(uintptr_t)lv_event_get_user_data(e);
    hub_ui_go_to_page(page);
}

static void tileview_changed_cb(lv_event_t *e)
{
    (void)e;
    lv_obj_t *active_tile = lv_tileview_get_tile_active(s_tileview);
    for (int i = 0; i < HUB_PAGE_COUNT; ++i) {
        if (s_tiles[i] == active_tile) {
            update_dock_selection((hub_ui_page_t)i);
            break;
        }
    }
}

static void update_top_bar(void)
{
    static hub_wifi_status_t wifi;
    static hub_thread_status_t thr;
    static hub_power_info_t pwr;

    time_t now = 0;
    time(&now);
    struct tm tm_val = {0};
    localtime_r(&now, &tm_val);
    if (s_top_time) {
        if (tm_val.tm_year + 1900 >= 2024) {
            lv_label_set_text_fmt(s_top_time, "%02d:%02d", tm_val.tm_hour, tm_val.tm_min);
        } else {
            lv_label_set_text(s_top_time, "--:--");
        }
    }

    hub_wifi_get_status(&wifi);
    if (s_top_wifi) {
        if (wifi.connected) {
            lv_obj_set_style_text_color(s_top_wifi, UI_COL_ACCENT, 0);
        } else if (wifi.ap_active) {
            lv_obj_set_style_text_color(s_top_wifi, UI_COL_AMBER, 0);
        } else {
            lv_obj_set_style_text_color(s_top_wifi, UI_COL_MUTED, 0);
        }
    }

    hub_thread_br_get_status(&thr);
    if (s_top_tbr_dot) {
        bool healthy = (strcmp(thr.role, "Leader") == 0 || strcmp(thr.role, "Router") == 0);
        lv_color_t col = healthy ? UI_COL_ACCENT : (thr.thread_enabled ? UI_COL_AMBER : UI_COL_MUTED);
        lv_obj_set_style_text_color(s_top_tbr_dot, col, 0);
    }

    if (s_top_pwr && hub_bsp_get_power_info(&pwr) == ESP_OK) {
        if (pwr.battery_present) {
            lv_label_set_text_fmt(s_top_pwr, "%s%u%%", pwr.charging ? LV_SYMBOL_CHARGE " " : "", pwr.battery_pct);
            lv_obj_set_style_text_color(s_top_pwr, pwr.battery_pct > 20 ? UI_COL_TEXT : UI_COL_RED, 0);
        } else {
            lv_label_set_text(s_top_pwr, "USB");
            lv_obj_set_style_text_color(s_top_pwr, UI_COL_CYAN, 0);
        }
    }
}

static void ui_refresh_timer_cb(lv_timer_t *timer)
{
    (void)timer;
    hub_bsp_tick_1s();
    update_top_bar();

    // Always refresh the currently visible page; refresh home lightly too
    switch (s_cur_page) {
    case HUB_PAGE_HOME:     ui_page_home_update();     break;
    case HUB_PAGE_DEVICES:  ui_page_devices_update();  break;
    case HUB_PAGE_MARKETS:  ui_page_markets_update();  break;
    case HUB_PAGE_WEATHER:  ui_page_weather_update();  break;
    case HUB_PAGE_THREAD:   ui_page_thread_update();   break;
    case HUB_PAGE_SETTINGS: ui_page_settings_update(); break;
    default: break;
    }
}

esp_err_t hub_ui_init(void)
{
    if (!hub_bsp_lvgl_lock(5000)) {
        ESP_LOGE(TAG, "Failed to acquire LVGL lock");
        return ESP_ERR_TIMEOUT;
    }

    ui_theme_init();

    lv_obj_t *scr = lv_screen_active();
    lv_obj_set_style_bg_color(scr, UI_COL_BG, 0);
    lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
    lv_obj_remove_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    /* ---------- Top Status Bar (480 x 44) ---------- */
    lv_obj_t *topbar = lv_obj_create(scr);
    lv_obj_set_size(topbar, 480, UI_TOPBAR_H);
    lv_obj_set_pos(topbar, 0, 0);
    lv_obj_set_style_bg_color(topbar, UI_COL_BG, 0);
    lv_obj_set_style_bg_opa(topbar, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(topbar, 1, 0);
    lv_obj_set_style_border_side(topbar, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_color(topbar, lv_color_hex(0x182233), 0);
    lv_obj_set_style_radius(topbar, 0, 0);
    lv_obj_set_style_pad_hor(topbar, 14, 0);
    lv_obj_set_style_pad_ver(topbar, 0, 0);
    lv_obj_remove_flag(topbar, LV_OBJ_FLAG_SCROLLABLE);

    s_top_time = lv_label_create(topbar);
    lv_label_set_text(s_top_time, "--:--");
    lv_obj_set_style_text_font(s_top_time, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_top_time, UI_COL_TEXT, 0);
    lv_obj_align(s_top_time, LV_ALIGN_LEFT_MID, 0, 0);

    s_top_title = lv_label_create(topbar);
    lv_label_set_text(s_top_title, k_page_titles[0]);
    lv_obj_set_style_text_font(s_top_title, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_top_title, UI_COL_MUTED, 0);
    lv_obj_align(s_top_title, LV_ALIGN_CENTER, 0, 0);

    lv_obj_t *right_box = lv_obj_create(topbar);
    lv_obj_remove_style_all(right_box);
    lv_obj_set_size(right_box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_flex_flow(right_box, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(right_box, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_style_pad_column(right_box, 10, 0);
    lv_obj_align(right_box, LV_ALIGN_RIGHT_MID, 0, 0);

    s_top_tbr_dot = lv_label_create(right_box);
    lv_label_set_text(s_top_tbr_dot, "TBR");
    lv_obj_set_style_text_font(s_top_tbr_dot, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_top_tbr_dot, UI_COL_MUTED, 0);

    s_top_wifi = lv_label_create(right_box);
    lv_label_set_text(s_top_wifi, LV_SYMBOL_WIFI);
    lv_obj_set_style_text_font(s_top_wifi, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_top_wifi, UI_COL_MUTED, 0);

    s_top_pwr = lv_label_create(right_box);
    lv_label_set_text(s_top_pwr, "USB");
    lv_obj_set_style_text_font(s_top_pwr, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_top_pwr, UI_COL_CYAN, 0);

    /* ---------- Main Horizontal Swipe Tileview (480 x 378) ---------- */
    s_tileview = lv_tileview_create(scr);
    lv_obj_set_size(s_tileview, 480, UI_CONTENT_H);
    lv_obj_set_pos(s_tileview, 0, UI_TOPBAR_H);
    lv_obj_set_style_bg_color(s_tileview, UI_COL_BG, 0);
    lv_obj_set_style_bg_opa(s_tileview, LV_OPA_COVER, 0);
    lv_obj_set_scrollbar_mode(s_tileview, LV_SCROLLBAR_MODE_OFF);
    lv_obj_add_event_cb(s_tileview, tileview_changed_cb, LV_EVENT_VALUE_CHANGED, NULL);

    for (int i = 0; i < HUB_PAGE_COUNT; ++i) {
        lv_dir_t dirs = LV_DIR_HOR;
        if (i == 0) dirs = LV_DIR_RIGHT;
        else if (i == HUB_PAGE_COUNT - 1) dirs = LV_DIR_LEFT;
        s_tiles[i] = lv_tileview_add_tile(s_tileview, (uint8_t)i, 0, dirs);
        lv_obj_set_style_bg_color(s_tiles[i], UI_COL_BG, 0);
        lv_obj_set_style_bg_opa(s_tiles[i], LV_OPA_COVER, 0);
        lv_obj_set_style_pad_all(s_tiles[i], 0, 0);
    }

    ui_page_home_create(s_tiles[HUB_PAGE_HOME]);
    ui_page_devices_create(s_tiles[HUB_PAGE_DEVICES]);
    ui_page_markets_create(s_tiles[HUB_PAGE_MARKETS]);
    ui_page_weather_create(s_tiles[HUB_PAGE_WEATHER]);
    ui_page_thread_create(s_tiles[HUB_PAGE_THREAD]);
    ui_page_settings_create(s_tiles[HUB_PAGE_SETTINGS]);

    /* ---------- Bottom Navigation Dock (480 x 58) ---------- */
    lv_obj_t *dock = lv_obj_create(scr);
    lv_obj_set_size(dock, 480, UI_DOCK_H);
    lv_obj_set_pos(dock, 0, 480 - UI_DOCK_H);
    lv_obj_set_style_bg_color(dock, lv_color_hex(0x070A10), 0);
    lv_obj_set_style_bg_opa(dock, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(dock, 1, 0);
    lv_obj_set_style_border_side(dock, LV_BORDER_SIDE_TOP, 0);
    lv_obj_set_style_border_color(dock, lv_color_hex(0x182233), 0);
    lv_obj_set_style_radius(dock, 0, 0);
    lv_obj_set_style_pad_hor(dock, 6, 0);
    lv_obj_set_style_pad_ver(dock, 5, 0);
    lv_obj_set_flex_flow(dock, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(dock, LV_FLEX_ALIGN_SPACE_EVENLY, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_remove_flag(dock, LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < HUB_PAGE_COUNT; ++i) {
        lv_obj_t *btn = lv_button_create(dock);
        lv_obj_set_size(btn, 72, 46);
        lv_obj_set_style_radius(btn, 12, 0);
        lv_obj_set_style_border_width(btn, 1, 0);
        lv_obj_set_style_pad_all(btn, 2, 0);
        lv_obj_set_flex_flow(btn, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(btn, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_set_style_pad_row(btn, 2, 0);
        lv_obj_add_event_cb(btn, dock_btn_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);

        lv_obj_t *ico = lv_label_create(btn);
        lv_label_set_text(ico, k_dock_icons[i]);
        lv_obj_set_style_text_font(ico, &lv_font_montserrat_16, 0);

        lv_obj_t *lbl = lv_label_create(btn);
        lv_label_set_text(lbl, k_dock_names[i]);
        lv_obj_set_style_text_font(lbl, &lv_font_montserrat_12, 0);

        s_dock_btns[i] = btn;
        s_dock_lbls[i] = lbl;
    }

    update_dock_selection(HUB_PAGE_HOME);
    update_top_bar();
    ui_page_home_update();
    ui_page_devices_update();
    ui_page_markets_update();
    ui_page_weather_update();
    ui_page_thread_update();
    ui_page_settings_update();

    lv_timer_create(ui_refresh_timer_cb, 1000, NULL);

    hub_bsp_lvgl_unlock();
    ESP_LOGI(TAG, "Multi-screen LVGL 9 AMOLED UI initialized (%d screens)", HUB_PAGE_COUNT);
    return ESP_OK;
}
