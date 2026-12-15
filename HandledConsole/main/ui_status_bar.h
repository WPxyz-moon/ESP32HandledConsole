#pragma once

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Shared top status bar (docs/09 §13.5).
 *
 * Shows Wi-Fi state and SD mount state on every factory screen. There is no
 * battery indicator: the board has no battery ADC (docs/01 §7.6).
 *
 * The bar owns a 1 s refresh timer that is destroyed together with its
 * screen, so every page can simply call ui_status_bar_create(scr).
 */
void ui_status_bar_create(lv_obj_t *parent);

/* Re-apply the current theme colors to the active status bar in place. */
void ui_status_bar_refresh_theme(void);

#ifdef __cplusplus
}
#endif