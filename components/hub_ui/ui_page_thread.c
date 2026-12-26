#include "ui_internal.h"

#include <stdio.h>
#include <string.h>
#include "hub_thread_br.h"
#include "hub_wifi.h"

static lv_obj_t *s_role_lbl = NULL;
static lv_obj_t *s_net_lbl = NULL;
static lv_obj_t *s_mesh_lbl = NULL;
static lv_obj_t *s_ipv6_lbl = NULL;
static lv_obj_t *s_portal_lbl = NULL;
static lv_obj_t *s_action_msg = NULL;
static lv_obj_t *s_toggle_lbl = NULL;

static void pair_btn_cb(lv_event_t *e)
{
    (void)e;
    esp_err_t err = hub_thread_br_open_commissioning("J01NME", 180);
    if (s_action_msg) {
        lv_label_set_text(s_action_msg, err == ESP_OK
                          ? "Pairing aperto 180s (PSKd: J01NME)"
                          : "Avvia Thread prima del pairing");
    }
}

static void toggle_btn_cb(lv_event_t *e)
{
    (void)e;
    static hub_thread_status_t st;
    hub_thread_br_get_status(&st);
    if (!st.stack_started) {
        if (hub_thread_br_init() != ESP_OK) {
            if (s_action_msg) {
                lv_label_set_text(s_action_msg, "Connetti Wi-Fi prima di avviare Thread");
            }
            return;
        }
        hub_thread_br_set_enabled(true);
        if (s_action_msg) {
            lv_label_set_text(s_action_msg, "Avvio Thread mesh...");
        }
    } else {
        hub_thread_br_set_enabled(!st.thread_enabled);
        if (s_action_msg) {
            lv_label_set_text(s_action_msg, st.thread_enabled ? "Thread in arresto..." : "Avvio Thread mesh...");
        }
    }
    ui_page_thread_update();
}

static void form_btn_cb(lv_event_t *e)
{
    (void)e;
    if (hub_thread_br_form_new_network() == ESP_OK) {
        if (s_action_msg) {
            lv_label_set_text(s_action_msg, "Nuova rete Thread creata!");
        }
    } else if (s_action_msg) {
        lv_label_set_text(s_action_msg, "Avvia prima Thread");
    }
    ui_page_thread_update();
}

