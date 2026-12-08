#include "ui_launcher.h"

#include "ui_nav.h"
#include "ui_theme.h"
#include "ui_settings.h"

#include "fw_role.h"
#include "ota_manager.h"
#include "system.h"

#include "esp_log.h"

#include <string.h>

#define TAG "launcher"

static void switch_to(fw_role_t target)
{
    esp_err_t err = system_prepare_switch();
    if (err == ESP_OK) {
        err = ota_manager_switch(target);
    }
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "switch to %s failed: %s",
                 fw_role_name(target), esp_err_to_name(err));
    }
}

static void on_menu_click(lv_event_t *e)
{
    const char *id = (const char *)lv_event_get_user_data(e);

    if (strcmp(id, "settings") == 0) {
        ui_settings_show();
    } else if (strcmp(id, "game") == 0) {
        switch_to(FW_ROLE_GAME);
    } else if (strcmp(id, "ai") == 0) {
        switch_to(FW_ROLE_AI);
    }
}

static lv_obj_t *add_menu_item(lv_obj_t *scr, lv_obj_t *after, const char *text,
                               const char *id)
{
    lv_obj_t *btn = ui_btn_create(scr, text);
    lv_obj_set_size(btn, 190, 50);
    if (after == NULL) {
        lv_obj_align(btn, LV_ALIGN_TOP_MID, 0, 64);
    } else {
        lv_obj_align_to(btn, after, LV_ALIGN_OUT_BOTTOM_MID, 0, 14);
    }
    lv_obj_add_event_cb(btn, on_menu_click, LV_EVENT_CLICKED, (void *)id);
    lv_group_add_obj(ui_nav_group(), btn);
    return btn;
}

void ui_launcher_create(void)
{
    lv_obj_t *scr = ui_screen_new();

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "ESP32-S3 Handheld");
    lv_obj_set_style_text_font(title, UI_FONT_TITLE, 0);
    lv_obj_set_style_text_color(title, ui_theme_accent(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 18);

    lv_obj_t *prev = NULL;
    prev = add_menu_item(scr, prev, "游戏", "game");
    prev = add_menu_item(scr, prev, "AI 助手", "ai");
    prev = add_menu_item(scr, prev, "设置", "settings");

    lv_obj_t *hint = lv_label_create(scr);
    lv_label_set_text(hint, "A: 确认   B: 返回");
    lv_obj_set_style_text_font(hint, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(hint, ui_theme_text(), 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -10);

    ui_screen_load(scr);
    ESP_LOGI(TAG, "launcher shown");
}
