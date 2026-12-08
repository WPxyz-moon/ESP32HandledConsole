#include "ui_system.h"

#include "ui_download.h"
#include "ui_nav.h"
#include "ui_settings.h"
#include "ui_status_bar.h"
#include "ui_theme.h"

#include "fw_role.h"
#include "net_service.h"
#include "ota_manager.h"
#include "settings.h"

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdio.h>
#include <string.h>

#define TAG "ui_system"

static bool s_confirm_reset;

static void on_download(lv_event_t *e)
{
    (void)e;
    ui_download_show();
}

static void on_reset(lv_event_t *e)
{
    lv_obj_t *btn = lv_event_get_target(e);

    if (!s_confirm_reset) {
        s_confirm_reset = true;
        lv_obj_t *lbl = lv_obj_get_child(btn, 0);
        if (lbl != NULL) {
            lv_label_set_text(lbl, "再按一次确认清除");
        }
        return;
    }

    ESP_LOGW(TAG, "factory reset requested");
    settings_erase_all();
    vTaskDelay(pdMS_TO_TICKS(200));
    esp_restart();
}

static void on_back(lv_event_t *e)
{
    (void)e;
    ui_settings_show();
}

void ui_system_show(void)
{
    lv_obj_t *scr = ui_screen_new();
    s_confirm_reset = false;

    ui_status_bar_create(scr);
    ui_title_create(scr, "系统");

    uint8_t mac[6] = { 0 };
    char mac_text[24] = "--";
    if (esp_read_mac(mac, ESP_MAC_WIFI_STA) == ESP_OK) {
        snprintf(mac_text, sizeof(mac_text), "%02X:%02X:%02X:%02X:%02X:%02X",
                 mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
    }

    char info[160];
    snprintf(info, sizeof(info),
             "角色：%s（%s）\nMAC：%s\n网络时间：%s",
             fw_role_name(fw_role_running()),
             ota_manager_running_label(),
             mac_text,
             net_service_time_synced() ? "已同步" : "未同步");

    lv_obj_t *info_lbl = lv_label_create(scr);
    lv_label_set_text(info_lbl, info);
    lv_obj_set_style_text_font(info_lbl, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(info_lbl, ui_theme_text(), 0);
    lv_obj_set_width(info_lbl, 200);
    lv_label_set_long_mode(info_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_align(info_lbl, LV_ALIGN_TOP_LEFT, 22, UI_STATUS_BAR_H + 38);

    lv_obj_t *list = ui_list_create(scr, UI_STATUS_BAR_H + 104, 140);

    lv_obj_t *dl = ui_btn_create(list, "游戏下载");
    lv_obj_set_size(dl, 200, 34);
    lv_obj_add_event_cb(dl, on_download, LV_EVENT_CLICKED, NULL);
    ui_list_add(list, dl);

    lv_obj_t *reset = ui_btn_create(list, "恢复出厂设置");
    lv_obj_set_size(reset, 200, 34);
    lv_obj_add_event_cb(reset, on_reset, LV_EVENT_CLICKED, NULL);
    ui_list_add(list, reset);

    lv_obj_t *back = ui_btn_create(list, "返回");
    lv_obj_set_size(back, 200, 34);
    lv_obj_add_event_cb(back, on_back, LV_EVENT_CLICKED, NULL);
    ui_list_add(list, back);

    ui_screen_load(scr);
    ESP_LOGI(TAG, "system page shown");
}