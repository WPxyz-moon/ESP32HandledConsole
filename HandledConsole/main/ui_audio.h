#pragma once

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Audio settings page (speaker volume). */
void ui_audio_show(void);

/* Load persisted volume from NVS and apply it (call once at boot). */
void ui_audio_load(void);

/* Current volume 0..100. */
uint8_t ui_audio_volume_get(void);

#ifdef __cplusplus
}
#endif