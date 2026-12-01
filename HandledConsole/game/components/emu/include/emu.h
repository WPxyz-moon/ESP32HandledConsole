#pragma once

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

#define EMU_WIDTH  240
#define EMU_HEIGHT 240

typedef struct {
    const char *name;
    esp_err_t (*init)(const char *rom_path);
    void (*deinit)(void);
    void (*reset)(void);
    void (*run_frame)(void);
    const uint16_t *(*framebuffer)(void);
    void (*set_input)(uint8_t nes_buttons);
    size_t (*read_audio)(int16_t *dst, size_t max_samples);
    esp_err_t (*save_sram)(const char *path);
    esp_err_t (*load_sram)(const char *path);
} emu_backend_t;

esp_err_t emu_init(const char *rom_path);
void emu_deinit(void);
void emu_reset(void);
void emu_run_frame(void);

const uint16_t *emu_framebuffer(void);
void emu_set_input(uint8_t nes_buttons);
size_t emu_read_audio(int16_t *dst, size_t max_samples);

esp_err_t emu_save_sram(const char *path);
esp_err_t emu_load_sram(const char *path);
const char *emu_name(void);

#ifdef __cplusplus
}
#endif
