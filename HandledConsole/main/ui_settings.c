#include "ui_settings.h"

#include "ui_audio.h"
#include "ui_display.h"
#include "ui_launcher.h"
#include "ui_nav.h"
#include "ui_status_bar.h"
#include "ui_system.h"
#include "ui_wifi.h"

#include "esp_log.h"

#include <string.h>

#define TAG "settings"

typedef struct {
    const char *label;
    void (*show)(void);
} settings_item_t;

static settings_item_t s_items[] = {
    { "网络", ui_wifi_show },
    { "音频", ui_audio_show },
    { "显示", ui_display_show },
    { "系统", ui_system_show },
};

static void on_item_click(lv_event_t *e)
{
    const settings_item_t *item = (const settings_item_t *)lv_event_get_user_data(e);
    if (item != NULL && item->show != NULL) {
        item->show();
    }
}

static void on_back(lv_event_t *e)
{
    (void)e;
    ui_launcher_create();
}

void ui_settings_show(void)
{
    lv_obj_t *scr = ui_screen_new();
    ui_status_bar_create(scr);
    ui_title_create(scr, "设置");

    lv_obj_t *list = ui_list_create(scr, UI_STATUS_BAR_H + 40, 200);

    for (size_t i = 0; i < sizeof(s_items) / sizeof(s_items[0]); i++) {
        lv_obj_t *btn = ui_btn_create(list, s_items[i].label);
        lv_obj_set_size(btn, 200, 38);
        lv_obj_add_event_cb(btn, on_item_click, LV_EVENT_CLICKED,
                            (void *)&s_items[i]);
        ui_list_add(list, btn);
    }

    lv_obj_t *back = ui_btn_create(list, "返回");
    lv_obj_set_size(back, 200, 38);
    lv_obj_add_event_cb(back, on_back, LV_EVENT_CLICKED, NULL);
    ui_list_add(list, back);

    ui_screen_load(scr);
    ESP_LOGI(TAG, "settings menu shown");
}