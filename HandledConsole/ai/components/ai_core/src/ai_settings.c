#include "ai_settings.h"

#include <stdio.h>
#include <string.h>

#include "ai_config.h"
#include "esp_log.h"
#include "esp_random.h"
#include "settings.h"

#define TAG "ai_settings"

#define KEY_TLS_SKIP   "ai.tls_skip"
#define KEY_CLIENT_ID  "ai.client_uuid"
#define KEY_PET        "pet.state"
#define KEY_VOLUME     "audio.volume"
#define KEY_BRIGHTNESS "ui.brightness"

static bool s_tls_skip = AI_TLS_INSECURE_DEFAULT ? true : false;
static uint8_t s_volume = 60;
static uint8_t s_brightness = 70;
static char s_client_id[40];

static void make_client_id(char *buf, size_t cap)
{
    snprintf(buf, cap, "%08x-%04x-4%03x-8%03x-%08x%04x",
             (unsigned)esp_random(),
             (unsigned)(esp_random() & 0xffff),
             (unsigned)(esp_random() & 0xfff),
             (unsigned)(esp_random() & 0xfff),
             (unsigned)esp_random(),
             (unsigned)(esp_random() & 0xffff));
}

esp_err_t ai_settings_init(void)
{
    uint8_t v = 0;

    if (settings_get_u8(KEY_TLS_SKIP, &v) == ESP_OK) {
        s_tls_skip = v != 0;
    } else {
        s_tls_skip = AI_TLS_INSECURE_DEFAULT ? true : false;
    }

    if (settings_get_u8(KEY_VOLUME, &v) == ESP_OK && v <= 100) {
        s_volume = v;
    }
    if (settings_get_u8(KEY_BRIGHTNESS, &v) == ESP_OK && v <= 100) {
        s_brightness = v;
    }

    size_t len = sizeof(s_client_id);
    if (settings_get_str(KEY_CLIENT_ID, s_client_id, &len) != ESP_OK ||
        s_client_id[0] == '\0') {
        make_client_id(s_client_id, sizeof(s_client_id));
        settings_set_str(KEY_CLIENT_ID, s_client_id);
    }

    ESP_LOGI(TAG, "tls_skip=%d volume=%u brightness=%u client=%s",
             s_tls_skip, s_volume, s_brightness, s_client_id);
    return ESP_OK;
}

bool ai_settings_tls_skip(void)
{
    return s_tls_skip;
}

uint8_t ai_settings_volume(void)
{
    return s_volume;
}

void ai_settings_set_volume(uint8_t volume)
{
    if (volume > 100) {
        volume = 100;
    }
    s_volume = volume;
    settings_set_u8(KEY_VOLUME, volume);
}

uint8_t ai_settings_brightness(void)
{
    return s_brightness;
}

esp_err_t ai_settings_client_id(char *buf, size_t len)
{
    if (buf == NULL || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    strncpy(buf, s_client_id, len - 1);
    buf[len - 1] = '\0';
    return ESP_OK;
}

esp_err_t ai_settings_save_pet(const void *data, size_t len)
{
    return settings_set_blob(KEY_PET, data, len);
}

esp_err_t ai_settings_load_pet(void *data, size_t *len)
{
    return settings_get_blob(KEY_PET, data, len);
}
