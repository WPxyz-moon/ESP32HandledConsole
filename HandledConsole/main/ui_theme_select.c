#include "ui_theme_select.h"

#include "ui_display.h"
#include "ui_nav.h"
#include "ui_status_bar.h"
#include "ui_theme.h"

#include "esp_log.h"

#define TAG "theme"

static lv_obj_t *s_scr;
static lv_obj_t *s_title;
static lv_obj_t *s_card;
static lv_obj_t *s_name;
static lv_obj_t *s_hint;
static lv_obj_t *s_back;

static ui_theme_id_t prev_theme(ui_theme_id_t id)
{
    return (ui_theme_id_t)((id + UI_THEME_COUNT - 1) % UI_THEME_COUNT);
}

/* Update the existing widgets in place. Recreating the whole screen from a
 * key event callback used to churn LVGL objects, the focus group and the
 * status bar timer on every LEFT/RIGHT repeat. */
static void apply_theme(void)
{
    if (s_scr == NULL) {
        return;
    }

    lv_obj_set_style_bg_color(s_scr, ui_theme_bg(), 0);
    lv_obj_set_style_text_color(s_title, ui_theme_accent(), 0);
    lv_obj_set_style_bg_color(s_card, ui_theme_accent(), 0);
    lv_obj_set_style_border_color(s_card, ui_theme_text(), 0);
    lv_label_set_text_fmt(s_name, "%s  %d/%d", ui_theme_name(ui_theme_get()),
                          ui_theme_get() + 1, UI_THEME_COUNT);
    lv_obj_set_style_text_color(s_name, ui_theme_text(), 0);
    lv_obj_set_style_text_color(s_hint, ui_theme_text(), 0);
    lv_obj_set_style_bg_color(s_back, ui_theme_accent(), 0);

    lv_obj_t *back_lbl = lv_obj_get_child(s_back, 0);
    if (back_lbl != NULL) {
        lv_obj_set_style_text_color(back_lbl, ui_theme_on_accent(), 0);
    }

    ui_status_bar_refresh_theme();
}

static void on_key(lv_event_t *e)
{
    uint32_t key = lv_event_get_key(e);

    if (key == LV_KEY_LEFT) {
        ui_theme_set(prev_theme(ui_theme_get()));
        apply_theme();
    } else if (key == LV_KEY_RIGHT) {
        ui_theme_set(ui_theme_next(ui_theme_get()));
        apply_theme();
    } else if (key == LV_KEY_ESC) {
        ui_display_show();
    }
}

static void on_back(lv_event_t *e)
{
    (void)e;
    ui_display_show();
}

static void on_screen_delete(lv_event_t *e)
{
    if (s_scr == lv_event_get_target(e)) {
        s_scr = NULL;
        s_title = NULL;
        s_card = NULL;
        s_name = NULL;
        s_hint = NULL;
        s_back = NULL;
    }
}

void ui_theme_select_show(void)
{
    lv_obj_t *scr = ui_screen_new();
    lv_obj_add_event_cb(scr, on_key, LV_EVENT_KEY, NULL);
    lv_obj_add_event_cb(scr, on_screen_delete, LV_EVENT_DELETE, NULL);

    ui_status_bar_create(scr);
    s_title = ui_title_create(scr, "主题");

    /* Accent preview card */
    s_card = lv_obj_create(scr);
    lv_obj_set_size(s_card, 160, 100);
    lv_obj_set_style_bg_color(s_card, ui_theme_accent(), 0);
    lv_obj_set_style_border_color(s_card, ui_theme_text(), 0);
    lv_obj_set_style_border_width(s_card, 3, 0);
    lv_obj_align(s_card, LV_ALIGN_CENTER, 0, -20);

    s_name = lv_label_create(scr);
    lv_label_set_text_fmt(s_name, "%s  %d/%d", ui_theme_name(ui_theme_get()),
                          ui_theme_get() + 1, UI_THEME_COUNT);
    lv_obj_set_style_text_font(s_name, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(s_name, ui_theme_text(), 0);
    lv_obj_align(s_name, LV_ALIGN_CENTER, 0, 66);

    s_hint = lv_label_create(scr);
    lv_label_set_text(s_hint, "<- -> 切换   B 返回");
    lv_obj_set_style_text_font(s_hint, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(s_hint, ui_theme_text(), 0);
    lv_obj_align(s_hint, LV_ALIGN_BOTTOM_MID, 0, -60);

    s_back = ui_btn_create(scr, "返回");
    lv_obj_set_size(s_back, 140, 44);
    lv_obj_align(s_back, LV_ALIGN_BOTTOM_MID, 0, -12);
    lv_obj_add_event_cb(s_back, on_back, LV_EVENT_CLICKED, NULL);

    /* A focusable object so key events reach the screen handler. */
    lv_group_add_obj(ui_nav_group(), s_back);

    s_scr = scr;
    ui_screen_load(scr);
    lv_group_focus_obj(s_back);
    ESP_LOGI(TAG, "theme select shown: %s", ui_theme_name(ui_theme_get()));
}
