#include "ai_voice.h"

#include <stdlib.h>
#include <string.h>

#include "ai_opus.h"
#include "ai_provider.h"
#include "bsp_audio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/stream_buffer.h"
#include "freertos/task.h"

#define TAG "ai_voice"

#define PLAY_BUF_BYTES  (32 * 1024)
#define PCM_MAX_SAMPLES 4096

static StreamBufferHandle_t s_play_sb;
static SemaphoreHandle_t s_dec_mutex;
static bool s_opus_ok;
static volatile bool s_recording;
static TaskHandle_t s_mic_task;
static int16_t s_pcm[PCM_MAX_SAMPLES];

static void playback_task(void *arg)
{
    (void)arg;
    int16_t buf[960];

    while (true) {
        size_t n = xStreamBufferReceive(s_play_sb, buf, sizeof(buf),
                                        portMAX_DELAY);
        if (n > 0) {
            bsp_audio_spk_write(buf, n, 1000);
        }
    }
}

static void mic_task(void *arg)
{
    (void)arg;
    int in_bytes = ai_opus_frame_in_bytes();
    int out_bytes = ai_opus_frame_out_bytes();
    uint8_t *in = malloc((size_t)in_bytes);
    uint8_t *out = malloc((size_t)out_bytes);

    if (in == NULL || out == NULL) {
        ESP_LOGE(TAG, "mic buffers alloc failed");
        free(in);
        free(out);
        s_recording = false;
        s_mic_task = NULL;
        vTaskDelete(NULL);
        return;
    }

    ESP_LOGI(TAG, "PTT start in=%d out=%d", in_bytes, out_bytes);

    while (s_recording) {
        size_t got = 0;
        esp_err_t err = bsp_audio_mic_read(in, (size_t)in_bytes, &got, 500);
        if (err != ESP_OK || got < (size_t)in_bytes) {
            continue;
        }
        int encoded = ai_opus_encode((const int16_t *)in,
                                     (size_t)in_bytes / 2,
                                     out, (size_t)out_bytes);
        if (encoded > 0) {
            ai_provider_send_audio(out, (size_t)encoded);
        }
    }

    ESP_LOGI(TAG, "PTT stop");
    free(in);
    free(out);
    s_mic_task = NULL;
    vTaskDelete(NULL);
}

esp_err_t ai_voice_init(void)
{
    esp_err_t err = ai_opus_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "opus init failed: %s", esp_err_to_name(err));
        return err;
    }
    s_opus_ok = true;

    s_play_sb = xStreamBufferCreate(PLAY_BUF_BYTES, 1);
    if (s_play_sb == NULL) {
        return ESP_ERR_NO_MEM;
    }
    s_dec_mutex = xSemaphoreCreateMutex();
    if (s_dec_mutex == NULL) {
        return ESP_ERR_NO_MEM;
    }
    if (xTaskCreate(playback_task, "ai_play", 4096, NULL, 7, NULL) != pdPASS) {
        return ESP_ERR_NO_MEM;
    }

    bsp_audio_set_volume(60);
    return ESP_OK;
}

esp_err_t ai_voice_start_ptt(void)
{
    if (!s_opus_ok || s_play_sb == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s_recording) {
        return ESP_OK;
    }
    if (ai_provider_listen_start() != ESP_OK) {
        return ESP_ERR_INVALID_STATE;
    }

    s_recording = true;
    if (xTaskCreate(mic_task, "ai_mic", 4096, NULL, 7, &s_mic_task) != pdPASS) {
        s_recording = false;
        ai_provider_listen_stop();
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t ai_voice_stop_ptt(void)
{
    if (!s_recording) {
        return ESP_OK;
    }
    s_recording = false;
    for (int i = 0; i < 30 && s_mic_task != NULL; i++) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    return ai_provider_listen_stop();
}

void ai_voice_abort(void)
{
    s_recording = false;
    for (int i = 0; i < 20 && s_mic_task != NULL; i++) {
        vTaskDelay(pdMS_TO_TICKS(50));
    }
    if (s_play_sb != NULL) {
        xStreamBufferReset(s_play_sb);
    }
    ai_provider_abort();
}

void ai_voice_push_opus(const uint8_t *data, size_t len)
{
    if (data == NULL || len == 0 || s_play_sb == NULL ||
        s_dec_mutex == NULL) {
        return;
    }

    if (xSemaphoreTake(s_dec_mutex, pdMS_TO_TICKS(200)) != pdTRUE) {
        return;
    }
    int samples = ai_opus_decode(data, len, s_pcm, PCM_MAX_SAMPLES);
    xSemaphoreGive(s_dec_mutex);

    if (samples > 0) {
        xStreamBufferSend(s_play_sb, s_pcm, (size_t)samples * 2, 0);
    }
}

void ai_voice_set_sample_rate(uint32_t sample_rate)
{
    if (!s_opus_ok) {
        return;
    }
    if (ai_opus_set_decoder_rate(sample_rate) == ESP_OK) {
        bsp_audio_set_spk_sample_rate(sample_rate);
        ESP_LOGI(TAG, "playback rate set to %u", (unsigned)sample_rate);
    }
}

void ai_voice_set_volume(uint8_t volume)
{
    bsp_audio_set_volume(volume);
}
