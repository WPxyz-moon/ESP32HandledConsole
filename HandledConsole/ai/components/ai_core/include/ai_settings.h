#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

esp_err_t ai_settings_init(void);

bool ai_settings_tls_skip(void);
uint8_t ai_settings_volume(void);
void ai_settings_set_volume(uint8_t volume);
uint8_t ai_settings_brightness(void);

esp_err_t ai_settings_client_id(char *buf, size_t len);

esp_err_t ai_settings_save_pet(const void *data, size_t len);
esp_err_t ai_settings_load_pet(void *data, size_t *len);
