#include "ui_internal.h"

#include <stdio.h>
#include "esp_system.h"
#include "esp_timer.h"
#include "hub_bsp.h"
#include "hub_config.h"
#include "hub_devices.h"
#include "hub_wifi.h"

static lv_obj_t *s_bri_val = NULL;
static lv_obj_t *s_bri_slider = NULL;
static lv_obj_t *s_wifi_info = NULL;
static lv_obj_t *s_bridge_info = NULL;
static lv_obj_t *s_hw_info = NULL;

static void brightness_slider_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    int32_t v = lv_slider_get_value(s_bri_slider);
    if (s_bri_val) {
        lv_label_set_text_fmt(s_bri_val, "%ld%%", (long)v);
    }
    hub_bsp_set_brightness((uint8_t)v);

    if (code == LV_EVENT_RELEASED) {
        static hub_config_t cfg;
        hub_config_get(&cfg);
        cfg.brightness = (uint8_t)v;
        hub_bsp_set_power_policy(cfg.brightness, cfg.dim_timeout_sec);
        hub_config_save(&cfg);
    }
}

static void setup_ap_btn_cb(lv_event_t *e)
{
    (void)e;
    hub_wifi_start_setup_ap();
    ui_page_settings_update();
}

static void reboot_btn_cb(lv_event_t *e)
{
    (void)e;
    esp_restart();
}

