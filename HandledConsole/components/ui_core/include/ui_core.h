#pragma once

#include "esp_err.h"
#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 16px CJK font subset containing every glyph used by the factory and AI UI.
 * LVGL's built-in simsun subset lacks many simplified Chinese characters
 * (游/戏/设/离/线/无/卡/确/认/网/络...), which rendered as tofu boxes. */
LV_FONT_DECLARE(ui_font_cjk_16)

/*
 * LVGL adapter layer (framework layer, per docs/06 §8).
 *
 * Call after bsp_display_init() and bsp_input_init(). It creates the LVGL
 * draw buffers (2 x 240x32, internal RAM), the display + keypad input
 * drivers, the tick source, and the lvgl task (priority 4).
 *
 * Apps include this header to get lvgl.h and the accessors below; they do
 * not include the BSP headers directly.
 */
esp_err_t ui_init(void);

lv_disp_t *ui_display(void);
lv_indev_t *ui_indev(void);

/*
 * Cross-task LVGL access. Take the lock before touching LVGL objects from a
 * non-LVGL task (e.g. creating the initial screen in app_main). The LVGL task
 * itself holds the same lock while running lv_timer_handler().
 */
void ui_lock(void);
void ui_unlock(void);

#ifdef __cplusplus
}
#endif
