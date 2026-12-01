#include "game_ui.h"
#include "game_font.h"

#include "bsp_display.h"
#include "esp_check.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

#include <stdbool.h>
#include <string.h>

static const char *TAG = "game_ui";
static uint16_t *s_fb;
static bool s_ready;

uint16_t game_ui_rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

esp_err_t game_ui_init(void)
{
    if (s_ready) {
        return ESP_OK;
    }

    s_fb = heap_caps_malloc(GAME_UI_WIDTH * GAME_UI_HEIGHT * sizeof(uint16_t),
                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_fb == NULL) {
        ESP_LOGE(TAG, "UI framebuffer allocation failed");
        return ESP_ERR_NO_MEM;
    }

    memset(s_fb, 0, GAME_UI_WIDTH * GAME_UI_HEIGHT * sizeof(uint16_t));
    s_ready = true;
    return ESP_OK;
}

void game_ui_clear(uint16_t color)
{
    if (s_fb == NULL) {
        return;
    }
    for (size_t i = 0; i < (size_t)GAME_UI_WIDTH * GAME_UI_HEIGHT; ++i) {
        s_fb[i] = color;
    }
}

void game_ui_fill_rect(int x, int y, int w, int h, uint16_t color)
{
    if (s_fb == NULL || w <= 0 || h <= 0) {
        return;
    }

    int x0 = x < 0 ? 0 : x;
    int y0 = y < 0 ? 0 : y;
    int x1 = x + w;
    int y1 = y + h;
    if (x1 > GAME_UI_WIDTH) {
        x1 = GAME_UI_WIDTH;
    }
    if (y1 > GAME_UI_HEIGHT) {
        y1 = GAME_UI_HEIGHT;
    }

    for (int row = y0; row < y1; ++row) {
        uint16_t *dst = s_fb + (size_t)row * GAME_UI_WIDTH;
        for (int col = x0; col < x1; ++col) {
            dst[col] = color;
        }
    }
}

static void draw_char(int x, int y, unsigned char c, uint16_t fg, uint16_t bg,
                      uint8_t scale)
{
    if (scale == 0) {
        scale = 1;
    }
    if (c >= 'a' && c <= 'z') {
        c = (unsigned char)(c - 'a' + 'A');
    }
    if (c < 32 || c > 127) {
        c = '?';
    }

    const uint8_t *glyph = game_font8x8[c];
    for (int row = 0; row < 8; ++row) {
        for (int col = 0; col < 8; ++col) {
            uint16_t color = (glyph[row] & (1U << col)) ? fg : bg;
            game_ui_fill_rect(x + col * scale, y + row * scale, scale, scale,
                              color);
        }
    }
}

void game_ui_text(int x, int y, const char *text, uint16_t fg, uint16_t bg,
                  uint8_t scale)
{
    if (text == NULL) {
        return;
    }
    if (scale == 0) {
        scale = 1;
    }

    int cursor = x;
    while (*text != '\0') {
        if (*text == '\n') {
            y += 8 * scale;
            cursor = x;
            ++text;
            continue;
        }
        draw_char(cursor, y, (unsigned char)*text, fg, bg, scale);
        cursor += 8 * scale;
        ++text;
    }
}

void game_ui_text_center(int y, const char *text, uint16_t fg, uint16_t bg,
                         uint8_t scale)
{
    if (text == NULL) {
        return;
    }
    if (scale == 0) {
        scale = 1;
    }

    size_t len = strlen(text);
    int width = (int)len * 8 * scale;
    int x = (GAME_UI_WIDTH - width) / 2;
    if (x < 0) {
        x = 0;
    }
    game_ui_text(x, y, text, fg, bg, scale);
}

esp_err_t game_ui_present(void)
{
    if (!s_ready || s_fb == NULL) {
        return ESP_ERR_INVALID_STATE;
    }
    return bsp_display_flush(0, 0, GAME_UI_WIDTH, GAME_UI_HEIGHT, s_fb);
}
