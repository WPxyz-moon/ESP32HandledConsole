#include "game_video.h"

#include "bsp_display.h"
#include "esp_heap_caps.h"
#include "esp_log.h"

#include <string.h>

static const char *TAG = "game_video";
static uint16_t *s_fb;

esp_err_t game_video_init(void)
{
    if (s_fb != NULL) {
        return ESP_OK;
    }

    s_fb = heap_caps_malloc(GAME_VIDEO_WIDTH * GAME_VIDEO_HEIGHT *
                                sizeof(uint16_t),
                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_fb == NULL) {
        ESP_LOGE(TAG, "game framebuffer allocation failed");
        return ESP_ERR_NO_MEM;
    }

    memset(s_fb, 0, GAME_VIDEO_WIDTH * GAME_VIDEO_HEIGHT * sizeof(uint16_t));
    return ESP_OK;
}

void game_video_deinit(void)
{
    if (s_fb != NULL) {
        heap_caps_free(s_fb);
        s_fb = NULL;
    }
}

uint16_t *game_video_framebuffer(void)
{
    return s_fb;
}

void game_video_clear(uint16_t color)
{
    if (s_fb == NULL) {
        return;
    }
    for (size_t i = 0; i < (size_t)GAME_VIDEO_WIDTH * GAME_VIDEO_HEIGHT; ++i) {
        s_fb[i] = color;
    }
}

esp_err_t game_video_present(const uint16_t *framebuffer)
{
    if (framebuffer == NULL) {
        return ESP_ERR_INVALID_ARG;
    }
    return bsp_display_draw(0, GAME_VIDEO_Y, GAME_VIDEO_WIDTH,
                            GAME_VIDEO_HEIGHT, framebuffer);
}
