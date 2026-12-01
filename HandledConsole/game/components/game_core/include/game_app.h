#pragma once

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Top-level game application: ROM browser -> emulator session -> pause/exit. */
esp_err_t game_app_run(void);

#ifdef __cplusplus
}
#endif
