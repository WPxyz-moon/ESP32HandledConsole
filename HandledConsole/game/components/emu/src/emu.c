#include "emu.h"

#include "esp_log.h"

static const char *TAG = "emu";

extern const emu_backend_t emu_stub_backend;
extern const emu_backend_t emu_nofrendo_backend;

#if CONFIG_EMU_BACKEND_STUB
static const emu_backend_t *s_backend = &emu_stub_backend;
#else
static const emu_backend_t *s_backend = &emu_nofrendo_backend;
#endif

esp_err_t emu_init(const char *rom_path)
{
    if (s_backend == NULL || s_backend->init == NULL) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    ESP_LOGI(TAG, "backend=%s rom=%s", emu_name(), rom_path);
    return s_backend->init(rom_path);
}

void emu_deinit(void)
{
    if (s_backend != NULL && s_backend->deinit != NULL) {
        s_backend->deinit();
    }
}

void emu_reset(void)
{
    if (s_backend != NULL && s_backend->reset != NULL) {
        s_backend->reset();
    }
}

void emu_run_frame(void)
{
    if (s_backend != NULL && s_backend->run_frame != NULL) {
        s_backend->run_frame();
    }
}

const uint16_t *emu_framebuffer(void)
{
    if (s_backend == NULL || s_backend->framebuffer == NULL) {
        return NULL;
    }
    return s_backend->framebuffer();
}

void emu_set_input(uint8_t nes_buttons)
{
    if (s_backend != NULL && s_backend->set_input != NULL) {
        s_backend->set_input(nes_buttons);
    }
}

size_t emu_read_audio(int16_t *dst, size_t max_samples)
{
    if (s_backend == NULL || s_backend->read_audio == NULL) {
        return 0;
    }
    return s_backend->read_audio(dst, max_samples);
}

esp_err_t emu_save_sram(const char *path)
{
    if (s_backend == NULL || s_backend->save_sram == NULL) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    return s_backend->save_sram(path);
}

esp_err_t emu_load_sram(const char *path)
{
    if (s_backend == NULL || s_backend->load_sram == NULL) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    return s_backend->load_sram(path);
}

const char *emu_name(void)
{
    return (s_backend != NULL && s_backend->name != NULL) ? s_backend->name
                                                          : "none";
}
