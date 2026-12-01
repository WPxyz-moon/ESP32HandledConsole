#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t game_audio_init(uint8_t volume);
esp_err_t game_audio_set_volume(uint8_t volume);

/* Push signed 16-bit mono PCM to the BSP speaker ring buffer. */
esp_err_t game_audio_push(const int16_t *samples, size_t count,
                          uint32_t timeout_ms);

/* Short square-wave cue for menu feedback. */
esp_err_t game_audio_beep(uint32_t freq_hz, uint32_t duration_ms);

#ifdef __cplusplus
}
#endif
