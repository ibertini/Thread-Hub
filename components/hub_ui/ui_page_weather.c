#include "ui_internal.h"

#include <stdio.h>
#include <time.h>
#include "hub_services.h"

static lv_obj_t *s_city_lbl = NULL;
static lv_obj_t *s_upd_lbl = NULL;
static lv_obj_t *s_temp_lbl = NULL;
static lv_obj_t *s_cond_lbl = NULL;
static lv_obj_t *s_badge_lbl = NULL;
static lv_obj_t *s_feels_lbl = NULL;
static lv_obj_t *s_hum_lbl = NULL;
static lv_obj_t *s_wind_lbl = NULL;

static lv_obj_t *s_day_name[HUB_WEATHER_DAYS];
static lv_obj_t *s_day_cond[HUB_WEATHER_DAYS];
static lv_obj_t *s_day_temp[HUB_WEATHER_DAYS];
static lv_obj_t *s_day_rain[HUB_WEATHER_DAYS];

static void refresh_wx_cb(lv_event_t *e)
{
    (void)e;
    hub_services_request_weather_refresh();
    if (s_upd_lbl) {
        lv_label_set_text(s_upd_lbl, "Aggiornamento...");
    }
}

static const char *wmo_badge(int code, bool is_day)
{
    if (code == 0) return is_day ? "SOLE" : "NOTTE";
    if (code <= 2) return "NUV.";
    if (code == 3) return "COP.";
    if (code == 45 || code == 48) return "NEBB.";
    if (code >= 95) return "TEMP.";
    if ((code >= 71 && code <= 77) || code == 85 || code == 86) return "NEVE";
    if (code >= 51) return "PIOG.";
    return "VAR.";
}

static lv_color_t wmo_color(int code, bool is_day)
{
    if (code == 0) return is_day ? UI_COL_AMBER : UI_COL_PURPLE;
    if (code <= 3) return UI_COL_CYAN;
    if (code >= 95) return UI_COL_RED;
    if (code >= 71 && code <= 86) return UI_COL_TEXT;
    if (code >= 51) return UI_COL_CYAN;
    return UI_COL_MUTED;
}

