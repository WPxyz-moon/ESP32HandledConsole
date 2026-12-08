#pragma once

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Single-line ASCII text input page built on lv_keyboard.
 *
 * The keyboard's OK / close buttons send LV_EVENT_READY / LV_EVENT_CANCEL,
 * which map to accepted = true / false. The callback runs from the LVGL
 * task context; it may create a new screen.
 */
typedef void (*ui_input_done_cb_t)(const char *text, bool accepted, void *ctx);

void ui_input_show(const char *title, const char *initial, uint32_t max_len,
                   ui_input_done_cb_t cb, void *ctx);

#ifdef __cplusplus
}
#endif