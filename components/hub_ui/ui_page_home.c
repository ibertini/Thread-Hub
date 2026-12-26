#include "ui_internal.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include "hub_devices.h"
#include "hub_services.h"
#include "hub_thread_br.h"
#include "hub_wifi.h"

static lv_obj_t *s_clock_lbl = NULL;
static lv_obj_t *s_date_lbl = NULL;
static lv_obj_t *s_tbr_pill_lbl = NULL;
static lv_obj_t *s_tbr_pill = NULL;
static lv_obj_t *s_wx_city = NULL;
static lv_obj_t *s_wx_temp = NULL;
static lv_obj_t *s_wx_desc = NULL;
static lv_obj_t *s_mkt_l1 = NULL;
static lv_obj_t *s_mkt_l2 = NULL;
static lv_obj_t *s_dev_summary = NULL;

static void jump_to_page_cb(lv_event_t *e)
{
    hub_ui_page_t page = (hub_ui_page_t)(uintptr_t)lv_event_get_user_data(e);
    hub_ui_go_to_page(page);
}

static void scene_btn_cb(lv_event_t *e)
{
    hub_scene_t scene = (hub_scene_t)(uintptr_t)lv_event_get_user_data(e);
    hub_devices_apply_scene(scene);
    ui_page_home_update();
    ui_page_devices_update();
}

