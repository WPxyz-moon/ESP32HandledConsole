#include "game_save.h"

#include "bsp_storage.h"
#include "esp_log.h"

#include <ctype.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>

#define GAME_SAVE_DIR      "/sdcard/saves/nes"
#define GAME_SAVE_NAME_MAX 96

static const char *TAG = "game_save";

esp_err_t game_save_init(void)
{
    if (!bsp_storage_sd_ready()) {
        return ESP_ERR_INVALID_STATE;
    }

    if (mkdir("/sdcard/saves", 0777) != 0 && errno != EEXIST) {
        ESP_LOGW(TAG, "mkdir /sdcard/saves failed: %d", errno);
    }
    if (mkdir(GAME_SAVE_DIR, 0777) != 0 && errno != EEXIST) {
        ESP_LOGW(TAG, "mkdir %s failed: %d", GAME_SAVE_DIR, errno);
        return ESP_FAIL;
    }

    return ESP_OK;
}

static void make_base_name(const char *rom_path, char *out, size_t out_len)
{
    const char *base = rom_path;
    for (const char *p = rom_path; *p != '\0'; ++p) {
        if (*p == '/' || *p == '\\') {
            base = p + 1;
        }
    }

    size_t len = strlen(base);
    if (len > 4 && strcasecmp(base + len - 4, ".nes") == 0) {
        len -= 4;
    }
    if (len >= out_len) {
        len = out_len - 1;
    }

    for (size_t i = 0; i < len; ++i) {
        unsigned char c = (unsigned char)base[i];
        if (isalnum(c) || c == '-' || c == '_' || c == '.') {
            out[i] = (char)c;
        } else {
            out[i] = '_';
        }
    }
    out[len] = '\0';
}

static esp_err_t make_path(const char *rom_path, const char *ext, char *out,
                           size_t out_len)
{
    if (!bsp_storage_sd_ready()) {
        return ESP_ERR_INVALID_STATE;
    }

    char base[GAME_SAVE_NAME_MAX];
    make_base_name(rom_path, base, sizeof(base));
    int n = snprintf(out, out_len, GAME_SAVE_DIR "/%s.%s", base, ext);
    if (n < 0 || (size_t)n >= out_len) {
        return ESP_ERR_INVALID_SIZE;
    }
    return ESP_OK;
}

esp_err_t game_save_sram_path(const char *rom_path, char *out, size_t out_len)
{
    return make_path(rom_path, "sav", out, out_len);
}

esp_err_t game_save_state_path(const char *rom_path, char *out, size_t out_len)
{
    return make_path(rom_path, "state", out, out_len);
}

esp_err_t game_save_write_atomic(const char *path, const void *data, size_t len)
{
    if (!bsp_storage_sd_ready() || path == NULL || data == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    char tmp[256];
    int n = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (n < 0 || (size_t)n >= sizeof(tmp)) {
        return ESP_ERR_INVALID_SIZE;
    }

    FILE *f = fopen(tmp, "wb");
    if (f == NULL) {
        ESP_LOGW(TAG, "open %s failed", tmp);
        return ESP_FAIL;
    }

    size_t written = fwrite(data, 1, len, f);
    if (written != len || fflush(f) != 0 || fsync(fileno(f)) != 0) {
        ESP_LOGW(TAG, "write %s failed", tmp);
        fclose(f);
        remove(tmp);
        return ESP_FAIL;
    }
    fclose(f);

    if (rename(tmp, path) != 0) {
        ESP_LOGW(TAG, "rename %s -> %s failed", tmp, path);
        remove(tmp);
        return ESP_FAIL;
    }

    return ESP_OK;
}

esp_err_t game_save_read(const char *path, void *data, size_t max_len,
                         size_t *out_len)
{
    if (!bsp_storage_sd_ready() || path == NULL || data == NULL ||
        out_len == NULL) {
        return ESP_ERR_INVALID_STATE;
    }

    FILE *f = fopen(path, "rb");
    if (f == NULL) {
        return ESP_ERR_NOT_FOUND;
    }

    size_t got = fread(data, 1, max_len, f);
    bool error = ferror(f) != 0;
    fclose(f);

    if (error) {
        return ESP_FAIL;
    }

    *out_len = got;
    return ESP_OK;
}
