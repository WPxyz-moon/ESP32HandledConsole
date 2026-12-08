#include "ai_ui.h"
#include "app_ops.h"
#include "bsp_board.h"
#include "bsp_display.h"
#include "bsp_input.h"
#include "bsp_storage.h"
#include "event_bus.h"
#include "fw_role.h"
#include "net_service.h"
#include "ota_manager.h"
#include "settings.h"
#include "system.h"
#include "ui_core.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG          "ai"
#define NEXT_TARGET  FW_ROLE_FACTORY
#define AUTO_SWITCH  0

static esp_err_t skeleton_init(app_t *app)
{
    (void)app;
    ESP_LOGI(TAG, "app init");
    return ESP_OK;
}

static esp_err_t skeleton_enter(app_t *app, const void *arg)
{
    (void)app;
    (void)arg;
    ESP_LOGI(TAG, "app enter");
    return ESP_OK;
}

static void skeleton_event(app_t *app, const app_event_t *ev)
{
    (void)app;
    ESP_LOGI(TAG, "app event type=%d", ev->type);
}

static esp_err_t skeleton_exit(app_t *app)
{
    (void)app;
    ESP_LOGI(TAG, "app exit");
    return ESP_OK;
}

static const app_ops_t skeleton_app = {
    .name = "skeleton",
    .init = skeleton_init,
    .enter = skeleton_enter,
    .event = skeleton_event,
    .exit = skeleton_exit,
};

static void on_boot_event(const app_event_t *ev, void *ctx)
{
    (void)ctx;
    ESP_LOGI(TAG, "event bus ok, type=%d, ts=%u",
             ev->type, (unsigned)ev->timestamp_ms);
}

static ai_wifi_state_t wifi_state_from_net(net_state_t st)
{
    switch (st) {
    case NET_STATE_CONNECTED:
    case NET_STATE_ONLINE:
        return AI_WIFI_ONLINE;
    case NET_STATE_CONNECTING:
    case NET_STATE_PROVISIONING:
        return AI_WIFI_CONNECTING;
    default:
        return AI_WIFI_OFFLINE;
    }
}

static void on_net_event(const app_event_t *ev, void *ctx)
{
    (void)ctx;
    ESP_LOGI(TAG, "net state=%u code=%d",
             (unsigned)ev->u.net.state, ev->u.net.code);
    ai_ui_set_wifi(wifi_state_from_net((net_state_t)ev->u.net.state));
}

void app_main(void)
{
    /* Must be first: the backlight is pulled up by hardware until we drive it low. */
    ESP_ERROR_CHECK(bsp_board_early_init());

    /* Shared settings namespace; svc_net reads net.ssid / net.pass from it. */
    ESP_ERROR_CHECK(bsp_storage_nvs_init());
    ESP_ERROR_CHECK(settings_init());

    ESP_LOGI(TAG, "==== %s boot ====", bsp_board_name());
    ESP_LOGI(TAG, "role compiled=%s running=%s",
             fw_role_name(fw_role_compiled()),
             fw_role_name(fw_role_running()));
    ESP_LOGI(TAG, "running partition: %s", ota_manager_running_label());
    ESP_LOGI(TAG, "reset reason: %d", (int)esp_reset_reason());
    ESP_LOGI(TAG, "PSRAM total: %u bytes",
             (unsigned)heap_caps_get_total_size(MALLOC_CAP_SPIRAM));

    if (!fw_role_check()) {
        ESP_LOGE(TAG, "continuing with compiled role");
    }

    ESP_ERROR_CHECK(event_bus_init());
    ESP_ERROR_CHECK(event_bus_subscribe(EVT_SYS_BOOT, on_boot_event, NULL));
    ESP_ERROR_CHECK(event_bus_subscribe(EVT_NET, on_net_event, NULL));

    /* ---- UI bring-up (display + input + LVGL) before network, docs/09 §4 ---- */
    ESP_ERROR_CHECK(bsp_display_init());
    ESP_ERROR_CHECK(bsp_input_init(NULL, NULL));
    ESP_ERROR_CHECK(ui_init());
    ESP_ERROR_CHECK(ai_ui_init());

    uint8_t brightness = 70;
    settings_get_u8("ui.brightness", &brightness);   /* best effort */
    ESP_ERROR_CHECK(bsp_display_set_backlight(brightness));

    /* The AI firmware only calls the shared network interface. */
    esp_err_t net_err = net_service_init();
    if (net_err == ESP_OK) {
        net_err = net_service_start();
        if (net_err == ESP_ERR_NOT_FOUND) {
            ESP_LOGW(TAG, "no Wi-Fi credentials, offline mode");
        } else if (net_err != ESP_OK) {
            ESP_LOGW(TAG, "net start failed: %s", esp_err_to_name(net_err));
        }
    } else {
        ESP_LOGW(TAG, "net init failed: %s", esp_err_to_name(net_err));
    }

    /* Reflect initial network state on the single screen. */
    ai_ui_set_wifi(wifi_state_from_net(net_service_state()));
    if (net_service_state() == NET_STATE_IDLE) {
        ai_ui_set_pet_text("Offline: provision Wi-Fi in main menu");
    } else {
        ai_ui_set_pet_text("Connecting...");
    }

    app_event_t event = { .type = EVT_SYS_BOOT };
    esp_err_t err = event_bus_post(&event, pdMS_TO_TICKS(100));
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "event post failed: %s", esp_err_to_name(err));
    }

    ESP_ERROR_CHECK(app_manager_start(&skeleton_app));

#if AUTO_SWITCH
    vTaskDelay(pdMS_TO_TICKS(3000));
    ESP_LOGI(TAG, "switching to %s", fw_role_name(NEXT_TARGET));
    err = system_prepare_switch();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "prepare switch failed: %s", esp_err_to_name(err));
    } else {
        err = ota_manager_switch(NEXT_TARGET);
        ESP_LOGE(TAG, "switch failed: %s", esp_err_to_name(err));
    }
#else
    ESP_LOGI(TAG, "AUTO_SWITCH disabled, staying in this firmware");
#endif

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
