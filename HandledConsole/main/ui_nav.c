#include "ui_nav.h"

#include "ui_core.h"
#include "ui_theme.h"

static lv_group_t *s_group;

lv_group_t *ui_nav_group(void)
{
    if (s_group == NULL) {
        s_group = lv_group_create();
        lv_indev_set_group(ui_indev(), s_group);
    }
    return s_group;
}

lv_obj_t *ui_screen_new(void)
{
    lv_obj_t *scr = lv_obj_create(NULL);
    lv_obj_set_style_bg_color(scr, ui_theme_bg(), 0);
    return scr;
}

void ui_screen_load(lv_obj_t *scr)
{
    lv_obj_t *old = lv_scr_act();
    if (old != scr) {
        lv_scr_load(scr);
        /* Navigation is triggered from LVGL event callbacks (button clicks,
         * key handling). Deleting the old screen synchronously invalidates the
         * current event target / group focus mid-callback and can corrupt
         * LVGL's object lists. Delete it on the next timer pass instead. */
        if (old != NULL) {
            lv_obj_del_async(old);
        }
    }
}

lv_obj_t *ui_btn_create(lv_obj_t *parent, const char *text)
{
    lv_obj_t *btn = lv_btn_create(parent);
    lv_obj_set_style_bg_color(btn, ui_theme_accent(), 0);

    lv_obj_t *lbl = lv_label_create(btn);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(lbl, ui_theme_on_accent(), 0);
    lv_obj_center(lbl);
    return btn;
}

lv_obj_t *ui_title_create(lv_obj_t *parent, const char *text)
{
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(lbl, ui_theme_accent(), 0);
    lv_obj_align(lbl, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_H + 8);
    return lbl;
}

lv_obj_t *ui_list_create(lv_obj_t *parent, lv_coord_t y, lv_coord_t h)
{
    lv_obj_t *list = lv_obj_create(parent);
    lv_obj_set_size(list, 220, h);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, y);
    lv_obj_set_style_bg_opa(list, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_style_pad_all(list, 2, 0);
    lv_obj_set_style_pad_row(list, 8, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER,
                          LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
    return list;
}

void ui_on_focus_scroll(lv_event_t *e)
{
    lv_obj_scroll_to_view(lv_event_get_target(e), LV_ANIM_OFF);
}

void ui_list_add(lv_obj_t *list, lv_obj_t *btn)
{
    (void)list;
    lv_group_add_obj(ui_nav_group(), btn);
    lv_obj_add_event_cb(btn, ui_on_focus_scroll, LV_EVENT_FOCUSED, NULL);
}
