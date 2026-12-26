#include "ui_internal.h"

#include <stdio.h>
#include <string.h>
#include "hub_devices.h"

#define MAX_ROOMS 5

static const char *const k_rooms[MAX_ROOMS] = {
    "Tutti", "Soggiorno", "Camera", "Cucina", "Ufficio"
};

static uint8_t s_selected_room = 0;
static lv_obj_t *s_room_btns[MAX_ROOMS];
static lv_obj_t *s_grid = NULL;
static lv_obj_t *s_modal = NULL;
static lv_obj_t *s_modal_title = NULL;
static lv_obj_t *s_modal_val = NULL;
static lv_obj_t *s_modal_slider = NULL;
static char s_modal_dev_id[20] = {0};
static hub_device_type_t s_modal_dev_type = HUB_DEV_DIMMER;

static hub_device_t s_cached[HUB_MAX_DEVICES];
static uint8_t s_cached_count = 0;

static void rebuild_device_cards(void);

static void room_btn_cb(lv_event_t *e)
{
    s_selected_room = (uint8_t)(uintptr_t)lv_event_get_user_data(e);
    for (int i = 0; i < MAX_ROOMS; ++i) {
        bool act = (i == s_selected_room);
        lv_obj_set_style_bg_color(s_room_btns[i], act ? UI_COL_ACCENT : UI_COL_SURFACE, 0);
        lv_obj_set_style_text_color(s_room_btns[i], act ? lv_color_hex(0x041A15) : UI_COL_MUTED, 0);
    }
    rebuild_device_cards();
}

static void modal_close_cb(lv_event_t *e)
{
    (void)e;
    if (s_modal) {
        lv_obj_add_flag(s_modal, LV_OBJ_FLAG_HIDDEN);
    }
}

static void modal_slider_cb(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    int32_t val = lv_slider_get_value(s_modal_slider);

    if (s_modal_dev_type == HUB_DEV_THERMOSTAT) {
        lv_label_set_text_fmt(s_modal_val, "%.1f°C", val / 10.0f);
    } else {
        lv_label_set_text_fmt(s_modal_val, "%ld%%", (long)val);
    }

    if (code == LV_EVENT_RELEASED && s_modal_dev_id[0] != '\0') {
        bool on = (s_modal_dev_type == HUB_DEV_THERMOSTAT) ? true : (val > 0);
        hub_devices_set(s_modal_dev_id, on, (int16_t)val, true);
        rebuild_device_cards();
    }
}

static void open_level_modal(const hub_device_t *dev)
{
    if (!s_modal || !dev) {
        return;
    }
    strlcpy(s_modal_dev_id, dev->id, sizeof(s_modal_dev_id));
    s_modal_dev_type = dev->type;
    lv_label_set_text(s_modal_title, dev->name);

    if (dev->type == HUB_DEV_THERMOSTAT) {
        lv_slider_set_range(s_modal_slider, 150, 270);
        int16_t v = (dev->level >= 150 && dev->level <= 270) ? dev->level : 210;
        lv_slider_set_value(s_modal_slider, v, LV_ANIM_OFF);
        lv_label_set_text_fmt(s_modal_val, "%.1f°C", v / 10.0f);
    } else {
        lv_slider_set_range(s_modal_slider, 0, 100);
        int16_t v = (dev->level >= 0 && dev->level <= 100) ? dev->level : 80;
        lv_slider_set_value(s_modal_slider, v, LV_ANIM_OFF);
        lv_label_set_text_fmt(s_modal_val, "%d%%", v);
    }

    lv_obj_remove_flag(s_modal, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_modal);
}

static void dev_card_click_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= s_cached_count) {
        return;
    }
    if (s_cached[idx].type == HUB_DEV_SENSOR) {
        return;
    }
    hub_devices_toggle(s_cached[idx].id);
    rebuild_device_cards();
}

static void dev_tune_click_cb(lv_event_t *e)
{
    int idx = (int)(intptr_t)lv_event_get_user_data(e);
    if (idx < 0 || idx >= s_cached_count) {
        return;
    }
    open_level_modal(&s_cached[idx]);
}

static const char *device_icon_sym(hub_device_type_t t)
{
    switch (t) {
    case HUB_DEV_LIGHT:
    case HUB_DEV_DIMMER:     return LV_SYMBOL_CHARGE;
    case HUB_DEV_PLUG:       return LV_SYMBOL_POWER;
    case HUB_DEV_THERMOSTAT: return LV_SYMBOL_SETTINGS;
    case HUB_DEV_SENSOR:     return LV_SYMBOL_EYE_OPEN;
    default:                 return LV_SYMBOL_BULLET;
    }
}

