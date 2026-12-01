#include "rom_browser.h"
#include "game_input.h"
#include "game_ui.h"

#include "bsp_storage.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <dirent.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#define ROM_MAX      64
#define ROM_NAME_MAX 128
#define ROM_PATH_MAX 256
#define ROM_VISIBLE  10

typedef struct {
    char name[ROM_NAME_MAX];
    char path[ROM_PATH_MAX];
} rom_entry_t;

static const char *TAG = "rom_browser";
static rom_entry_t s_roms[ROM_MAX];
static int s_count;
static bool s_sd_ready;

static uint16_t color_bg(void) { return game_ui_rgb565(8, 12, 24); }
static uint16_t color_fg(void) { return game_ui_rgb565(220, 230, 240); }
static uint16_t color_dim(void) { return game_ui_rgb565(120, 135, 150); }
static uint16_t color_sel(void) { return game_ui_rgb565(30, 80, 180); }
static uint16_t color_accent(void) { return game_ui_rgb565(80, 200, 255); }

static bool has_nes_ext(const char *name)
{
    size_t len = strlen(name);
    return len > 4 && strcasecmp(name + len - 4, ".nes") == 0;
}

static int compare_roms(const void *a, const void *b)
{
    const rom_entry_t *ra = (const rom_entry_t *)a;
    const rom_entry_t *rb = (const rom_entry_t *)b;
    return strcasecmp(ra->name, rb->name);
}

static int scan_roms(void)
{
    s_count = 0;

    if (!bsp_storage_sd_ready()) {
        if (bsp_storage_sd_mount() != ESP_OK) {
            s_sd_ready = false;
            return s_count;
        }
    }
    s_sd_ready = true;

    char dir_path[64];
    snprintf(dir_path, sizeof(dir_path), "%s/roms/nes", bsp_storage_sd_path());

    DIR *dir = opendir(dir_path);
    if (dir == NULL) {
        ESP_LOGW(TAG, "open %s failed", dir_path);
        return s_count;
    }

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL && s_count < ROM_MAX) {
        if (entry->d_name[0] == '.' || !has_nes_ext(entry->d_name)) {
            continue;
        }

        rom_entry_t *rom = &s_roms[s_count];
        strncpy(rom->name, entry->d_name, sizeof(rom->name) - 1);
        rom->name[sizeof(rom->name) - 1] = '\0';

        int prefix = snprintf(rom->path, sizeof(rom->path), "%s/", dir_path);
        if (prefix < 0 || (size_t)prefix >= sizeof(rom->path)) {
            continue;
        }
        strncpy(rom->path + prefix, entry->d_name,
                sizeof(rom->path) - (size_t)prefix - 1);
        rom->path[sizeof(rom->path) - 1] = '\0';
        ++s_count;
    }
    closedir(dir);

    qsort(s_roms, s_count, sizeof(s_roms[0]), compare_roms);
    ESP_LOGI(TAG, "found %d ROM(s) in %s", s_count, dir_path);
    return s_count;
}

static void draw_list(int selected, int top)
{
    game_ui_clear(color_bg());
    game_ui_text(10, 8, "NES ROMS", color_accent(), color_bg(), 2);

    char status[48];
    snprintf(status, sizeof(status), "SD:%s  ROM:%d",
             s_sd_ready ? "OK" : "NO", s_count);
    game_ui_text(10, 30, status, color_dim(), color_bg(), 1);

    if (s_count == 0) {
        game_ui_text_center(100, "NO ROM FOUND", color_fg(), color_bg(), 2);
        game_ui_text_center(130, "COPY .NES TO /roms/nes", color_dim(),
                            color_bg(), 1);
        game_ui_text_center(160, "PRESS B TO RESCAN", color_dim(), color_bg(),
                            1);
    } else {
        for (int i = 0; i < ROM_VISIBLE; ++i) {
            int index = top + i;
            if (index >= s_count) {
                break;
            }

            int y = 52 + i * 20;
            bool is_sel = (index == selected);
            uint16_t bg = is_sel ? color_sel() : color_bg();
            uint16_t fg = is_sel ? game_ui_rgb565(255, 255, 255) : color_fg();

            if (is_sel) {
                game_ui_fill_rect(6, y - 2, 228, 18, bg);
            }

            char line[48];
            snprintf(line, sizeof(line), "%2d %.28s", index + 1,
                     s_roms[index].name);
            game_ui_text(10, y, line, fg, bg, 1);
        }
    }

    game_ui_text(6, 256, "UP/DOWN  A:LOAD  B:RESCAN", color_dim(), color_bg(),
                 1);
    game_ui_text(6, 268, "START:EXIT TO FACTORY", color_dim(), color_bg(), 1);
}

rom_browser_result_t rom_browser_run(char *selected_path, size_t path_len)
{
    if (selected_path == NULL || path_len == 0) {
        return ROM_BROWSER_ERROR;
    }

    scan_roms();

    int selected = 0;
    int top = 0;
    bool dirty = true;

    while (true) {
        game_input_update();

        if (game_input_take_edge(BSP_KEY_START)) {
            return ROM_BROWSER_EXIT;
        }

        if (game_input_take_edge(BSP_KEY_B)) {
            scan_roms();
            selected = 0;
            top = 0;
            dirty = true;
        }

        if (s_count > 0) {
            if (game_input_take_edge(BSP_KEY_UP)) {
                selected = (selected + s_count - 1) % s_count;
                if (selected < top) {
                    top = selected;
                }
                dirty = true;
            }
            if (game_input_take_edge(BSP_KEY_DOWN)) {
                selected = (selected + 1) % s_count;
                if (selected >= top + ROM_VISIBLE) {
                    top = selected - ROM_VISIBLE + 1;
                }
                dirty = true;
            }
            if (game_input_take_edge(BSP_KEY_A)) {
                strncpy(selected_path, s_roms[selected].path, path_len - 1);
                selected_path[path_len - 1] = '\0';
                return ROM_BROWSER_SELECTED;
            }
        }

        if (dirty) {
            draw_list(selected, top);
            game_ui_present();
            dirty = false;
        }

        vTaskDelay(pdMS_TO_TICKS(20));
    }
}
