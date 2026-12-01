#pragma once

#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define GAME_UI_WIDTH  240
#define GAME_UI_HEIGHT 280

uint16_t game_ui_rgb565(uint8_t r, uint8_t g, uint8_t b);

esp_err_t game_ui_init(void);
void game_ui_clear(uint16_t color);
void game_ui_fill_rect(int x, int y, int w, int h, uint16_t color);

/* Draw ASCII text. Lowercase is rendered as uppercase; unknown bytes become '?'. */
void game_ui_text(int x, int y, const char *text, uint16_t fg, uint16_t bg,
                  uint8_t scale);
void game_ui_text_center(int y, const char *text, uint16_t fg, uint16_t bg,
                         uint8_t scale);

esp_err_t game_ui_present(void);

#ifdef __cplusplus
}
#endif
