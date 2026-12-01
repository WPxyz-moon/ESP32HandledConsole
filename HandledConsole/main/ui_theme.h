#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    UI_THEME_RED = 0,
    UI_THEME_ORANGE,
    UI_THEME_YELLOW,
    UI_THEME_GREEN,
    UI_THEME_CYAN,
    UI_THEME_BLUE,
    UI_THEME_PURPLE,
    UI_THEME_BLACK,
    UI_THEME_WHITE,
    UI_THEME_COUNT
} ui_theme_id_t;

ui_theme_id_t ui_theme_get(void);
void ui_theme_set(ui_theme_id_t id);
ui_theme_id_t ui_theme_next(ui_theme_id_t id);
void ui_theme_init(void);   /* load persisted theme from settings */

const char *ui_theme_name(ui_theme_id_t id);   /* 红/橙/黄/绿/青/蓝/紫/黑/白 */
lv_color_t ui_theme_bg(void);         /* screen/card background */
lv_color_t ui_theme_text(void);       /* readable text on bg */
lv_color_t ui_theme_accent(void);     /* vivid accent for highlights */
lv_color_t ui_theme_on_accent(void);  /* readable text on accent */

#ifdef __cplusplus
}
#endif
