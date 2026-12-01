#include "bsp_audio.h"
#include "bsp_board.h"
#include "bsp_display.h"
#include "bsp_input.h"
#include "bsp_power.h"
#include "bsp_storage.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "fw_role.h"
#include "game_app.h"
#include "settings.h"

static const char *TAG = "game";

void app_main(void)
{
    /* First line: the backlight is pulled up until we drive it low. */
    ESP_ERROR_CHECK(bsp_board_early_init());

    if (!fw_role_check()) {
        ESP_LOGW(TAG, "compiled/running role mismatch, continuing");
    }

    ESP_LOGI(TAG, "==== %s game firmware ====", bsp_board_name());

    ESP_ERROR_CHECK(bsp_storage_nvs_init());
    ESP_ERROR_CHECK(settings_init());

    ESP_ERROR_CHECK(bsp_display_init());
    ESP_ERROR_CHECK(bsp_input_init(NULL, NULL));
    ESP_ERROR_CHECK(bsp_audio_init());
    ESP_ERROR_CHECK(bsp_audio_set_spk_sample_rate(44100));
    ESP_ERROR_CHECK(bsp_storage_init());
    ESP_ERROR_CHECK(bsp_power_init());

    ESP_LOGI(TAG, "BSP ready, entering game app");
    game_app_run();

    ESP_LOGE(TAG, "game app returned unexpectedly");
    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
