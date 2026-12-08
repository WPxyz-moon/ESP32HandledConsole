#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Settings menu: network / audio / display / system. */
void ui_settings_show(void);

/* Load persisted brightness from NVS (call once after settings_init). */
void ui_settings_load(void);

/* Current brightness 0..100. */
uint8_t ui_brightness_get(void);

#ifdef __cplusplus
}
#endif