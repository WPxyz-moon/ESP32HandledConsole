#pragma once

#include <stddef.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t game_save_init(void);

esp_err_t game_save_sram_path(const char *rom_path, char *out, size_t out_len);
esp_err_t game_save_state_path(const char *rom_path, char *out, size_t out_len);

esp_err_t game_save_write_atomic(const char *path, const void *data, size_t len);
esp_err_t game_save_read(const char *path, void *data, size_t max_len,
                         size_t *out_len);

#ifdef __cplusplus
}
#endif
