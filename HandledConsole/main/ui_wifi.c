#include "ui_wifi.h"

#include "ui_nav.h"
#include "ui_settings.h"
#include "ui_status_bar.h"
#include "ui_theme.h"

#include "net_service.h"
#include "settings.h"

#include "esp_log.h"

#include <stdio.h>
#include <string.h>

#define TAG "ui_wifi"

/* Written by this page, read by the AI firmware (docs/09 §9.2). */
#define KEY_AI_TLS_SKIP "ai.tls_skip"

typedef struct {
    lv_obj_t *scr;
    lv_obj_t *status_lbl;
    lv_obj_t *detail_lbl;
    lv_obj_t *prov_btn;
    lv_obj_t *clear_btn;
    lv_timer_t *timer;
    bool confirm_clear;
} wifi_page_t;

static void set_text(lv_obj_t *lbl, const char *text)
{
    if (lbl != NULL) {
        lv_label_set_text(lbl, text);
    }
}

static void page_update(wifi_page_t *pg)
{
    net_state_t st = net_service_state();

    switch (st) {
    case NET_STATE_ONLINE:
        set_text(pg->status_lbl, "状态：在线");
        set_text(pg->detail_lbl, net_service_ip());
        break;
    case NET_STATE_CONNECTED: {
        char buf[48];
        snprintf(buf, sizeof(buf), "状态：已连接\nIP %s", net_service_ip());
        set_text(pg->status_lbl, "状态：已连接");
        set_text(pg->detail_lbl, buf);
        break;
    }
    case NET_STATE_CONNECTING:
        set_text(pg->status_lbl, "状态：连接中…");
        set_text(pg->detail_lbl, "正在连接已保存的 Wi-Fi");
        break;
    case NET_STATE_PROVISIONING:
        set_text(pg->status_lbl, "状态：配网中");
        set_text(pg->detail_lbl,
                 "热点 ESP32-Handheld-XXXX\n手机浏览器打开 192.168.4.1");
        break;
    case NET_STATE_ERROR: {
        char buf[48];
        snprintf(buf, sizeof(buf), "错误码：%d", net_service_last_error());
        set_text(pg->status_lbl, "状态：网络错误");
        set_text(pg->detail_lbl, buf);
        break;
    }
    default:
        set_text(pg->status_lbl, "状态：未配置");
        set_text(pg->detail_lbl, "按“开始配网”用手机设置 Wi-Fi");
        break;
    }

    /* The provisioning button doubles as start/stop. */
    if (pg->prov_btn != NULL) {
        lv_obj_t *lbl = lv_obj_get_child(pg->prov_btn, 0);
        if (lbl != NULL) {
            lv_label_set_text(lbl, net_service_provisioning() ? "停止配网"
                                                              : "开始配网");
        }
    }
}

static void page_timer_cb(lv_timer_t *t)
{
    wifi_page_t *pg = (wifi_page_t *)t->user_data;
    if (pg != NULL) {
        page_update(pg);
    }
}

static void page_delete_cb(lv_event_t *e)
{
    wifi_page_t *pg = (wifi_page_t *)lv_event_get_user_data(e);
    if (pg == NULL) {
        return;
    }
    if (pg->timer != NULL) {
        lv_timer_del(pg->timer);
        pg->timer = NULL;
    }
    lv_mem_free(pg);
}

static void on_provision(lv_event_t *e)
{
    wifi_page_t *pg = (wifi_page_t *)lv_event_get_user_data(e);
    esp_err_t err;

    if (net_service_provisioning()) {
        err = net_service_provision_stop();
    } else {
        err = net_service_provision_start();
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "provision toggle failed: %s", esp_err_to_name(err));
        set_text(pg->detail_lbl, "配网启动失败，请确认 Wi-Fi 未占用");
    } else {
        page_update(pg);
    }
}

static void on_reconnect(lv_event_t *e)
{
    wifi_page_t *pg = (wifi_page_t *)lv_event_get_user_data(e);
    esp_err_t err = net_service_start();
    if (err == ESP_ERR_NOT_FOUND) {
        set_text(pg->detail_lbl, "还没有保存的 Wi-Fi，请先配网");
    } else if (err != ESP_OK) {
        set_text(pg->detail_lbl, "重新连接失败");
    } else {
        set_text(pg->detail_lbl, "正在重新连接…");
    }
}

static void on_clear(lv_event_t *e)
{
    wifi_page_t *pg = (wifi_page_t *)lv_event_get_user_data(e);

    if (!pg->confirm_clear) {
        pg->confirm_clear = true;
        lv_obj_t *lbl = lv_obj_get_child(pg->clear_btn, 0);
        if (lbl != NULL) {
            lv_label_set_text(lbl, "再按一次确认清除");
        }
        return;
    }

    pg->confirm_clear = false;
    esp_err_t err = net_service_clear_credentials();
    lv_obj_t *lbl = lv_obj_get_child(pg->clear_btn, 0);
    if (lbl != NULL) {
        lv_label_set_text(lbl, "清除 Wi-Fi");
    }
    set_text(pg->detail_lbl,
             err == ESP_OK ? "已清除 Wi-Fi，AI 固件将离线"
                           : "清除失败");
}

