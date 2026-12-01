#pragma once

#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GAME_VIDEO_WIDTH  240
#define GAME_VIDEO_HEIGHT 240
#define GAME_VIDEO_Y      20

esp_err_t game_video_init(void);
void game_video_deinit(void);

uint16_t *game_video_framebuffer(void);
void game_video_clear(uint16_t color);

/* Present a 240x240 RGB565 little-endian frame at y=20. */
esp_err_t game_video_present(const uint16_t *framebuffer);

#ifdef __cplusplus
}
#endif
