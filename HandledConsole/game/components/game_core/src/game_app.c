#include "game_app.h"
#include "game_audio.h"
#include "game_input.h"
#include "game_save.h"
#include "game_settings.h"
#include "game_ui.h"
#include "game_video.h"
#include "rom_browser.h"

#include "bsp_audio.h"
#include "bsp_display.h"
#include "bsp_storage.h"
#include "emu.h"
#include "esp_check.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "ota_manager.h"
#include "system.h"

#include <stdio.h>
#include <string.h>

static const char *TAG = "game_app";

typedef enum {
    PAUSE_RESUME = 0,
    PAUSE_EXIT,
} pause_action_t;

static uint16_t c_bg(void) { return game_ui_rgb565(8, 12, 24); }
static uint16_t c_fg(void) { return game_ui_rgb565(220, 230, 240); }
static uint16_t c_dim(void) { return game_ui_rgb565(120, 135, 150); }
static uint16_t c_accent(void) { return game_ui_rgb565(80, 200, 255); }
static uint16_t c_sel(void) { return game_ui_rgb565(30, 80, 180); }

static void wait_for_key(uint32_t timeout_ms)
{
    int64_t end = esp_timer_get_time() + (int64_t)timeout_ms * 1000;
    while (esp_timer_get_time() < end) {
        game_input_update();
        if (game_input_take_edge(BSP_KEY_A) ||
            game_input_take_edge(BSP_KEY_B) ||
            game_input_take_edge(BSP_KEY_START)) {
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(30));
    }
}

static void show_message(const char *title, const char *line, uint32_t hold_ms)
{
    game_ui_clear(c_bg());
    game_ui_text_center(32, title, c_accent(), c_bg(), 2);
    if (line != NULL) {
        game_ui_text_center(110, line, c_fg(), c_bg(), 1);
    }
    game_ui_text_center(240, "PRESS A / B / START", c_dim(), c_bg(), 1);
    game_ui_present();
    wait_for_key(hold_ms);
}

static void exit_to_factory(void)
{
    game_ui_clear(c_bg());
    game_ui_text_center(110, "EXITING TO FACTORY", c_accent(), c_bg(), 2);
    game_ui_present();

    system_prepare_switch();
    bsp_display_set_backlight(0);
    bsp_audio_deinit();
    bsp_storage_sd_unmount();

    esp_err_t err = ota_manager_boot_factory();
    ESP_LOGE(TAG, "boot factory failed: %s", esp_err_to_name(err));
    show_message("EXIT FAILED", esp_err_to_name(err), 3000);
}

static pause_action_t pause_menu(const char *rom_path)
{
    static const char *options[] = {
        "RESUME",
        "SAVE SRAM",
        "LOAD SRAM",
        "RESET",
        "EXIT TO FACTORY",
    };
    const int count = (int)(sizeof(options) / sizeof(options[0]));
    int selected = 0;
    pause_action_t action = PAUSE_RESUME;

    while (true) {
        game_ui_clear(c_bg());
        game_ui_text_center(24, "PAUSED", c_accent(), c_bg(), 2);
        game_ui_text_center(52, "START / B: RESUME", c_dim(), c_bg(), 1);

        for (int i = 0; i < count; ++i) {
            int y = 92 + i * 26;
            bool is_sel = (i == selected);
            uint16_t bg = is_sel ? c_sel() : c_bg();
            uint16_t fg = is_sel ? game_ui_rgb565(255, 255, 255) : c_fg();
            if (is_sel) {
                game_ui_fill_rect(24, y - 3, 192, 22, bg);
            }
            game_ui_text(36, y, options[i], fg, bg, 1);
        }

        game_ui_text_center(260, "UP/DOWN  A:SELECT", c_dim(), c_bg(), 1);
        game_ui_present();

        game_input_update();
        if (game_input_take_edge(BSP_KEY_UP)) {
            selected = (selected + count - 1) % count;
        }
        if (game_input_take_edge(BSP_KEY_DOWN)) {
            selected = (selected + 1) % count;
        }
        if (game_input_take_edge(BSP_KEY_B) ||
            game_input_take_edge(BSP_KEY_START)) {
            return PAUSE_RESUME;
        }
        if (!game_input_take_edge(BSP_KEY_A)) {
            vTaskDelay(pdMS_TO_TICKS(30));
            continue;
        }

        char path[256];
        switch (selected) {
        case 0:
            return PAUSE_RESUME;
        case 1:
            if (game_save_sram_path(rom_path, path, sizeof(path)) == ESP_OK) {
                esp_err_t err = emu_save_sram(path);
                show_message("SAVE", esp_err_to_name(err), 1200);
            } else {
                show_message("SAVE FAILED", "NO SD CARD", 1200);
            }
            break;
        case 2:
            if (game_save_sram_path(rom_path, path, sizeof(path)) == ESP_OK) {
                esp_err_t err = emu_load_sram(path);
                show_message("LOAD", esp_err_to_name(err), 1200);
            } else {
                show_message("LOAD FAILED", "NO SD CARD", 1200);
            }
            break;
        case 3:
            emu_reset();
            return PAUSE_RESUME;
        case 4:
            action = PAUSE_EXIT;
            return action;
        default:
            return PAUSE_RESUME;
        }
    }
}