static void on_tls_switch(lv_event_t *e)
{
    lv_obj_t *sw = lv_event_get_target(e);
    bool on = lv_obj_has_state(sw, LV_STATE_CHECKED);
    settings_set_u8(KEY_AI_TLS_SKIP, on ? 1 : 0);
    ESP_LOGI(TAG, "ai.tls_skip=%d", on ? 1 : 0);
}

static void on_back(lv_event_t *e)
{
    (void)e;
    ui_settings_show();
}

void ui_wifi_show(void)
{
    lv_obj_t *scr = ui_screen_new();

    wifi_page_t *pg = lv_mem_alloc(sizeof(*pg));
    if (pg == NULL) {
        ESP_LOGE(TAG, "no memory for wifi page");
        return;
    }
    memset(pg, 0, sizeof(*pg));
    pg->scr = scr;
    lv_obj_add_event_cb(scr, page_delete_cb, LV_EVENT_DELETE, pg);

    ui_status_bar_create(scr);
    ui_title_create(scr, "网络");

    pg->status_lbl = lv_label_create(scr);
    lv_label_set_text(pg->status_lbl, "状态：未配置");
    lv_obj_set_style_text_font(pg->status_lbl, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(pg->status_lbl, ui_theme_text(), 0);
    lv_obj_align(pg->status_lbl, LV_ALIGN_TOP_LEFT, 22, UI_STATUS_BAR_H + 40);

    pg->detail_lbl = lv_label_create(scr);
    lv_label_set_text(pg->detail_lbl, "");
    lv_obj_set_style_text_font(pg->detail_lbl, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(pg->detail_lbl, ui_theme_text(), 0);
    lv_obj_set_width(pg->detail_lbl, 200);
    lv_label_set_long_mode(pg->detail_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_align(pg->detail_lbl, LV_ALIGN_TOP_LEFT, 22, UI_STATUS_BAR_H + 62);

    lv_obj_t *list = ui_list_create(scr, UI_STATUS_BAR_H + 108, 140);

    pg->prov_btn = ui_btn_create(list, "开始配网");
    lv_obj_set_size(pg->prov_btn, 200, 34);
    lv_obj_add_event_cb(pg->prov_btn, on_provision, LV_EVENT_CLICKED, pg);
    ui_list_add(list, pg->prov_btn);

    lv_obj_t *reconnect = ui_btn_create(list, "重新连接");
    lv_obj_set_size(reconnect, 200, 34);
    lv_obj_add_event_cb(reconnect, on_reconnect, LV_EVENT_CLICKED, pg);
    ui_list_add(list, reconnect);

    pg->clear_btn = ui_btn_create(list, "清除 Wi-Fi");
    lv_obj_set_size(pg->clear_btn, 200, 34);
    lv_obj_add_event_cb(pg->clear_btn, on_clear, LV_EVENT_CLICKED, pg);
    ui_list_add(list, pg->clear_btn);

    /* AI TLS switch (default on = skip verification, demo only). */
    uint8_t tls_skip = 1;
    settings_get_u8(KEY_AI_TLS_SKIP, &tls_skip);

    lv_obj_t *switch_row = lv_obj_create(list);
    lv_obj_set_size(switch_row, 200, 34);
    lv_obj_set_style_bg_opa(switch_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(switch_row, 0, 0);
    lv_obj_set_style_pad_all(switch_row, 0, 0);
    lv_obj_clear_flag(switch_row, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *tls_lbl = lv_label_create(switch_row);
    lv_label_set_text(tls_lbl, "AI 免证书校验");
    lv_obj_set_style_text_font(tls_lbl, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(tls_lbl, ui_theme_text(), 0);
    lv_obj_align(tls_lbl, LV_ALIGN_LEFT_MID, 0, 0);

    lv_obj_t *sw = lv_switch_create(switch_row);
    lv_obj_set_size(sw, 44, 22);
    lv_obj_align(sw, LV_ALIGN_RIGHT_MID, 0, 0);
    if (tls_skip) {
        lv_obj_add_state(sw, LV_STATE_CHECKED);
    }
    lv_obj_add_event_cb(sw, on_tls_switch, LV_EVENT_VALUE_CHANGED, NULL);
    ui_list_add(list, sw);

    lv_obj_t *back = ui_btn_create(list, "返回");
    lv_obj_set_size(back, 200, 34);
    lv_obj_add_event_cb(back, on_back, LV_EVENT_CLICKED, NULL);
    ui_list_add(list, back);

    page_update(pg);
    pg->timer = lv_timer_create(page_timer_cb, 1000, pg);

    ui_screen_load(scr);
    ESP_LOGI(TAG, "wifi settings shown");
}