void ui_page_settings_create(lv_obj_t *parent)
{
    const ui_styles_t *st = ui_theme_get();

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(parent, 12, 0);
    lv_obj_set_style_pad_row(parent, 10, 0);
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    /* ---------- AMOLED Brightness Control ---------- */
    lv_obj_t *bri_card = lv_obj_create(parent);
    lv_obj_add_style(bri_card, &st->card, 0);
    lv_obj_set_size(bri_card, 456, 86);
    lv_obj_remove_flag(bri_card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *bt = lv_label_create(bri_card);
    lv_label_set_text(bt, "LUMINOSITA AMOLED");
    lv_obj_set_style_text_font(bt, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(bt, UI_COL_MUTED, 0);
    lv_obj_align(bt, LV_ALIGN_TOP_LEFT, 0, 0);

    s_bri_val = lv_label_create(bri_card);
    lv_label_set_text_fmt(s_bri_val, "%u%%", hub_bsp_get_brightness());
    lv_obj_set_style_text_font(s_bri_val, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_bri_val, UI_COL_ACCENT, 0);
    lv_obj_align(s_bri_val, LV_ALIGN_TOP_RIGHT, 0, -2);

    s_bri_slider = lv_slider_create(bri_card);
    lv_obj_set_size(s_bri_slider, 420, 16);
    lv_slider_set_range(s_bri_slider, 10, 100);
    lv_slider_set_value(s_bri_slider, hub_bsp_get_brightness(), LV_ANIM_OFF);
    lv_obj_align(s_bri_slider, LV_ALIGN_BOTTOM_MID, 0, -4);
    lv_obj_set_style_bg_color(s_bri_slider, UI_COL_SURFACE_ALT, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_bri_slider, UI_COL_ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s_bri_slider, UI_COL_TEXT, LV_PART_KNOB);
    lv_obj_add_event_cb(s_bri_slider, brightness_slider_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(s_bri_slider, brightness_slider_cb, LV_EVENT_RELEASED, NULL);

    /* ---------- Network & Bridges ---------- */
    lv_obj_t *net_card = lv_obj_create(parent);
    lv_obj_add_style(net_card, &st->card, 0);
    lv_obj_set_size(net_card, 456, 98);
    lv_obj_remove_flag(net_card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *nt = lv_label_create(net_card);
    lv_label_set_text(nt, "RETE WI-FI & BRIDGE SMART HOME");
    lv_obj_set_style_text_font(nt, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(nt, UI_COL_CYAN, 0);
    lv_obj_align(nt, LV_ALIGN_TOP_LEFT, 0, 0);

    s_wifi_info = lv_label_create(net_card);
    lv_label_set_text(s_wifi_info, "Wi-Fi: --");
    lv_obj_set_style_text_font(s_wifi_info, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_wifi_info, UI_COL_TEXT, 0);
    lv_obj_align(s_wifi_info, LV_ALIGN_LEFT_MID, 0, 4);

    s_bridge_info = lv_label_create(net_card);
    lv_label_set_text(s_bridge_info, "MQTT: OFF  •  Home Assistant: OFF");
    lv_obj_set_style_text_font(s_bridge_info, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_bridge_info, UI_COL_MUTED, 0);
    lv_obj_align(s_bridge_info, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    /* ---------- Hardware & Diagnostics ---------- */
    lv_obj_t *hw_card = lv_obj_create(parent);
    lv_obj_add_style(hw_card, &st->card, 0);
    lv_obj_set_size(hw_card, 456, 84);
    lv_obj_remove_flag(hw_card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *ht = lv_label_create(hw_card);
    lv_label_set_text(ht, "HARDWARE ESP32-C6 • AXP2101");
    lv_obj_set_style_text_font(ht, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(ht, UI_COL_AMBER, 0);
    lv_obj_align(ht, LV_ALIGN_TOP_LEFT, 0, 0);

    s_hw_info = lv_label_create(hw_card);
    lv_label_set_text(s_hw_info, "Heap: -- KB  •  Uptime: 0m");
    lv_obj_set_style_text_font(s_hw_info, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_hw_info, UI_COL_TEXT, 0);
    lv_obj_align(s_hw_info, LV_ALIGN_BOTTOM_LEFT, 0, -4);

    /* ---------- Actions ---------- */
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 456, 54);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *b_ap = lv_button_create(row);
    lv_obj_add_style(b_ap, &st->btn_secondary, 0);
    lv_obj_set_size(b_ap, 220, 48);
    lv_obj_add_event_cb(b_ap, setup_ap_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lap = lv_label_create(b_ap);
    lv_label_set_text(lap, "Attiva Setup AP");
    lv_obj_set_style_text_font(lap, &lv_font_montserrat_14, 0);
    lv_obj_center(lap);

    lv_obj_t *b_rst = lv_button_create(row);
    lv_obj_add_style(b_rst, &st->btn_danger, 0);
    lv_obj_set_size(b_rst, 220, 48);
    lv_obj_add_event_cb(b_rst, reboot_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lrst = lv_label_create(b_rst);
    lv_label_set_text(lrst, "Riavvia Hub");
    lv_obj_set_style_text_font(lrst, &lv_font_montserrat_14, 0);
    lv_obj_center(lrst);
}

void ui_page_settings_update(void)
{
    static hub_wifi_status_t wifi;
    static hub_config_t cfg;
    static hub_devices_summary_t sum;
    static hub_power_info_t pwr;

    hub_wifi_get_status(&wifi);
    if (s_wifi_info) {
        if (wifi.connected) {
            lv_label_set_text_fmt(s_wifi_info, "%s • %s (%d dBm)", wifi.ssid, wifi.ip_str, wifi.rssi);
        } else if (wifi.ap_active) {
            lv_label_set_text_fmt(s_wifi_info, "AP attivo: %s (192.168.4.1)", wifi.ap_ssid);
        } else {
            lv_label_set_text(s_wifi_info, "Wi-Fi non connesso");
        }
    }

    hub_config_get(&cfg);
    hub_devices_get_summary(&sum);
    if (s_bridge_info) {
        lv_label_set_text_fmt(s_bridge_info, "MQTT: %s  •  Home Assistant: %s",
                              sum.mqtt_connected ? "CONNESSO" : (cfg.mqtt_enabled ? "ATTESA" : "OFF"),
                              cfg.ha_enabled ? (sum.ha_reachable ? "OK" : "CONFIG.") : "OFF");
    }

    (void)hub_bsp_get_power_info(&pwr);
    uint32_t heap_kb = esp_get_free_heap_size() / 1024U;
    uint32_t up_min = (uint32_t)(esp_timer_get_time() / 60000000LL);
    if (s_hw_info) {
        if (pwr.battery_present) {
            lv_label_set_text_fmt(s_hw_info, "Batt %u%% (%umV) • SRAM %luKB • Up %lum",
                                  pwr.battery_pct, pwr.battery_mv, (unsigned long)heap_kb, (unsigned long)up_min);
        } else {
            lv_label_set_text_fmt(s_hw_info, "USB 5V • SRAM %lu KB • Uptime %lu min",
                                  (unsigned long)heap_kb, (unsigned long)up_min);
        }
    }
}
