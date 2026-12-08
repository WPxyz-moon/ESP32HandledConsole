#include "emu.h"

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "esp_heap_caps.h"
#include "esp_log.h"

#include "nofrendo.h"
#include "nes/nes.h"

#define AUDIO_RING_SAMPLES 4096
#define NES_VIDBUF_SIZE (NES_SCREEN_PITCH * NES_SCREEN_HEIGHT)

static const char *TAG = "emu_nofrendo";

static uint8_t *s_vidbuf;
static uint16_t *s_fb;
static uint16_t *s_palette;
static int16_t s_audio[AUDIO_RING_SAMPLES];
static size_t s_audio_head;
static size_t s_audio_tail;
static size_t s_audio_count;
static bool s_core_inited;

static void audio_reset(void)
{
    s_audio_head = 0;
    s_audio_tail = 0;
    s_audio_count = 0;
}

static void audio_push(const int16_t *samples, size_t count)
{
    for (size_t i = 0; i < count; ++i) {
        if (s_audio_count == AUDIO_RING_SAMPLES) {
            /* Drop the oldest sample; APU audio should never block the frame. */
            s_audio_head = (s_audio_head + 1) % AUDIO_RING_SAMPLES;
            --s_audio_count;
        }
        s_audio[s_audio_tail] = samples[i];
        s_audio_tail = (s_audio_tail + 1) % AUDIO_RING_SAMPLES;
        ++s_audio_count;
    }
}

static size_t audio_pop(int16_t *dst, size_t max_samples)
{
    size_t n = 0;
    while (n < max_samples && s_audio_count > 0) {
        dst[n++] = s_audio[s_audio_head];
        s_audio_head = (s_audio_head + 1) % AUDIO_RING_SAMPLES;
        --s_audio_count;
    }
    return n;
}

static void blit(const uint8_t *vidbuf)
{
    if (vidbuf == NULL || s_fb == NULL || s_palette == NULL) {
        return;
    }

    /* Nofrendo's visible 256x240 area starts at x=8. Crop 8px each side
     * so it maps onto the 240x240 game area. */
    const int src_x = NES_SCREEN_OVERDRAW + 8;
    for (int y = 0; y < EMU_HEIGHT; ++y) {
        const uint8_t *src = vidbuf + (size_t)y * NES_SCREEN_PITCH + src_x;
        uint16_t *dst = s_fb + (size_t)y * EMU_WIDTH;
        for (int x = 0; x < EMU_WIDTH; ++x) {
            dst[x] = s_palette[src[x]];
        }
    }
}

static void cleanup(void)
{
    if (s_core_inited) {
        nes_shutdown();
        s_core_inited = false;
    }
    if (s_vidbuf != NULL) {
        heap_caps_free(s_vidbuf);
        s_vidbuf = NULL;
    }
    if (s_fb != NULL) {
        heap_caps_free(s_fb);
        s_fb = NULL;
    }
    free(s_palette);
    s_palette = NULL;
    audio_reset();
}

static esp_err_t nofrendo_backend_init(const char *rom_path)
{
    if (rom_path == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    cleanup();

    s_vidbuf = heap_caps_malloc(NES_VIDBUF_SIZE,
                                MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_fb = heap_caps_malloc(EMU_WIDTH * EMU_HEIGHT * sizeof(uint16_t),
                            MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    s_palette = nofrendo_buildpalette(NES_PALETTE_NTSC, 16);
    if (s_vidbuf == NULL || s_fb == NULL || s_palette == NULL) {
        ESP_LOGE(TAG, "PSRAM allocation failed");
        cleanup();
        return ESP_ERR_NO_MEM;
    }
    memset(s_fb, 0, EMU_WIDTH * EMU_HEIGHT * sizeof(uint16_t));

    if (nofrendo_init(SYS_DETECT, 44100, false, (void *)blit, NULL, NULL) < 0) {
        ESP_LOGE(TAG, "nofrendo_init failed");
        cleanup();
        return ESP_FAIL;
    }
    s_core_inited = true;

    if (nes_loadfile(rom_path) < 0) {
        ESP_LOGE(TAG, "nes_loadfile failed: %s", rom_path);
        cleanup();
        return ESP_FAIL;
    }

    /* nes_loadfile() resets the machine and clears vidbuf; restore it. */
    nes_setvidbuf(s_vidbuf);
    input_update(0, 0);
    input_update(1, 0);
    audio_reset();

    ESP_LOGI(TAG, "nofrendo ready: %s", rom_path);
    return ESP_OK;
}

static void nofrendo_backend_deinit(void)
{
    cleanup();
}

static void nofrendo_backend_reset(void)
{
    if (!s_core_inited) {
        return;
    }
    nes_reset(true);
    nes_setvidbuf(s_vidbuf);
    audio_reset();
}

static void nofrendo_backend_run_frame(void)
{
    if (!s_core_inited) {
        return;
    }
    nes_emulate(true);

    nes_t *nes = nes_getptr();
    if (nes != NULL && nes->apu != NULL && nes->apu->buffer != NULL &&
        nes->apu->samples_per_frame > 0) {
        audio_push(nes->apu->buffer, (size_t)nes->apu->samples_per_frame);
    }
}

static const uint16_t *nofrendo_backend_framebuffer(void)
{
    return s_fb;
}

static void nofrendo_backend_set_input(uint8_t nes_buttons)
{
    input_update(0, nes_buttons);
    input_update(1, 0);
}

static size_t nofrendo_backend_read_audio(int16_t *dst, size_t max_samples)
{
    if (dst == NULL || max_samples == 0) {
        return 0;
    }
    return audio_pop(dst, max_samples);
}

static bool rom_has_battery(void)
{
    nes_t *nes = nes_getptr();
    return nes != NULL && nes->cart != NULL && nes->cart->battery &&
           nes->cart->prg_ram != NULL;
}

static esp_err_t nofrendo_backend_save_sram(const char *path)
{
    if (path == NULL || !rom_has_battery()) {
        return ESP_ERR_NOT_SUPPORTED;
    }

    rom_savesram(path);
    return access(path, F_OK) == 0 ? ESP_OK : ESP_FAIL;
}

static esp_err_t nofrendo_backend_load_sram(const char *path)
{
    if (path == NULL || !rom_has_battery()) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    if (access(path, F_OK) != 0) {
        return ESP_ERR_NOT_FOUND;
    }

    rom_loadsram(path);
    return ESP_OK;
}

const emu_backend_t emu_nofrendo_backend = {
    .name = "nofrendo",
    .init = nofrendo_backend_init,
    .deinit = nofrendo_backend_deinit,
    .reset = nofrendo_backend_reset,
    .run_frame = nofrendo_backend_run_frame,
    .framebuffer = nofrendo_backend_framebuffer,
    .set_input = nofrendo_backend_set_input,
    .read_audio = nofrendo_backend_read_audio,
    .save_sram = nofrendo_backend_save_sram,
    .load_sram = nofrendo_backend_load_sram,
};