void ui_page_weather_create(lv_obj_t *parent)
{
    const ui_styles_t *st = ui_theme_get();

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(parent, 10, 0);
    lv_obj_set_style_pad_row(parent, 10, 0);
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    /* ---------- Header ---------- */
    lv_obj_t *hdr = lv_obj_create(parent);
    lv_obj_remove_style_all(hdr);
    lv_obj_set_size(hdr, 460, 32);

    s_city_lbl = lv_label_create(hdr);
    lv_label_set_text(s_city_lbl, "Milano");
    lv_obj_set_style_text_font(s_city_lbl, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(s_city_lbl, UI_COL_TEXT, 0);
    lv_obj_align(s_city_lbl, LV_ALIGN_LEFT_MID, 2, 0);

    s_upd_lbl = lv_label_create(hdr);
    lv_label_set_text(s_upd_lbl, "Open-Meteo");
    lv_obj_set_style_text_font(s_upd_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_upd_lbl, UI_COL_MUTED, 0);
    lv_obj_align(s_upd_lbl, LV_ALIGN_CENTER, 10, 0);

    lv_obj_t *ref_btn = lv_button_create(hdr);
    lv_obj_add_style(ref_btn, &st->btn_secondary, 0);
    lv_obj_set_size(ref_btn, 104, 30);
    lv_obj_align(ref_btn, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_event_cb(ref_btn, refresh_wx_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *rl = lv_label_create(ref_btn);
    lv_label_set_text(rl, LV_SYMBOL_REFRESH " Agg.");
    lv_obj_set_style_text_font(rl, &lv_font_montserrat_12, 0);
    lv_obj_center(rl);

    /* ---------- Hero Current Weather Card ---------- */
    lv_obj_t *hero = lv_obj_create(parent);
    lv_obj_add_style(hero, &st->card, 0);
    lv_obj_set_size(hero, 460, 152);
    lv_obj_remove_flag(hero, LV_OBJ_FLAG_SCROLLABLE);

    s_temp_lbl = lv_label_create(hero);
    lv_label_set_text(s_temp_lbl, "--.-°");
    lv_obj_set_style_text_font(s_temp_lbl, &lv_font_montserrat_40, 0);
    lv_obj_set_style_text_color(s_temp_lbl, UI_COL_TEXT, 0);
    lv_obj_align(s_temp_lbl, LV_ALIGN_TOP_LEFT, 4, 2);

    s_cond_lbl = lv_label_create(hero);
    lv_label_set_text(s_cond_lbl, "In attesa dati meteo...");
    lv_obj_set_style_text_font(s_cond_lbl, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_cond_lbl, UI_COL_CYAN, 0);
    lv_obj_align(s_cond_lbl, LV_ALIGN_LEFT_MID, 4, 14);

    lv_obj_t *badge = lv_obj_create(hero);
    lv_obj_add_style(badge, &st->pill, 0);
    lv_obj_set_size(badge, 104, 48);
    lv_obj_set_style_radius(badge, 14, 0);
    lv_obj_set_style_bg_color(badge, lv_color_hex(0x162235), 0);
    lv_obj_align(badge, LV_ALIGN_TOP_RIGHT, 0, 6);

    s_badge_lbl = lv_label_create(badge);
    lv_label_set_text(s_badge_lbl, "---");
    lv_obj_set_style_text_font(s_badge_lbl, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_badge_lbl, UI_COL_AMBER, 0);
    lv_obj_center(s_badge_lbl);

    // 3 metric pills at bottom of hero card
    lv_obj_t *mrow = lv_obj_create(hero);
    lv_obj_remove_style_all(mrow);
    lv_obj_set_size(mrow, 434, 34);
    lv_obj_align(mrow, LV_ALIGN_BOTTOM_MID, 0, 2);
    lv_obj_set_flex_flow(mrow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(mrow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    s_feels_lbl = lv_label_create(mrow);
    lv_label_set_text(s_feels_lbl, "Percepita: --°");
    lv_obj_set_style_text_font(s_feels_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_feels_lbl, UI_COL_MUTED, 0);

    s_hum_lbl = lv_label_create(mrow);
    lv_label_set_text(s_hum_lbl, "Umidita: --%");
    lv_obj_set_style_text_font(s_hum_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_hum_lbl, UI_COL_MUTED, 0);

    s_wind_lbl = lv_label_create(mrow);
    lv_label_set_text(s_wind_lbl, "Vento: -- km/h");
    lv_obj_set_style_text_font(s_wind_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_wind_lbl, UI_COL_MUTED, 0);

    /* ---------- 4-Day Forecast Strip ---------- */
    lv_obj_t *frow = lv_obj_create(parent);
    lv_obj_remove_style_all(frow);
    lv_obj_set_size(frow, 460, 154);
    lv_obj_set_flex_flow(frow, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(frow, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    for (int i = 0; i < HUB_WEATHER_DAYS; ++i) {
        lv_obj_t *dc = lv_obj_create(frow);
        lv_obj_add_style(dc, &st->card, 0);
        lv_obj_set_size(dc, 108, 150);
        lv_obj_set_style_pad_all(dc, 8, 0);
        lv_obj_set_flex_flow(dc, LV_FLEX_FLOW_COLUMN);
        lv_obj_set_flex_align(dc, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
        lv_obj_remove_flag(dc, LV_OBJ_FLAG_SCROLLABLE);

        s_day_name[i] = lv_label_create(dc);
        lv_label_set_text(s_day_name[i], i == 0 ? "Oggi" : "---");
        lv_obj_set_style_text_font(s_day_name[i], &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(s_day_name[i], UI_COL_TEXT, 0);

        s_day_cond[i] = lv_label_create(dc);
        lv_label_set_text(s_day_cond[i], "---");
        lv_obj_set_style_text_font(s_day_cond[i], &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(s_day_cond[i], UI_COL_AMBER, 0);

        s_day_temp[i] = lv_label_create(dc);
        lv_label_set_text(s_day_temp[i], "--° / --°");
        lv_obj_set_style_text_font(s_day_temp[i], &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(s_day_temp[i], UI_COL_TEXT, 0);

        s_day_rain[i] = lv_label_create(dc);
        lv_label_set_text(s_day_rain[i], "Piog. --%");
        lv_obj_set_style_text_font(s_day_rain[i], &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(s_day_rain[i], UI_COL_CYAN, 0);
    }
}

void ui_page_weather_update(void)
{
    static hub_weather_data_t wx;
    hub_services_get_weather(&wx);

    if (s_city_lbl) {
        lv_label_set_text(s_city_lbl, wx.city[0] ? wx.city : "Milano");
    }
    if (s_upd_lbl) {
        if (wx.fetching) {
            lv_label_set_text(s_upd_lbl, "Aggiornamento...");
        } else if (wx.updated_at > 0) {
            struct tm t = {0};
            localtime_r(&wx.updated_at, &t);
            lv_label_set_text_fmt(s_upd_lbl, "Agg. %02d:%02d", t.tm_hour, t.tm_min);
        } else {
            lv_label_set_text(s_upd_lbl, "Open-Meteo");
        }
    }

    if (!wx.valid) {
        return;
    }

    lv_label_set_text_fmt(s_temp_lbl, "%.1f°C", wx.temp_c);
    lv_label_set_text(s_cond_lbl, hub_weather_code_to_it(wx.weather_code));
    lv_label_set_text(s_badge_lbl, wmo_badge(wx.weather_code, wx.is_day));
    lv_obj_set_style_text_color(s_badge_lbl, wmo_color(wx.weather_code, wx.is_day), 0);

    lv_label_set_text_fmt(s_feels_lbl, "Percepita: %.1f°", wx.feels_like_c);
    lv_label_set_text_fmt(s_hum_lbl, "Umidita: %d%%", wx.humidity_pct);
    lv_label_set_text_fmt(s_wind_lbl, "Vento: %.0f km/h", wx.wind_kmh);

    for (int i = 0; i < HUB_WEATHER_DAYS; ++i) {
        lv_label_set_text(s_day_name[i], wx.daily[i].day_short[0] ? wx.daily[i].day_short : "---");
        lv_label_set_text(s_day_cond[i], wmo_badge(wx.daily[i].weather_code, true));
        lv_obj_set_style_text_color(s_day_cond[i], wmo_color(wx.daily[i].weather_code, true), 0);
        lv_label_set_text_fmt(s_day_temp[i], "%.0f° / %.0f°", wx.daily[i].temp_max, wx.daily[i].temp_min);
        lv_label_set_text_fmt(s_day_rain[i], "Piog. %u%%", wx.daily[i].precip_prob);
    }
}