void ui_page_thread_create(lv_obj_t *parent)
{
    const ui_styles_t *st = ui_theme_get();

    lv_obj_set_flex_flow(parent, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_style_pad_all(parent, 12, 0);
    lv_obj_set_style_pad_row(parent, 10, 0);
    lv_obj_remove_flag(parent, LV_OBJ_FLAG_SCROLLABLE);

    /* ---------- Thread / Matter Status Hero Card ---------- */
    lv_obj_t *hero = lv_obj_create(parent);
    lv_obj_add_style(hero, &st->card, 0);
    lv_obj_set_size(hero, 456, 152);
    lv_obj_remove_flag(hero, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *h_title = lv_label_create(hero);
    lv_label_set_text(h_title, "OPENTHREAD BORDER ROUTER");
    lv_obj_set_style_text_font(h_title, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(h_title, UI_COL_CYAN, 0);
    lv_obj_align(h_title, LV_ALIGN_TOP_LEFT, 0, 0);

    s_role_lbl = lv_label_create(hero);
    lv_label_set_text(s_role_lbl, "DISABLED");
    lv_obj_set_style_text_font(s_role_lbl, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(s_role_lbl, UI_COL_ACCENT, 0);
    lv_obj_align(s_role_lbl, LV_ALIGN_TOP_LEFT, 0, 20);

    s_net_lbl = lv_label_create(hero);
    lv_label_set_text(s_net_lbl, "Rete: ---  |  Ch: --  |  PAN: ----");
    lv_obj_set_style_text_font(s_net_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_net_lbl, UI_COL_TEXT, 0);
    lv_obj_align(s_net_lbl, LV_ALIGN_LEFT_MID, 0, 12);

    s_mesh_lbl = lv_label_create(hero);
    lv_label_set_text(s_mesh_lbl, "NAT64: OFF  |  Vicini: 0  |  Figli: 0");
    lv_obj_set_style_text_font(s_mesh_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_mesh_lbl, UI_COL_MUTED, 0);
    lv_obj_align(s_mesh_lbl, LV_ALIGN_BOTTOM_LEFT, 0, -22);

    s_ipv6_lbl = lv_label_create(hero);
    lv_label_set_text(s_ipv6_lbl, "Mesh IPv6: --");
    lv_label_set_long_mode(s_ipv6_lbl, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_ipv6_lbl, 430);
    lv_obj_set_style_text_font(s_ipv6_lbl, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_ipv6_lbl, UI_COL_MUTED, 0);
    lv_obj_align(s_ipv6_lbl, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    /* ---------- Home Assistant / Matter Info Card ---------- */
    lv_obj_t *info = lv_obj_create(parent);
    lv_obj_add_style(info, &st->card, 0);
    lv_obj_set_size(info, 456, 94);
    lv_obj_remove_flag(info, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *it = lv_label_create(info);
    lv_label_set_text(it, "OTBR REST API & PORTALE MATTER / WEB");
    lv_obj_set_style_text_font(it, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(it, UI_COL_AMBER, 0);
    lv_obj_align(it, LV_ALIGN_TOP_LEFT, 0, 0);

    s_portal_lbl = lv_label_create(info);
    lv_label_set_text(s_portal_lbl, "http://thread-hub.local  (connetti Wi-Fi)");
    lv_obj_set_style_text_font(s_portal_lbl, &lv_font_montserrat_14, 0);
    lv_obj_set_style_text_color(s_portal_lbl, UI_COL_TEXT, 0);
    lv_obj_align(s_portal_lbl, LV_ALIGN_LEFT_MID, 0, 4);

    s_action_msg = lv_label_create(info);
    lv_label_set_text(s_action_msg, "Dataset TLV esportabile via Web UI o /node/dataset/active");
    lv_obj_set_style_text_font(s_action_msg, &lv_font_montserrat_12, 0);
    lv_obj_set_style_text_color(s_action_msg, UI_COL_MUTED, 0);
    lv_obj_align(s_action_msg, LV_ALIGN_BOTTOM_LEFT, 0, 0);

    /* ---------- Action Buttons Row ---------- */
    lv_obj_t *row = lv_obj_create(parent);
    lv_obj_remove_style_all(row);
    lv_obj_set_size(row, 456, 60);
    lv_obj_set_flex_flow(row, LV_FLEX_FLOW_ROW);
    lv_obj_set_flex_align(row, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

    lv_obj_t *b_pair = lv_button_create(row);
    lv_obj_add_style(b_pair, &st->btn_primary, 0);
    lv_obj_set_size(b_pair, 146, 52);
    lv_obj_add_event_cb(b_pair, pair_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lp = lv_label_create(b_pair);
    lv_label_set_text(lp, "Pairing 180s");
    lv_obj_set_style_text_font(lp, &lv_font_montserrat_14, 0);
    lv_obj_center(lp);

    lv_obj_t *b_tog = lv_button_create(row);
    lv_obj_add_style(b_tog, &st->btn_secondary, 0);
    lv_obj_set_size(b_tog, 146, 52);
    lv_obj_add_event_cb(b_tog, toggle_btn_cb, LV_EVENT_CLICKED, NULL);
    s_toggle_lbl = lv_label_create(b_tog);
    lv_label_set_text(s_toggle_lbl, "Ferma");
    lv_obj_set_style_text_font(s_toggle_lbl, &lv_font_montserrat_14, 0);
    lv_obj_center(s_toggle_lbl);

    lv_obj_t *b_form = lv_button_create(row);
    lv_obj_add_style(b_form, &st->btn_danger, 0);
    lv_obj_set_size(b_form, 146, 52);
    lv_obj_add_event_cb(b_form, form_btn_cb, LV_EVENT_CLICKED, NULL);
    lv_obj_t *lf = lv_label_create(b_form);
    lv_label_set_text(lf, "Nuova Rete");
    lv_obj_set_style_text_font(lf, &lv_font_montserrat_14, 0);
    lv_obj_center(lf);
}

void ui_page_thread_update(void)
{
    static hub_thread_status_t thr;
    static hub_wifi_status_t wifi;
    hub_thread_br_get_status(&thr);

    bool ok = (strcmp(thr.role, "Leader") == 0 || strcmp(thr.role, "Router") == 0);
    lv_label_set_text(s_role_lbl, thr.role);
    lv_obj_set_style_text_color(s_role_lbl, ok ? UI_COL_ACCENT : (thr.thread_enabled ? UI_COL_AMBER : UI_COL_MUTED), 0);

    lv_label_set_text_fmt(s_net_lbl, "%s  ·  Ch %u  ·  PAN 0x%04X",
                          thr.network_name[0] ? thr.network_name : "---", thr.channel, thr.pan_id);
    lv_label_set_text_fmt(s_mesh_lbl, "NAT64: %s  ·  Vicini: %u  ·  Figli: %u",
                          thr.nat64_active ? "ATTIVO" : "OFF", thr.neighbor_count, thr.child_count);
    lv_label_set_text_fmt(s_ipv6_lbl, "IPv6: %s", thr.mesh_local_ip[0] ? thr.mesh_local_ip : "--");

    if (s_toggle_lbl) {
        lv_label_set_text(s_toggle_lbl, thr.thread_enabled ? "Ferma Thread" : "Avvia Thread");
    }

    hub_wifi_get_status(&wifi);
    if (s_portal_lbl) {
        if (wifi.connected) {
            lv_label_set_text_fmt(s_portal_lbl, "http://%s  (thread-hub.local)", wifi.ip_str);
        } else if (wifi.ap_active) {
            lv_label_set_text_fmt(s_portal_lbl, "Setup AP: %s -> http://192.168.4.1", wifi.ap_ssid);
        } else {
            lv_label_set_text(s_portal_lbl, "Wi-Fi disconnesso");
        }
    }
}