void ui_page_home_create(lv_obj_t *parent)
{
    const ui_styles_t *st = ui_theme_get();

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(parent, 12, 0);
    lv_obj_set_style_pad_row(parent, 10, 0);
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    /* ---------- Hero Clock & Thread BR Status Card ---------- */
    lv_obj_t *hero = lv_obj_create(parent);
    lv_obj_add_style(hero, &st->card, 0);
    lv_obj_set_size(hero, 456, 106);
    lv_obj_remove_flag(hero, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(hero, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(hero, jump_to_page_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)HUB_PAGE_THREAD);

    s_clock_lbl = lv_label_create(hero);
    lv_label_set_text(s_clock_lbl, "--:--");
    lv_obj_set_style_text_font(s_clock_lbl, &lv_font_montserrat_40, 0);
    lv_obj_set_style_text_color(s_clock_lbl, UI_COL_TEXT, 0);
    lv_obj_align(s_clock_lbl, LV_ALIGN_LEFT_MID, 4, -8);

    s_date_lbl = lv_label_create(hero);
    lv_label_set_text(s_date_lbl, "In attesa NTP/RTC...");
    lv_obj_set_style_text_font(s_date_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_date_lbl, UI_COL_MUTED, 0);
    lv_obj_align(s_date_lbl, LV_ALIGN_BOTTOM_LEFT, 4, 2);

    s_tbr_pill = lv_obj_create(hero);
    lv_obj_add_style(s_tbr_pill, &st->pill, 0);
    lv_obj_set_size(s_tbr_pill, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
    lv_obj_set_style_pad_hor(s_tbr_pill, 12, 0);
    lv_obj_set_style_pad_ver(s_tbr_pill, 6, 0);
    lv_obj_align(s_tbr_pill, LV_ALIGN_TOP_RIGHT, 0, 2);

    s_tbr_pill_lbl = lv_label_create(s_tbr_pill);
    lv_label_set_text(s_tbr_pill_lbl, "Thread: Avvio...");
    lv_obj_set_style_text_font(s_tbr_pill_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_tbr_pill_lbl, UI_COL_ACCENT, 0);

    lv_obj_t *tbr_sub = lv_label_create(hero);
    lv_label_set_text(tbr_sub, "Matter & Thread Border Router");
    lv_obj_set_style_text_font(tbr_sub, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(tbr_sub, UI_COL_MUTED, 0);
    lv_obj_align(tbr_sub, LV_ALIGN_BOTTOM_RIGHT, 0, 2);

    /* ---------- Middle 2-Column Row: Weather & Markets ---------- */
    lv_obj_t *mid_row = lv_obj_create(parent);
    lv_obj_remove_style_all(mid_row);
    lv_obj_set_size(mid_row, 456, 114);
    lv_obj_set_flex_flow(mid_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(mid_row, 10, 0);

    // Weather mini-card
    lv_obj_t *wx_card = lv_obj_create(mid_row);
    lv_obj_add_style(wx_card, &st->card, 0);
    lv_obj_set_size(wx_card, 223, 114);
    lv_obj_remove_flag(wx_card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(wx_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(wx_card, jump_to_page_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)HUB_PAGE_WEATHER);

    s_wx_city = lv_label_create(wx_card);
    lv_label_set_text(s_wx_city, "METEO");
    lv_obj_set_style_text_font(s_wx_city, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_wx_city, UI_COL_CYAN, 0);
    lv_obj_align(s_wx_city, LV_ALIGN_TOP_LEFT, 0, 0);

    s_wx_temp = lv_label_create(wx_card);
    lv_label_set_text(s_wx_temp, "--.-°C");
    lv_obj_set_style_text_font(s_wx_temp, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(s_wx_temp, UI_COL_TEXT, 0);
    lv_obj_align(s_wx_temp, LV_ALIGN_LEFT_MID, 0, 4);

    s_wx_desc = lv_label_create(wx_card);
    lv_label_set_text(s_wx_desc, "In attesa Wi-Fi...");
    lv_obj_set_style_text_font(s_wx_desc, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_wx_desc, UI_COL_MUTED, 0);
    lv_obj_align(s_wx_desc, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    // Markets mini-card
    lv_obj_t *mkt_card = lv_obj_create(mid_row);
    lv_obj_add_style(mkt_card, &st->card, 0);
    lv_obj_set_size(mkt_card, 223, 114);
    lv_obj_remove_flag(mkt_card, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_flag(mkt_card, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(mkt_card, jump_to_page_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)HUB_PAGE_MARKETS);

    lv_obj_t *mkt_hdr = lv_label_create(mkt_card);
    lv_label_set_text(mkt_hdr, "BORSE VALORI");
    lv_obj_set_style_text_font(mkt_hdr, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(mkt_hdr, UI_COL_AMBER, 0);
    lv_obj_align(mkt_hdr, LV_ALIGN_TOP_LEFT, 0, 0);

    s_mkt_l1 = lv_label_create(mkt_card);
    lv_label_set_text(s_mkt_l1, "FTSE MIB  --");
    lv_obj_set_style_text_font(s_mkt_l1, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_mkt_l1, UI_COL_TEXT, 0);
    lv_obj_align(s_mkt_l1, LV_ALIGN_LEFT_MID, 0, 2);

    s_mkt_l2 = lv_label_create(mkt_card);
    lv_label_set_text(s_mkt_l2, "S&P 500   --");
    lv_obj_set_style_text_font(s_mkt_l2, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_mkt_l2, UI_COL_TEXT, 0);
    lv_obj_align(s_mkt_l2, LV_ALIGN_BOTTOM_LEFT, 0, -2);

    /* ---------- Bottom Quick Smart Home Scenes Card ---------- */
    lv_obj_t *sc_card = lv_obj_create(parent);
    lv_obj_add_style(sc_card, &st->card, 0);
    lv_obj_set_size(sc_card, 456, 112);
    lv_obj_remove_flag(sc_card, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *sc_hdr = lv_label_create(sc_card);
    lv_label_set_text(sc_hdr, "SCENE RAPIDE SMART HOME");
    lv_obj_set_style_text_font(sc_hdr, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(sc_hdr, UI_COL_MUTED, 0);
    lv_obj_align(sc_hdr, LV_ALIGN_TOP_LEFT, 0, 0);

    s_dev_summary = lv_label_create(sc_card);
    lv_label_set_text(s_dev_summary, "0 attivi");
    lv_obj_set_style_text_font(s_dev_summary, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_dev_summary, UI_COL_ACCENT, 0);
    lv_obj_align(s_dev_summary, LV_ALIGN_TOP_RIGHT, 0, 0);

    lv_obj_t *btn_row = lv_obj_create(sc_card);
    lv_obj_remove_style_all(btn_row);
    lv_obj_set_size(btn_row, 430, 56);
    lv_obj_align(btn_row, LV_ALIGN_BOTTOM_MID, 0, 2);
    lv_obj_set_flex_flow(btn_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(btn_row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    static const struct {
        const char *label;
        hub_scene_t scene;
        uint32_t bg;
        uint32_t fg;
    } k_scenes[4] = {
        {"Casa",   HUB_SCENE_HOME,    0x0E3028, 0x00E0A8},
        {"Relax",  HUB_SCENE_RELAX,   0x2D210B, 0xF59E0B},
        {"Notte",  HUB_SCENE_NIGHT,   0x1D1A33, 0xA78BFA},
        {"Off",    HUB_SCENE_ALL_OFF, 0x30141C, 0xFF5C77},
    };

    for (int i = 0; i < 4; ++i) {
        lv_obj_t *b = lv_button_create(btn_row);
        lv_obj_set_size(b, 100, 48);
        lv_obj_set_style_radius(b, 12, 0);
        lv_obj_set_style_bg_color(b, lv_color_hex(k_scenes[i].bg), 0);
        lv_obj_set_style_border_color(b, lv_color_hex(k_scenes[i].fg), 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_add_event_cb(b, scene_btn_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)k_scenes[i].scene);

        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, k_scenes[i].label);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(l, lv_color_hex(k_scenes[i].fg), 0);
        lv_obj_center(l);
    }
}

void ui_page_home_update(void)
{
    static const char *const k_wday[] = {"Dom", "Lun", "Mar", "Mer", "Gio", "Ven", "Sab"};
    static const char *const k_mon[] = {"Gen", "Feb", "Mar", "Apr", "Mag", "Giu",
                                        "Lug", "Ago", "Set", "Ott", "Nov", "Dic"};
    static hub_wifi_status_t wifi;
    static hub_thread_status_t thr;
    static hub_weather_data_t wx;
    static hub_markets_data_t mkt;
    static hub_devices_summary_t sum;

    time_t now = 0;
    time(&now);
    struct tm t = {0};
    localtime_r(&now, &t);
    if (s_clock_lbl && s_date_lbl) {
        if (t.tm_year + 1900 >= 2024) {
            lv_label_set_text_fmt(s_clock_lbl, "%02d:%02d", t.tm_hour, t.tm_min);
            lv_label_set_text_fmt(s_date_lbl, "%s %d %s %04d",
                                  k_wday[t.tm_wday % 7], t.tm_mday, k_mon[t.tm_mon % 12], t.tm_year + 1900);
        } else {
            hub_wifi_get_status(&wifi);
            lv_label_set_text(s_clock_lbl, "--:--");
            if (wifi.ap_active && !wifi.connected) {
                lv_label_set_text_fmt(s_date_lbl, "AP: %s (192.168.4.1)", wifi.ap_ssid);
            } else {
                lv_label_set_text(s_date_lbl, "Sincronizzazione ora...");
            }
        }
    }

    hub_thread_br_get_status(&thr);
    if (s_tbr_pill_lbl && s_tbr_pill) {
        bool ok = (strcmp(thr.role, "Leader") == 0 || strcmp(thr.role, "Router") == 0);
        lv_label_set_text_fmt(s_tbr_pill_lbl, "%s · Ch %u", thr.role, thr.channel);
        lv_obj_set_style_text_color(s_tbr_pill_lbl, ok ? UI_COL_ACCENT : UI_COL_AMBER, 0);
        lv_obj_set_style_bg_color(s_tbr_pill, ok ? lv_color_hex(0x0D2B24) : lv_color_hex(0x2B210B), 0);
    }

    hub_services_get_weather(&wx);
    if (s_wx_city && s_wx_temp && s_wx_desc) {
        lv_label_set_text_fmt(s_wx_city, "%s", wx.city[0] ? wx.city : "METEO");
        if (wx.valid) {
            lv_label_set_text_fmt(s_wx_temp, "%.1f°C", wx.temp_c);
            lv_label_set_text_fmt(s_wx_desc, "%s · %d%%", hub_weather_code_to_it(wx.weather_code), wx.humidity_pct);
        } else {
            lv_label_set_text(s_wx_temp, "--.-°C");
            lv_label_set_text(s_wx_desc, wx.fetching ? "Aggiornamento..." : "Tocca per meteo");
        }
    }

    hub_services_get_markets(&mkt);
    if (s_mkt_l1 && s_mkt_l2) {
        if (mkt.items[0].valid) {
            lv_label_set_text_fmt(s_mkt_l1, "%s  %+.2f%%", mkt.items[0].label, mkt.items[0].change_pct);
            lv_obj_set_style_text_color(s_mkt_l1, mkt.items[0].change_pct >= 0.0 ? UI_COL_ACCENT : UI_COL_RED, 0);
        }
        if (mkt.items[1].valid) {
            lv_label_set_text_fmt(s_mkt_l2, "%s  %+.2f%%", mkt.items[1].label, mkt.items[1].change_pct);
            lv_obj_set_style_text_color(s_mkt_l2, mkt.items[1].change_pct >= 0.0 ? UI_COL_ACCENT : UI_COL_RED, 0);
        }
    }

    hub_devices_get_summary(&sum);
    if (s_dev_summary) {
        lv_label_set_text_fmt(s_dev_summary, "%u/%u accesi", sum.active_count, sum.device_count);
    }
}
