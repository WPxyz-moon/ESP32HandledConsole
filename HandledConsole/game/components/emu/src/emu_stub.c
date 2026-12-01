#include "emu.h"

#include "esp_heap_caps.h"
#include "esp_log.h"

#include <stdio.h>
#include <string.h>

#define NES_BTN_A 0x01

static const char *TAG = "emu_stub";

static uint16_t *s_fb;
static uint8_t s_input;
static uint32_t s_frame;
static char s_name[64];

static uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b)
{
    return (uint16_t)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

static void fill_rect(int x, int y, int w, int h, uint16_t color)
{
    if (s_fb == NULL) {
        return;
    }
    for (int row = y; row < y + h; ++row) {
        if (row < 0 || row >= EMU_HEIGHT) {
            continue;
        }
        for (int col = x; col < x + w; ++col) {
            if (col < 0 || col >= EMU_WIDTH) {
                continue;
            }
            s_fb[row * EMU_WIDTH + col] = color;
        }
    }
}

static esp_err_t stub_init(const char *rom_path)
{
    if (rom_path == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    FILE *f = fopen(rom_path, "rb");
    if (f == NULL) {
        ESP_LOGE(TAG, "open %s failed", rom_path);
        return ESP_ERR_NOT_FOUND;
    }

    uint8_t header[16];
    size_t got = fread(header, 1, sizeof(header), f);
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fclose(f);

    if (got != sizeof(header) || memcmp(header, "NES\x1a", 4) != 0) {
        ESP_LOGE(TAG, "not an iNES ROM: %s", rom_path);
        return ESP_ERR_INVALID_ARG;
    }

    if (s_fb == NULL) {
        s_fb = heap_caps_malloc(EMU_WIDTH * EMU_HEIGHT * sizeof(uint16_t),
                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (s_fb == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }

    const char *base = strrchr(rom_path, '/');
    base = base != NULL ? base + 1 : rom_path;
    strncpy(s_name, base, sizeof(s_name) - 1);
    s_name[sizeof(s_name) - 1] = '\0';

    uint8_t mapper = (uint8_t)((header[6] >> 4) | (header[7] & 0xF0));
    ESP_LOGI(TAG, "ROM %s size=%ld mapper=%u PRG=%u CHR=%u", s_name, size,
             mapper, header[4], header[5]);

    s_frame = 0;
    s_input = 0;
    fill_rect(0, 0, EMU_WIDTH, EMU_HEIGHT, rgb565(12, 16, 30));
    return ESP_OK;
}

static void stub_deinit(void)
{
    if (s_fb != NULL) {
        heap_caps_free(s_fb);
        s_fb = NULL;
    }
    s_name[0] = '\0';
}

static void stub_reset(void)
{
    s_frame = 0;
    s_input = 0;
}

static void stub_run_frame(void)
{
    if (s_fb == NULL) {
        return;
    }

    static const uint8_t bars[8][3] = {
        {255, 0, 0},   {255, 128, 0}, {255, 255, 0}, {0, 220, 0},
        {0, 220, 255}, {0, 80, 255},  {160, 0, 255}, {255, 255, 255},
    };

    for (int x = 0; x < EMU_WIDTH; ++x) {
        int bar = (x * 8) / EMU_WIDTH;
        uint8_t r = bars[bar][0];
        uint8_t g = bars[bar][1];
        uint8_t b = bars[bar][2];
        if (s_input & NES_BTN_A) {
            r = (uint8_t)(255 - r);
            g = (uint8_t)(255 - g);
            b = (uint8_t)(255 - b);
        }
        uint16_t color = rgb565(r, g, b);
        for (int y = 0; y < EMU_HEIGHT; ++y) {
            s_fb[y * EMU_WIDTH + x] = color;
        }
    }

    int box_x = (int)((s_frame * 2) % (EMU_WIDTH - 24));
    int box_y = 100 + (int)((s_frame / 2) % 40);
    fill_rect(box_x, box_y, 24, 24, rgb565(0, 0, 0));
    fill_rect(box_x + 2, box_y + 2, 20, 20, rgb565(255, 255, 255));

    ++s_frame;
}

static const uint16_t *stub_framebuffer(void)
{
    return s_fb;
}

static void stub_set_input(uint8_t nes_buttons)
{
    s_input = nes_buttons;
}

static size_t stub_read_audio(int16_t *dst, size_t max_samples)
{
    (void)dst;
    (void)max_samples;
    return 0;
}

static esp_err_t stub_save_sram(const char *path)
{
    (void)path;
    return ESP_ERR_NOT_SUPPORTED;
}

static esp_err_t stub_load_sram(const char *path)
{
    (void)path;
    return ESP_ERR_NOT_SUPPORTED;
}

const emu_backend_t emu_stub_backend = {
    .name = "stub",
    .init = stub_init,
    .deinit = stub_deinit,
    .reset = stub_reset,
    .run_frame = stub_run_frame,
    .framebuffer = stub_framebuffer,
    .set_input = stub_set_input,
    .read_audio = stub_read_audio,
    .save_sram = stub_save_sram,
    .load_sram = stub_load_sram,
};
