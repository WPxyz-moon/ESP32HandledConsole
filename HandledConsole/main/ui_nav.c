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
        lv_obj_del(old);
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
