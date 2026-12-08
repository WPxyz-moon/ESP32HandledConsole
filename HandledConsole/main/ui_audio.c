#include "ui_audio.h"

#include "ui_nav.h"
#include "ui_settings.h"
#include "ui_status_bar.h"
#include "ui_theme.h"

#include "bsp_audio.h"
#include "settings.h"

#include "esp_log.h"

#define TAG "audio_ui"

/* Shared with the AI firmware (docs/09 §9.2). */
#define KEY_VOLUME "audio.volume"
#define VOLUME_DEFAULT 60

static uint8_t s_volume = VOLUME_DEFAULT;
static lv_obj_t *s_volume_val;

void ui_audio_load(void)
{
    uint8_t v = 0;
    if (settings_get_u8(KEY_VOLUME, &v) == ESP_OK && v <= 100) {
        s_volume = v;
    }
    bsp_audio_set_volume(s_volume);
}

uint8_t ui_audio_volume_get(void)
{
    return s_volume;
}

static void on_volume_changed(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target(e);
    s_volume = (uint8_t)lv_slider_get_value(slider);
    bsp_audio_set_volume(s_volume);
    settings_set_u8(KEY_VOLUME, s_volume);
    lv_label_set_text_fmt(s_volume_val, "%d%%", s_volume);
}

static void on_back(lv_event_t *e)
{
    (void)e;
    ui_settings_show();
}

void ui_audio_show(void)
{
    lv_obj_t *scr = ui_screen_new();
    ui_status_bar_create(scr);
    ui_title_create(scr, "音频");

    lv_obj_t *lbl = lv_label_create(scr);
    lv_label_set_text(lbl, "音量");
    lv_obj_set_style_text_font(lbl, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(lbl, ui_theme_text(), 0);
    lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 22, UI_STATUS_BAR_H + 44);

    s_volume_val = lv_label_create(scr);
    lv_label_set_text_fmt(s_volume_val, "%d%%", s_volume);
    lv_obj_set_style_text_font(s_volume_val, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(s_volume_val, ui_theme_text(), 0);
    lv_obj_align(s_volume_val, LV_ALIGN_TOP_RIGHT, -22, UI_STATUS_BAR_H + 44);

    lv_obj_t *slider = lv_slider_create(scr);
    lv_slider_set_range(slider, 0, 100);
    lv_slider_set_value(slider, s_volume, LV_ANIM_OFF);
    lv_obj_set_size(slider, 196, 20);
    lv_obj_align(slider, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_H + 72);
    lv_obj_add_event_cb(slider, on_volume_changed, LV_EVENT_VALUE_CHANGED, NULL);

    lv_obj_t *list = ui_list_create(scr, UI_STATUS_BAR_H + 110, 90);

    ui_list_add(list, slider);
    lv_group_focus_obj(slider);

    lv_obj_t *back = ui_btn_create(list, "返回");
    lv_obj_set_size(back, 200, 40);
    lv_obj_add_event_cb(back, on_back, LV_EVENT_CLICKED, NULL);
    ui_list_add(list, back);

    ui_screen_load(scr);
    ESP_LOGI(TAG, "audio settings shown");
}