static void rebuild_device_cards(void)
{
    if (!s_grid) {
        return;
    }
    s_cached_count = hub_devices_get_all(s_cached, HUB_MAX_DEVICES);
    lv_obj_clean(s_grid);

    const ui_styles_t *st = ui_theme_get();
    for (uint8_t i = 0; i < s_cached_count; ++i) {
        const hub_device_t *d = &s_cached[i];
        if (s_selected_room != 0 && strcasecmp(d->room, k_rooms[s_selected_room]) != 0) {
            continue;
        }

        bool is_on = (d->type != HUB_DEV_SENSOR) && d->state;
        lv_obj_t *card = lv_obj_create(s_grid);
        lv_obj_add_style(card, is_on ? &st->card_active : &st->card, 0);
        lv_obj_set_size(card, 218, 108);
        lv_obj_remove_flag(card, LV_OBJ_FLAG_SCROLLABLE);
        lv_obj_add_flag(card, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_add_event_cb(card, dev_card_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);

        // Top row: icon + protocol badge
        lv_obj_t *ico = lv_label_create(card);
        lv_label_set_text(ico, device_icon_sym(d->type));
        lv_obj_set_style_text_font(ico, &lv_font_montserrat_16, 0);
        lv_obj_set_style_text_color(ico, is_on ? UI_COL_ACCENT : UI_COL_MUTED, 0);
        lv_obj_align(ico, LV_ALIGN_TOP_LEFT, 0, 0);

        lv_obj_t *proto = lv_label_create(card);
        lv_label_set_text(proto, hub_device_proto_str(d->proto));
        lv_obj_set_style_text_font(proto, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(proto, d->proto == HUB_PROTO_THREAD ? UI_COL_CYAN : UI_COL_MUTED, 0);
        lv_obj_align(proto, LV_ALIGN_TOP_RIGHT, 0, 0);

        // Device name
        lv_obj_t *name = lv_label_create(card);
        lv_label_set_text(name, d->name);
        lv_label_set_long_mode(name, LV_LABEL_LONG_DOT);
        lv_obj_set_width(name, 190);
        lv_obj_set_style_text_font(name, &lv_font_montserrat_14, 0);
        lv_obj_set_style_text_color(name, UI_COL_TEXT, 0);
        lv_obj_align(name, LV_ALIGN_LEFT_MID, 0, -2);

        // Bottom status + optional slider button
        lv_obj_t *val = lv_label_create(card);
        lv_obj_set_style_text_font(val, &lv_font_montserrat_14, 0);
        if (d->type == HUB_DEV_SENSOR) {
            lv_label_set_text_fmt(val, "%.1f°C · %.0f%%", d->metric_a, d->metric_b);
            lv_obj_set_style_text_color(val, UI_COL_CYAN, 0);
        } else if (d->type == HUB_DEV_THERMOSTAT) {
            lv_label_set_text_fmt(val, "%s · %.1f°C", is_on ? "ON" : "OFF", d->level / 10.0f);
            lv_obj_set_style_text_color(val, is_on ? UI_COL_AMBER : UI_COL_MUTED, 0);
        } else if (d->type == HUB_DEV_DIMMER) {
            lv_label_set_text_fmt(val, "%s · %d%%", is_on ? "ON" : "OFF", d->level);
            lv_obj_set_style_text_color(val, is_on ? UI_COL_ACCENT : UI_COL_MUTED, 0);
        } else {
            lv_label_set_text(val, is_on ? "ACCESO" : "SPENTO");
            lv_obj_set_style_text_color(val, is_on ? UI_COL_ACCENT : UI_COL_MUTED, 0);
        }
        lv_obj_align(val, LV_ALIGN_BOTTOM_LEFT, 0, 2);

        if (d->type == HUB_DEV_DIMMER || d->type == HUB_DEV_THERMOSTAT) {
            lv_obj_t *tune = lv_button_create(card);
            lv_obj_set_size(tune, 44, 28);
            lv_obj_set_style_radius(tune, 8, 0);
            lv_obj_set_style_bg_color(tune, UI_COL_SURFACE_ALT, 0);
            lv_obj_set_style_border_color(tune, UI_COL_BORDER, 0);
            lv_obj_set_style_border_width(tune, 1, 0);
            lv_obj_align(tune, LV_ALIGN_BOTTOM_RIGHT, 0, 2);
            lv_obj_add_event_cb(tune, dev_tune_click_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);

            lv_obj_t *tl = lv_label_create(tune);
            lv_label_set_text(tl, LV_SYMBOL_EDIT);
            lv_obj_set_style_text_font(tl, &lv_font_montserrat_12, 0);
            lv_obj_set_style_text_color(tl, UI_COL_TEXT, 0);
            lv_obj_center(tl);
        }
    }
}

void ui_page_devices_create(lv_obj_t *parent)
{
    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(parent, 10, 0);
    lv_obj_set_style_pad_row(parent, 8, 0);
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    /* ---------- Room Filter Pills ---------- */
    lv_obj_t *bar = lv_obj_create(parent);
    lv_obj_remove_style_all(bar);
    lv_obj_set_size(bar, 460, 36);
    lv_obj_set_flex_flow(bar, LV_FLEX_FLOW_ROW);
    lv_obj_set_style_pad_column(bar, 6, 0);
    lv_obj_set_scrollbar_mode(bar, LV_SCROLLBAR_MODE_OFF);

    for (int i = 0; i < MAX_ROOMS; ++i) {
        lv_obj_t *b = lv_button_create(bar);
        lv_obj_set_size(b, LV_SIZE_CONTENT, 32);
        lv_obj_set_style_radius(b, LV_RADIUS_CIRCLE, 0);
        lv_obj_set_style_pad_hor(b, 12, 0);
        lv_obj_set_style_bg_color(b, i == 0 ? UI_COL_ACCENT : UI_COL_SURFACE, 0);
        lv_obj_set_style_border_color(b, UI_COL_BORDER, 0);
        lv_obj_set_style_border_width(b, 1, 0);
        lv_obj_add_event_cb(b, room_btn_cb, LV_EVENT_CLICKED, (void *)(uintptr_t)i);

        lv_obj_t *l = lv_label_create(b);
        lv_label_set_text(l, k_rooms[i]);
        lv_obj_set_style_text_font(l, &lv_font_montserrat_12, 0);
        lv_obj_set_style_text_color(l, i == 0 ? lv_color_hex(0x041A15) : UI_COL_MUTED, 0);
        lv_obj_center(l);
        s_room_btns[i] = b;
    }

    /* ---------- 2-Column Scrollable Device Grid ---------- */
    s_grid = lv_obj_create(parent);
    lv_obj_remove_style_all(s_grid);
    lv_obj_set_size(s_grid, 460, UI_CONTENT_H - 64);
    lv_obj_set_flex_flow(s_grid, LV_FLEX_FLOW_ROW_WRAP);
    lv_obj_set_flex_align(s_grid, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(s_grid, 10, 0);
    lv_obj_set_style_pad_column(s_grid, 8, 0);
    lv_obj_set_scrollbar_mode(s_grid, LV_SCROLLBAR_MODE_AUTO);

    /* ---------- Dimmer / Thermostat Slider Modal ---------- */
    const ui_styles_t *st = ui_theme_get();
    s_modal = lv_obj_create(lv_screen_active());
    lv_obj_add_style(s_modal, &st->card, 0);
    lv_obj_set_size(s_modal, 380, 210);
    lv_obj_center(s_modal);
    lv_obj_set_style_border_color(s_modal, UI_COL_ACCENT, 0);
    lv_obj_set_style_border_width(s_modal, 2, 0);
    lv_obj_add_flag(s_modal, LV_OBJ_FLAG_HIDDEN);

    s_modal_title = lv_label_create(s_modal);
    lv_label_set_text(s_modal_title, "Regola");
    lv_obj_set_style_text_font(s_modal_title, &lv_font_montserrat_16, 0);
    lv_obj_set_style_text_color(s_modal_title, UI_COL_TEXT, 0);
    lv_obj_align(s_modal_title, LV_ALIGN_TOP_LEFT, 4, 4);

    s_modal_val = lv_label_create(s_modal);
    lv_label_set_text(s_modal_val, "80%");
    lv_obj_set_style_text_font(s_modal_val, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(s_modal_val, UI_COL_ACCENT, 0);
    lv_obj_align(s_modal_val, LV_ALIGN_TOP_RIGHT, -4, 0);

    s_modal_slider = lv_slider_create(s_modal);
    lv_obj_set_size(s_modal_slider, 330, 18);
    lv_obj_align(s_modal_slider, LV_ALIGN_CENTER, 0, 4);
    lv_obj_set_style_bg_color(s_modal_slider, UI_COL_SURFACE_ALT, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s_modal_slider, UI_COL_ACCENT, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s_modal_slider, UI_COL_TEXT, LV_PART_KNOB);
    lv_obj_add_event_cb(s_modal_slider, modal_slider_cb, LV_EVENT_VALUE_CHANGED, NULL);
    lv_obj_add_event_cb(s_modal_slider, modal_slider_cb, LV_EVENT_RELEASED, NULL);

    lv_obj_t *close_btn = lv_button_create(s_modal);
    lv_obj_add_style(close_btn, &st->btn_primary, 0);
    lv_obj_set_size(close_btn, 140, 40);
    lv_obj_align(close_btn, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_event_cb(close_btn, modal_close_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *cl = lv_label_create(close_btn);
    lv_label_set_text(cl, "Chiudi");
    lv_obj_set_style_text_font(cl, &lv_font_montserrat_14, 0);
    lv_obj_center(cl);

    rebuild_device_cards();
}

void ui_page_devices_update(void)
{
    static hub_device_t latest[HUB_MAX_DEVICES];
    uint8_t n = hub_devices_get_all(latest, HUB_MAX_DEVICES);
    if (n != s_cached_count || memcmp(latest, s_cached, n * sizeof(hub_device_t)) != 0) {
        rebuild_device_cards();
    }
}
