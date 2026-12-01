#include "game_audio.h"

#include "bsp_audio.h"
#include "esp_log.h"

#include <stdbool.h>
#include <string.h>

#define GAME_AUDIO_RATE 44100
#define BEEP_CHUNK      256

static const char *TAG = "game_audio";
static bool s_inited;

esp_err_t game_audio_init(uint8_t volume)
{
    if (s_inited) {
        return ESP_OK;
    }

    esp_err_t err = bsp_audio_set_spk_sample_rate(GAME_AUDIO_RATE);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "speaker rate set failed: %s", esp_err_to_name(err));
    }

    err = bsp_audio_set_volume(volume);
    if (err != ESP_OK) {
        return err;
    }

    s_inited = true;
    ESP_LOGI(TAG, "speaker ready at %d Hz", GAME_AUDIO_RATE);
    return ESP_OK;
}

esp_err_t game_audio_set_volume(uint8_t volume)
{
    return bsp_audio_set_volume(volume);
}

esp_err_t game_audio_push(const int16_t *samples, size_t count,
                          uint32_t timeout_ms)
{
    if (!s_inited || samples == NULL || count == 0) {
        return ESP_ERR_INVALID_STATE;
    }
    return bsp_audio_spk_write(samples, count * sizeof(int16_t), timeout_ms);
}

esp_err_t game_audio_beep(uint32_t freq_hz, uint32_t duration_ms)
{
    if (!s_inited || freq_hz == 0 || duration_ms == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    int16_t chunk[BEEP_CHUNK];
    uint32_t total = (GAME_AUDIO_RATE * duration_ms) / 1000U;
    uint32_t phase = 0;
    uint32_t half = GAME_AUDIO_RATE / 2U;
    const int16_t amplitude = 6000;

    while (total > 0) {
        size_t n = total > BEEP_CHUNK ? BEEP_CHUNK : total;
        for (size_t i = 0; i < n; ++i) {
            chunk[i] = (phase < half) ? amplitude : (int16_t)-amplitude;
            phase += freq_hz;
            if (phase >= GAME_AUDIO_RATE) {
                phase -= GAME_AUDIO_RATE;
            }
        }

        esp_err_t err = game_audio_push(chunk, n, 50);
        if (err != ESP_OK) {
            return err;
        }
        total -= (uint32_t)n;
    }

    return ESP_OK;
}
