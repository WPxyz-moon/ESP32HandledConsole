#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t ai_opus_init(void);
void ai_opus_deinit(void);

int ai_opus_frame_in_bytes(void);
int ai_opus_frame_out_bytes(void);

/* Returns encoded bytes, or <0 on error. */
int ai_opus_encode(const int16_t *pcm, size_t samples,
                   uint8_t *out, size_t out_cap);

/* Returns decoded samples, or <0 on error. */
int ai_opus_decode(const uint8_t *data, size_t len,
                   int16_t *pcm, size_t out_samples);

esp_err_t ai_opus_set_decoder_rate(uint32_t sample_rate);
