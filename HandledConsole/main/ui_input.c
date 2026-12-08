#include "ui_input.h"

#include "ui_nav.h"
#include "ui_status_bar.h"
#include "ui_theme.h"

#include "lvgl.h"
#include "esp_log.h"

#include <stdio.h>
#include <string.h>

#define TAG "ui_input"

#define INPUT_MAX_LEN 128

static ui_input_done_cb_t s_cb;
static void *s_ctx;
static lv_obj_t *s_ta;
static bool s_done;

static void finish(bool accepted)
{
    if (s_done) {
        return;
    }
    s_done = true;

    char text[INPUT_MAX_LEN + 1];
    snprintf(text, sizeof(text), "%s",
             s_ta != NULL ? lv_textarea_get_text(s_ta) : "");

    ui_input_done_cb_t cb = s_cb;
    void *ctx = s_ctx;
    s_cb = NULL;
    s_ctx = NULL;
    s_ta = NULL;

    if (cb != NULL) {
        cb(text, accepted, ctx);
    }
}

static void on_keyboard(lv_event_t *e)
{
    lv_event_code_t code = lv_event_get_code(e);
    if (code == LV_EVENT_READY) {
        finish(true);
    } else if (code == LV_EVENT_CANCEL) {
        finish(false);
    }
}

static void on_screen_delete(lv_event_t *e)
{
    (void)e;
    s_done = true;
    s_ta = NULL;
    s_cb = NULL;
    s_ctx = NULL;
}

void ui_input_show(const char *title, const char *initial, uint32_t max_len,
                   ui_input_done_cb_t cb, void *ctx)
{
    if (max_len == 0 || max_len > INPUT_MAX_LEN) {
        max_len = INPUT_MAX_LEN;
    }

    s_cb = cb;
    s_ctx = ctx;
    s_done = false;

    lv_obj_t *scr = ui_screen_new();
    lv_obj_add_event_cb(scr, on_screen_delete, LV_EVENT_DELETE, NULL);

    ui_status_bar_create(scr);
    ui_title_create(scr, title != NULL ? title : "输入");

    lv_obj_t *ta = lv_textarea_create(scr);
    lv_textarea_set_one_line(ta, true);
    lv_textarea_set_max_length(ta, max_len);
    lv_textarea_set_text(ta, initial != NULL ? initial : "");
    lv_obj_set_size(ta, 200, 38);
    lv_obj_align(ta, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_H + 34);
    lv_obj_set_style_text_font(ta, UI_FONT_CN, 0);
    lv_obj_set_style_bg_color(ta, ui_theme_accent(), 0);
    lv_obj_set_style_text_color(ta, ui_theme_on_accent(), 0);
    s_ta = ta;

    lv_obj_t *kb = lv_keyboard_create(scr);
    lv_obj_set_size(kb, 240, 150);
    lv_obj_align(kb, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_keyboard_set_mode(kb, LV_KEYBOARD_MODE_TEXT_LOWER);
    lv_keyboard_set_textarea(kb, ta);
    lv_obj_add_event_cb(kb, on_keyboard, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(kb, on_keyboard, LV_EVENT_CANCEL, NULL);

    /* Keypad navigation: move between the textarea and the keyboard. */
    lv_group_add_obj(ui_nav_group(), ta);
    lv_group_add_obj(ui_nav_group(), kb);
    lv_group_focus_obj(kb);

    ui_screen_load(scr);
    ESP_LOGI(TAG, "input page shown");
}