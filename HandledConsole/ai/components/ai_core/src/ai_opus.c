#include "ai_opus.h"
#include "ai_config.h"

#include <string.h>

#include "esp_log.h"
#include "esp_opus_dec.h"
#include "esp_opus_enc.h"

#define TAG "ai_opus"

static void *s_enc;
static void *s_dec;
static int s_in_bytes;
static int s_out_bytes;
static uint32_t s_dec_rate;

static esp_err_t open_decoder(uint32_t sample_rate)
{
    if (s_dec != NULL) {
        esp_opus_dec_close(s_dec);
        s_dec = NULL;
    }

    esp_opus_dec_cfg_t cfg = {
        .sample_rate = sample_rate,
        .channel = 1,
        .frame_duration = ESP_OPUS_DEC_FRAME_DURATION_INVALID,
        .self_delimited = false,
    };
    esp_audio_err_t err = esp_opus_dec_open(&cfg, sizeof(cfg), &s_dec);
    if (err != ESP_AUDIO_ERR_OK) {
        ESP_LOGE(TAG, "decoder open failed: %d", (int)err);
        s_dec = NULL;
        return ESP_FAIL;
    }
    s_dec_rate = sample_rate;
    return ESP_OK;
}

esp_err_t ai_opus_init(void)
{
    esp_opus_enc_config_t ecfg = ESP_OPUS_ENC_CONFIG_DEFAULT();
    ecfg.sample_rate = AI_AUDIO_SAMPLE_RATE;
    ecfg.channel = 1;
    ecfg.bits_per_sample = 16;
    ecfg.bitrate = AI_OPUS_BITRATE;
    ecfg.frame_duration = ESP_OPUS_ENC_FRAME_DURATION_60_MS;
    ecfg.application_mode = ESP_OPUS_ENC_APPLICATION_VOIP;
    ecfg.complexity = 5;
    ecfg.enable_fec = false;
    ecfg.enable_dtx = false;
    ecfg.enable_vbr = false;

    esp_audio_err_t err = esp_opus_enc_open(&ecfg, sizeof(ecfg), &s_enc);
    if (err != ESP_AUDIO_ERR_OK) {
        ESP_LOGE(TAG, "encoder open failed: %d", (int)err);
        return ESP_FAIL;
    }
    err = esp_opus_enc_get_frame_size(s_enc, &s_in_bytes, &s_out_bytes);
    if (err != ESP_AUDIO_ERR_OK) {
        ESP_LOGE(TAG, "encoder frame size failed: %d", (int)err);
        return ESP_FAIL;
    }

    esp_err_t ret = open_decoder(AI_AUDIO_SAMPLE_RATE);
    if (ret != ESP_OK) {
        return ret;
    }

    ESP_LOGI(TAG, "encoder in=%d out=%d", s_in_bytes, s_out_bytes);
    return ESP_OK;
}

void ai_opus_deinit(void)
{
    if (s_enc != NULL) {
        esp_opus_enc_close(s_enc);
        s_enc = NULL;
    }
    if (s_dec != NULL) {
        esp_opus_dec_close(s_dec);
        s_dec = NULL;
    }
}

int ai_opus_frame_in_bytes(void)
{
    return s_in_bytes;
}

int ai_opus_frame_out_bytes(void)
{
    return s_out_bytes;
}

int ai_opus_encode(const int16_t *pcm, size_t samples,
                   uint8_t *out, size_t out_cap)
{
    if (s_enc == NULL || pcm == NULL || out == NULL ||
        samples * 2 > (size_t)s_in_bytes) {
        return -1;
    }

    esp_audio_enc_in_frame_t in = {
        .buffer = (uint8_t *)pcm,
        .len = (uint32_t)(samples * 2),
    };
    esp_audio_enc_out_frame_t out_frame = {
        .buffer = out,
        .len = (uint32_t)out_cap,
    };
    esp_audio_err_t err = esp_opus_enc_process(s_enc, &in, &out_frame);
    if (err != ESP_AUDIO_ERR_OK) {
        return -1;
    }
    return (int)out_frame.encoded_bytes;
}

int ai_opus_decode(const uint8_t *data, size_t len,
                   int16_t *pcm, size_t out_samples)
{
    if (s_dec == NULL || data == NULL || pcm == NULL) {
        return -1;
    }

    esp_audio_dec_in_raw_t raw = {
        .buffer = (uint8_t *)data,
        .len = (uint32_t)len,
    };
    esp_audio_dec_out_frame_t frame = {
        .buffer = (uint8_t *)pcm,
        .len = (uint32_t)(out_samples * 2),
    };
    esp_audio_dec_info_t info = {0};
    esp_audio_err_t err = esp_opus_dec_decode(s_dec, &raw, &frame, &info);
    if (err != ESP_AUDIO_ERR_OK) {
        return -1;
    }
    return (int)(frame.decoded_size / 2);
}

esp_err_t ai_opus_set_decoder_rate(uint32_t sample_rate)
{
    if (sample_rate != 16000 && sample_rate != 24000 &&
        sample_rate != 48000) {
        return ESP_ERR_INVALID_ARG;
    }
    if (sample_rate == s_dec_rate) {
        return ESP_OK;
    }
    return open_decoder(sample_rate);
}
