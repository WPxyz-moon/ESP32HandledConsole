#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t ai_voice_init(void);
esp_err_t ai_voice_start_ptt(void);
esp_err_t ai_voice_stop_ptt(void);
void ai_voice_abort(void);
void ai_voice_push_opus(const uint8_t *data, size_t len);
void ai_voice_set_sample_rate(uint32_t sample_rate);
void ai_voice_set_volume(uint8_t volume);
