#include "ui_settings.h"

#include "ui_nav.h"
#include "ui_theme.h"
#include "ui_theme_select.h"
#include "ui_launcher.h"
#include "bsp_display.h"
#include "esp_log.h"

#include "settings.h"

#include <stdio.h>

#define TAG "settings"

#define SETTINGS_KEY_BRIGHTNESS "ui.brightness"

static uint8_t s_brightness = 70;
static lv_obj_t *s_brightness_val;

static void on_brightness_changed(lv_event_t *e)
{
    lv_obj_t *slider = lv_event_get_target(e);
    s_brightness = (uint8_t)lv_slider_get_value(slider);
    bsp_display_set_backlight(s_brightness);
    settings_set_u8(SETTINGS_KEY_BRIGHTNESS, s_brightness);
    lv_label_set_text_fmt(s_brightness_val, "%d%%", s_brightness);
}

void ui_settings_load(void)
{
    uint8_t v = 0;
    if (settings_get_u8(SETTINGS_KEY_BRIGHTNESS, &v) == ESP_OK && v <= 100) {
        s_brightness = v;
    }
}

uint8_t ui_brightness_get(void)
{
    return s_brightness;
}

static void on_theme_click(lv_event_t *e)
{
    (void)e;
    ui_theme_select_show();
}

static void on_back(lv_event_t *e)
{
    (void)e;
    ui_launcher_create();
}

void ui_settings_show(void)
{
    lv_obj_t *scr = ui_screen_new();

    lv_obj_t *title = lv_label_create(scr);
    lv_label_set_text(title, "设置");
    lv_obj_set_style_text_font(title, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(title, ui_theme_accent(), 0);
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, 18);

    lv_obj_t *bl = lv_label_create(scr);
    lv_label_set_text(bl, "亮度");
    lv_obj_set_style_text_font(bl, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(bl, ui_theme_text(), 0);
    lv_obj_align(bl, LV_ALIGN_TOP_LEFT, 24, 62);

    s_brightness_val = lv_label_create(scr);
    lv_label_set_text_fmt(s_brightness_val, "%d%%", s_brightness);
    lv_obj_set_style_text_font(s_brightness_val, UI_FONT_TEXT, 0);
    lv_obj_set_style_text_color(s_brightness_val, ui_theme_text(), 0);
    lv_obj_align(s_brightness_val, LV_ALIGN_TOP_RIGHT, -24, 62);

    lv_obj_t *slider = lv_slider_create(scr);
    lv_slider_set_range(slider, 0, 100);
    lv_slider_set_value(slider, s_brightness, LV_ANIM_OFF);
    lv_obj_set_size(slider, 190, 20);
    lv_obj_align(slider, LV_ALIGN_TOP_MID, 0, 92);
    lv_obj_add_event_cb(slider, on_brightness_changed, LV_EVENT_VALUE_CHANGED,
                        NULL);

    char theme_text[32];
    snprintf(theme_text, sizeof(theme_text), "主题: %s",
             ui_theme_name(ui_theme_get()));
    lv_obj_t *theme_btn = ui_btn_create(scr, theme_text);
    lv_obj_set_size(theme_btn, 190, 44);
    lv_obj_align_to(theme_btn, slider, LV_ALIGN_OUT_BOTTOM_MID, 0, 18);
    lv_obj_add_event_cb(theme_btn, on_theme_click, LV_EVENT_CLICKED, NULL);

    lv_obj_t *back = ui_btn_create(scr, "返回");
    lv_obj_set_size(back, 190, 44);
    lv_obj_align(back, LV_ALIGN_BOTTOM_MID, 0, -16);
    lv_obj_add_event_cb(back, on_back, LV_EVENT_CLICKED, NULL);

    lv_group_t *g = ui_nav_group();
    lv_group_add_obj(g, slider);
    lv_group_add_obj(g, theme_btn);
    lv_group_add_obj(g, back);

    ui_screen_load(scr);
    ESP_LOGI(TAG, "settings screen shown");
}
