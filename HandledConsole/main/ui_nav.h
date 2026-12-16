#pragma once

#include "lvgl.h"

LV_FONT_DECLARE(ui_font_cjk_16)

/* Shared fonts */
#define UI_FONT_TEXT  (&lv_font_montserrat_14)
#define UI_FONT_TITLE (&lv_font_montserrat_20)
#define UI_FONT_CN    (&ui_font_cjk_16)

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

/* Page title at the top of the content area (below the status bar). */
lv_obj_t *ui_title_create(lv_obj_t *parent, const char *text);

/* Transparent scrollable flex column for menu items. */
lv_obj_t *ui_list_create(lv_obj_t *parent, lv_coord_t y, lv_coord_t h);

/* Add a button to the list + focus group and keep it scrolled into view. */
void ui_list_add(lv_obj_t *list, lv_obj_t *btn);

/* Focus handler: scroll the focused object into view (keypad navigation). */
void ui_on_focus_scroll(lv_event_t *e);

/* Status bar height; page content starts below this. */
#define UI_STATUS_BAR_H 24

#ifdef __cplusplus
}
#endif
