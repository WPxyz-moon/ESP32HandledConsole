#include "ui_theme_select.h"

#include "ui_display.h"
#include "ui_nav.h"
#include "ui_status_bar.h"
#include "ui_theme.h"

#include "esp_log.h"

#define TAG "theme"

static ui_theme_id_t prev_theme(ui_theme_id_t id)
{
    return (ui_theme_id_t)((id + UI_THEME_COUNT - 1) % UI_THEME_COUNT);
}

static void on_key(lv_event_t *e)
{
    uint32_t key = lv_event_get_key(e);

    if (key == LV_KEY_LEFT) {
        ui_theme_set(prev_theme(ui_theme_get()));
        ui_theme_select_show();
    } else if (key == LV_KEY_RIGHT) {
        ui_theme_set(ui_theme_next(ui_theme_get()));
        ui_theme_select_show();
    } else if (key == LV_KEY_ESC) {
        ui_display_show();
    }
}

static void on_back(lv_event_t *e)
{
    (void)e;
    ui_display_show();
}

void ui_theme_select_show(void)
{
    lv_obj_t *scr = ui_screen_new();
    lv_obj_add_event_cb(scr, on_key, LV_EVENT_KEY, NULL);

    ui_status_bar_create(scr);
    ui_title_create(scr, "主题");

    /* Accent preview card */
    lv_obj_t *card = lv_obj_create(scr);
    lv_obj_set_size(card, 160, 100);
    lv_obj_set_style_bg_color(card, ui_theme_accent(), 0);
    lv_obj_set_style_border_color(card, ui_theme_text(), 0);
    lv_obj_set_style_border_width(card, 3, 0);
    lv_obj_align(card, LV_ALIGN_CENTER, 0, -20);

    lv_obj_t *name = lv_label_create(scr);
    lv_label_set_text_fmt(name, "%s  %d/%d", ui_theme_name(ui_theme_get()),
                          ui_theme_get() + 1, UI_THEME_COUNT);
    lv_obj_set_style_text_font(name, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(name, ui_theme_text(), 0);
    lv_obj_align(name, LV_ALIGN_CENTER, 0, 66);

    lv_obj_t *hint = lv_label_create(scr);
    lv_label_set_text(hint, "<- -> 切换   B 返回");
    lv_obj_set_style_text_font(hint, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(hint, ui_theme_text(), 0);
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -60);

    lv_obj_t *back = ui_btn_create(scr, "返回");
    lv_obj_set_size(back, 140, 44);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_add_event_cb(back, on_back, LV_EVENT_CLICKED, NULL);

    /* A focusable object so key events reach the screen handler. */
    lv_group_add_obj(ui_nav_group(), back);

    ui_screen_load(scr);
    /* Focus the new screen's object immediately; the old screen is deleted
     * asynchronously, so its focused object would otherwise still receive
     * key events during the transition. */
    lv_group_focus_obj(back);
    ESP_LOGI(TAG, "theme select shown: %s", ui_theme_name(ui_theme_get()));
}