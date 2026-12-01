#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GAME_SETTINGS_ROM_MAX 128

typedef struct {
    uint8_t volume;
    uint8_t brightness;
    uint8_t frameskip;
    char last_rom[GAME_SETTINGS_ROM_MAX];
} game_settings_t;

esp_err_t game_settings_init(void);
const game_settings_t *game_settings_get(void);

esp_err_t game_settings_set_volume(uint8_t volume);
esp_err_t game_settings_set_brightness(uint8_t brightness);
esp_err_t game_settings_set_frameskip(uint8_t frameskip);
esp_err_t game_settings_set_last_rom(const char *path);

#ifdef __cplusplus
}
#endif
