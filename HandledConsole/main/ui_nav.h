#pragma once

#include "lvgl.h"

/* Shared fonts */
#define UI_FONT_TEXT  (&lv_font_montserrat_14)
#define UI_FONT_TITLE (&lv_font_montserrat_20)
#define UI_FONT_CN    (&lv_font_simsun_16_cjk)

#ifdef __cplusplus
extern "C" {
#endif

/* Global focus group shared by all screens (created on first use). */
lv_group_t *ui_nav_group(void);

/* Create a new top-level screen with the app background color. */
lv_obj_t *ui_screen_new(void);

/* Load a screen, deleting the previously active one (if different). */
void ui_screen_load(lv_obj_t *scr);

/* Create a button filled with the current theme accent + white label. */
lv_obj_t *ui_btn_create(lv_obj_t *parent, const char *text);

#ifdef __cplusplus
}
#endif
