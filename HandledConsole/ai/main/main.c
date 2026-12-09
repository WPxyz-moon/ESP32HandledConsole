#include "ai_app.h"
#include "bsp_audio.h"
#include "bsp_board.h"
#include "bsp_display.h"
#include "bsp_imu.h"
#include "bsp_input.h"
#include "bsp_power.h"
#include "bsp_storage.h"
#include "event_bus.h"
#include "fw_role.h"
#include "settings.h"
#include "ui_core.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "ai_main"

void app_main(void)
{
    /* Must be first: the backlight is pulled up by hardware until we drive it low. */
    ESP_ERROR_CHECK(bsp_board_early_init());

    ESP_LOGI(TAG, "==== %s boot ====", bsp_board_name());
    ESP_LOGI(TAG, "role compiled=%s running=%s",
             fw_role_name(fw_role_compiled()),
             fw_role_name(fw_role_running()));
    ESP_LOGI(TAG, "reset reason: %d", (int)esp_reset_reason());
    ESP_LOGI(TAG, "PSRAM total: %u bytes",
             (unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM));

    if (!fw_role_check()) {
        ESP_LOGE(TAG, "continuing with compiled role");
    }

    /* NVS + shared settings are required by svc_net and ai_settings. */
    ESP_ERROR_CHECK(bsp_storage_nvs_init());
    ESP_ERROR_CHECK(settings_init());

    ESP_ERROR_CHECK(bsp_display_init());
    ESP_ERROR_CHECK(bsp_input_init(NULL, NULL));

    esp_err_t err = bsp_imu_init(100);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "IMU init failed: %s", esp_err_to_name(err));
    }

    ESP_ERROR_CHECK(bsp_audio_init());

    err = bsp_storage_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "storage init: %s", esp_err_to_name(err));
    }

    err = bsp_power_init();
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "power init: %s", esp_err_to_name(err));
    }

    ESP_ERROR_CHECK(ui_init());
    ESP_ERROR_CHECK(event_bus_init());

    ai_app_run();

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