static void session_run(const char *rom_path)
{
    const game_settings_t *cfg = game_settings_get();
    const uint16_t *fb = emu_framebuffer();
    if (fb == NULL) {
        show_message("EMU ERROR", "NO FRAMEBUFFER", 1500);
        return;
    }

    int display_div = 2 + cfg->frameskip;
    if (display_div < 1) {
        display_div = 1;
    }

    int64_t next_us = esp_timer_get_time();
    uint32_t frame = 0;
    bool leaving = false;

    while (!leaving) {
        game_input_update();

        if (game_input_take_exit_combo()) {
            leaving = true;
            break;
        }

        if (game_input_take_start_long()) {
            if (pause_menu(rom_path) == PAUSE_EXIT) {
                leaving = true;
                break;
            }
            game_video_present(fb);
        }

        emu_set_input(game_input_nes_buttons());
        emu_run_frame();

        if ((frame % (uint32_t)display_div) == 0) {
            esp_err_t err = game_video_present(fb);
            if (err != ESP_OK) {
                ESP_LOGW(TAG, "present failed: %s", esp_err_to_name(err));
            }
        }

        int16_t audio[256];
        size_t samples = emu_read_audio(audio, 256);
        if (samples > 0) {
            game_audio_push(audio, samples, 0);
        }

        ++frame;
        next_us += 16667;
        int64_t now = esp_timer_get_time();
        if (now < next_us) {
            vTaskDelay(pdMS_TO_TICKS((next_us - now + 999) / 1000));
        } else {
            next_us = now;
        }
    }

    char path[256];
    if (game_save_sram_path(rom_path, path, sizeof(path)) == ESP_OK) {
        esp_err_t err = emu_save_sram(path);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "save sram: %s", esp_err_to_name(err));
        }
    }

    if (leaving) {
        exit_to_factory();
    }
}

esp_err_t game_app_run(void)
{
    ESP_ERROR_CHECK(game_ui_init());
    ESP_ERROR_CHECK(game_video_init());
    game_input_init();
    ESP_ERROR_CHECK(game_settings_init());
    ESP_ERROR_CHECK(game_audio_init(game_settings_get()->volume));
    game_save_init();

    bsp_display_set_backlight(game_settings_get()->brightness);

    while (true) {
        char rom_path[256];
        rom_browser_result_t result =
            rom_browser_run(rom_path, sizeof(rom_path));

        if (result == ROM_BROWSER_EXIT) {
            exit_to_factory();
            continue;
        }
        if (result != ROM_BROWSER_SELECTED) {
            continue;
        }

        esp_err_t err = emu_init(rom_path);
        if (err != ESP_OK) {
            show_message("LOAD FAILED", esp_err_to_name(err), 1500);
            continue;
        }

        /* Continue a battery-backed SRAM save if one exists. */
        char sram_path[256];
        if (game_save_sram_path(rom_path, sram_path, sizeof(sram_path)) == ESP_OK) {
            esp_err_t load_err = emu_load_sram(sram_path);
            if (load_err != ESP_OK && load_err != ESP_ERR_NOT_FOUND &&
                load_err != ESP_ERR_NOT_SUPPORTED) {
                ESP_LOGW(TAG, "SRAM load failed: %s", esp_err_to_name(load_err));
            }
        }

        game_settings_set_last_rom(rom_path);
        game_audio_beep(880, 60);

        game_ui_clear(c_bg());
        game_ui_present();

        session_run(rom_path);
        emu_deinit();
    }
}
