#include "game_settings.h"

#include "settings.h"
#include "esp_log.h"

#include <string.h>

static const char *TAG = "game_settings";

static const char *KEY_VOLUME    = "game.volume";
static const char *KEY_BRIGHT    = "game.brightness";
static const char *KEY_FRAMESKIP = "game.frameskip";
static const char *KEY_LAST_ROM  = "game.last_rom";

static game_settings_t s_settings;
static bool s_ready;

esp_err_t game_settings_init(void)
{
    if (s_ready) {
        return ESP_OK;
    }

    memset(&s_settings, 0, sizeof(s_settings));
    s_settings.volume = 70;
    s_settings.brightness = 80;
    s_settings.frameskip = 0;

    uint8_t value = 0;
    if (settings_get_u8(KEY_VOLUME, &value) == ESP_OK) {
        s_settings.volume = value > 100 ? 100 : value;
    }
    if (settings_get_u8(KEY_BRIGHT, &value) == ESP_OK) {
        s_settings.brightness = value > 100 ? 100 : value;
    }
    if (settings_get_u8(KEY_FRAMESKIP, &value) == ESP_OK) {
        s_settings.frameskip = value > 2 ? 2 : value;
    }

    size_t len = sizeof(s_settings.last_rom);
    if (settings_get_str(KEY_LAST_ROM, s_settings.last_rom, &len) != ESP_OK) {
        s_settings.last_rom[0] = '\0';
    }

    s_ready = true;
    ESP_LOGI(TAG, "volume=%u brightness=%u frameskip=%u",
             s_settings.volume, s_settings.brightness, s_settings.frameskip);
    return ESP_OK;
}

const game_settings_t *game_settings_get(void)
{
    return &s_settings;
}

esp_err_t game_settings_set_volume(uint8_t volume)
{
    if (volume > 100) {
        volume = 100;
    }
    s_settings.volume = volume;
    return settings_set_u8(KEY_VOLUME, volume);
}

esp_err_t game_settings_set_brightness(uint8_t brightness)
{
    if (brightness > 100) {
        brightness = 100;
    }
    s_settings.brightness = brightness;
    return settings_set_u8(KEY_BRIGHT, brightness);
}

esp_err_t game_settings_set_frameskip(uint8_t frameskip)
{
    if (frameskip > 2) {
        frameskip = 2;
    }
    s_settings.frameskip = frameskip;
    return settings_set_u8(KEY_FRAMESKIP, frameskip);
}

esp_err_t game_settings_set_last_rom(const char *path)
{
    if (path == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    strncpy(s_settings.last_rom, path, sizeof(s_settings.last_rom) - 1);
    s_settings.last_rom[sizeof(s_settings.last_rom) - 1] = '\0';
    return settings_set_str(KEY_LAST_ROM, s_settings.last_rom);
}
