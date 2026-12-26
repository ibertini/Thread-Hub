#include "ui_internal.h"

#include <math.h>
#include <stdio.h>
#include <time.h>
#include "hub_services.h"

static uint8_t s_selected_idx = 0;
static lv_obj_t *s_hdr_status = NULL;
static lv_obj_t *s_chart_name = NULL;
static lv_obj_t *s_chart_price = NULL;
static lv_obj_t *s_chart_chg = NULL;
static lv_obj_t *s_chart = NULL;
static lv_chart_series_t *s_series = NULL;

static lv_obj_t *s_row_cards[HUB_MAX_TICKERS];
static lv_obj_t *s_row_names[HUB_MAX_TICKERS];
static lv_obj_t *s_row_prices[HUB_MAX_TICKERS];
static lv_obj_t *s_row_pcts[HUB_MAX_TICKERS];

static void refresh_btn_cb(lv_event_t *e)
{
    (void)e;
    hub_services_request_markets_refresh();
    if (s_hdr_status) {
        lv_label_set_text(s_hdr_status, "Aggiornamento...");
    }
}

static void select_ticker_cb(lv_event_t *e)
{
    s_selected_idx = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    ui_page_markets_update();
}

void ui_page_markets_create(lv_obj_t *parent)
{
    const ui_styles_t *st = ui_theme_get();

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(parent, 10, 0);
    lv_obj_set_style_pad_row(parent, 8, 0);
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    /* ---------- Header Row ---------- */
    lv_obj_t *hdr = lv_obj_create(parent);
    lv_obj_remove_style_all(hdr);
    lv_obj_set_size(hdr, 460, 32);

    s_hdr_status = lv_label_create(hdr);
    lv_label_set_text(s_hdr_status, "Indici Principali · Yahoo Finance");
    lv_obj_set_style_text_font(s_hdr_status, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_hdr_status, UI_COL_MUTED, 0);
    lv_obj_align(s_hdr_status, LV_ALIGN_LEFT_MID, 2, 0);

    lv_obj_t *ref_btn = lv_button_create(hdr);
    lv_obj_add_style(ref_btn, &st->btn_secondary, 0);
    lv_obj_set_size(ref_btn, 104, 30);
    lv_obj_align(ref_btn, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_obj_add_event_cb(ref_btn, refresh_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *rl = lv_label_create(ref_btn);
    lv_label_set_text(rl, LV_SYMBOL_REFRESH " Agg.");
    lv_obj_set_style_text_font(rl, &lv_font_montserrat_12, 0);
    lv_obj_center(rl);

    /* ---------- Selected Index Hero + Sparkline Chart ---------- */
    lv_obj_t *hero = lv_obj_create(parent);
    lv_obj_add_style(hero, &st->card, 0);
    lv_obj_set_size(hero, 460, 126);
    lv_obj_remove_flag(hero, LV_OBJ_FLAG_SCROLLABLE);

    s_chart_name = lv_label_create(hero);
    lv_label_set_text(s_chart_name, "FTSE MIB");
    lv_obj_set_style_text_font(s_chart_name, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_chart_name, UI_COL_TEXT, 0);
    lv_obj_align(s_chart_name, LV_ALIGN_TOP_LEFT, 0, 0);

    s_chart_price = lv_label_create(hero);
    lv_label_set_text(s_chart_price, "---");
    lv_obj_set_style_text_font(s_chart_price, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(s_chart_price, UI_COL_TEXT, 0);
    lv_obj_align(s_chart_price, LV_ALIGN_LEFT_MID, 0, 4);

    s_chart_chg = lv_label_create(hero);
    lv_label_set_text(s_chart_chg, "+0.00% (1M trend)");
    lv_obj_set_style_text_font(s_chart_chg, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_chart_chg, UI_COL_ACCENT, 0);
    lv_obj_align(s_chart_chg, LV_ALIGN_BOTTOM_LEFT, 0, 2);

    s_chart = lv_chart_create(hero);
    lv_obj_set_size(s_chart, 215, 96);
    lv_obj_align(s_chart, LV_ALIGN_RIGHT_MID, 0, 0);
    lv_chart_set_type(s_chart, LV_CHART_TYPE_LINE);
    lv_chart_set_point_count(s_chart, HUB_SPARKLINE_POINTS);
    lv_chart_set_div_line_count(s_chart, 3, 0);
    lv_chart_set_axis_range(s_chart, LV_CHART_AXIS_PRIMARY_Y, 0, 100);
    lv_obj_set_style_bg_color(s_chart, lv_color_hex(0x0A0F18), 0);
    lv_obj_set_style_border_color(s_chart, lv_color_hex(0x1C283B), 0);
    lv_obj_set_style_border_width(s_chart, 1, 0);
    lv_obj_set_style_line_color(s_chart, lv_color_hex(0x1A2434), LV_PART_MAIN);
    lv_obj_set_style_size(s_chart, 0, 0, LV_PART_INDICATOR);
    lv_obj_set_style_line_width(s_chart, 3, LV_PART_ITEMS);
    s_series = lv_chart_add_series(s_chart, UI_COL_ACCENT, LV_CHART_AXIS_PRIMARY_Y);

    /* ---------- 6-Index Grid (2 columns x 3 rows) ---------- */
    lv_obj_t *grid = lv_obj_create(parent);
    lv_obj_remove_style_all(grid);
    lv_obj_set_size(grid, 460, 184);
    lv_obj_set_flex_flow(grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(grid, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(grid, 6, 0);
    lv_obj_set_style_pad_column(grid, 8, 0);
    lv_obj_remove_flag(grid, LV_OBJ_FLAG_SCROLLABLE);

    for (int i = 0; i < HUB_MAX_TICKERS; ++i) {
        lv_obj_t *c = lv_obj_create(grid);
        lv_obj_add_style(c, &st->card, 0);
        lv_obj_set_size(c, 224, 56);
        lv_obj_set_style_pad_hor(c, 10, 0);
        lv_obj_set_style_pad_ver(c, 6, 0);
        lv_obj_remove_flag(c, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(c, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(c, select_ticker_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);

        s_row_names[i] = lv_label_create(c);
        lv_label_set_text(s_row_names[i], "---");
        lv_obj_set_style_text_font(s_row_names[i], &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(s_row_names[i], UI_COL_TEXT, 0);
        lv_obj_align(s_row_names[i], LV_ALIGN_TOP_LEFT, 0, 0);

        s_row_prices[i] = lv_label_create(c);
        lv_label_set_text(s_row_prices[i], "--");
        lv_obj_set_style_text_font(s_row_prices[i], &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(s_row_prices[i], UI_COL_MUTED, 0);
        lv_obj_align(s_row_prices[i], LV_ALIGN_BOTTOM_LEFT, 0, 0);

        s_row_pcts[i] = lv_label_create(c);
        lv_label_set_text(s_row_pcts[i], "--%");
        lv_obj_set_style_text_font(s_row_pcts[i], &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(s_row_pcts[i], UI_COL_ACCENT, 0);
        lv_obj_align(s_row_pcts[i], LV_ALIGN_RIGHT_MID, 0, 0);

        s_row_cards[i] = c;
    }
}

void ui_page_markets_update(void)
{
    static hub_markets_data_t mkt;
    hub_services_get_markets(&mkt);

    if (s_hdr_status) {
        if (mkt.fetching) {
            lv_label_set_text(s_hdr_status, "Aggiornamento mercati...");
        } else if (mkt.updated_at > 0) {
            struct tm t = {0};
            localtime_r(&mkt.updated_at, &t);
            lv_label_set_text_fmt(s_hdr_status, "Aggiornato alle %02d:%02d", t.tm_hour, t.tm_min);
        } else {
            lv_label_set_text(s_hdr_status, "In attesa connessione Wi-Fi...");
        }
    }

    for (int i = 0; i < HUB_MAX_TICKERS; ++i) {
        const hub_market_item_t *it = &mkt.items[i];
        bool sel = (i == s_selected_idx);
        lv_obj_set_style_border_color(s_row_cards[i], sel ? UI_COL_CYAN : UI_COL_BORDER, 0);
        lv_obj_set_style_border_width(s_row_cards[i], sel ? 2 : 1, 0);

        lv_label_set_text(s_row_names[i], it->label[0] ? it->label : it->symbol);
        if (it->valid) {
            lv_label_set_text_fmt(s_row_prices[i], "%.2f", it->price);
            lv_label_set_text_fmt(s_row_pcts[i], "%+.2f%%", it->change_pct);
            lv_obj_set_style_text_color(s_row_pcts[i], it->change_pct >= 0.0 ? UI_COL_ACCENT : UI_COL_RED, 0);
        } else {
            lv_label_set_text(s_row_prices[i], "--");
            lv_label_set_text(s_row_pcts[i], "--");
            lv_obj_set_style_text_color(s_row_pcts[i], UI_COL_MUTED, 0);
        }
    }

    // Update top hero chart for selected ticker
    const hub_market_item_t *cur = &mkt.items[s_selected_idx < HUB_MAX_TICKERS ? s_selected_idx : 0];
    lv_label_set_text(s_chart_name, cur->label[0] ? cur->label : cur->symbol);
    if (cur->valid) {
        lv_color_t trend_col = cur->change_pct >= 0.0 ? UI_COL_ACCENT : UI_COL_RED;
        lv_label_set_text_fmt(s_chart_price, "%.2f", cur->price);
        lv_label_set_text_fmt(s_chart_chg, "%+.2f%%  (%+.1f)", cur->change_pct, cur->change_abs);
        lv_obj_set_style_text_color(s_chart_chg, trend_col, 0);
        lv_chart_set_series_color(s_chart, s_series, trend_col);

        if (cur->sparkline_count >= 2) {
            float lo = cur->sparkline[0], hi = cur->sparkline[0];
            for (uint8_t k = 1; k < cur->sparkline_count; ++k) {
                if (cur->sparkline[k] < lo) lo = cur->sparkline[k];
                if (cur->sparkline[k] > hi) hi = cur->sparkline[k];
            }
            float span = (hi - lo) > 0.0001f ? (hi - lo) : 1.0f;
            lv_chart_set_point_count(s_chart, cur->sparkline_count);
            for (uint8_t k = 0; k < cur->sparkline_count; ++k) {
                int32_t norm = (int32_t)(((cur->sparkline[k] - lo) / span) * 84.0f) + 8;
                lv_chart_set_series_value_by_id(s_chart, s_series, k, norm);
            }
            lv_chart_refresh(s_chart);
        }
    } else {
        lv_label_set_text(s_chart_price, "---");
        lv_label_set_text(s_chart_chg, "Dati non disponibili");
        lv_obj_set_style_text_color(s_chart_chg, UI_COL_MUTED, 0);
    }
}
