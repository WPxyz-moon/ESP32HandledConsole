#include "ai_provider_internal.h"
#include "ai_config.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define TAG "ai_provider"

ai_prov_ctx_t g_ai_prov;

static volatile bool s_stop;
static volatile bool s_started;
static TaskHandle_t s_task;
static ai_prov_state_t s_state = AI_PROV_OFFLINE;

static void set_state(ai_prov_state_t st, const char *detail)
{
    s_state = st;
    ai_prov_state_cb(st, detail);
}

static void format_mac(char *out, size_t cap)
{
    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_STA);
    snprintf(out, cap, "%02x:%02x:%02x:%02x:%02x:%02x",
             mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
}

static void prov_task(void *arg)
{
    (void)arg;
    uint32_t backoff = 1000;

    while (!s_stop) {
        char ws_url[256] = {0};
        char token[256] = {0};
        char activation[64] = {0};
        esp_err_t err = ESP_OK;

        if (g_ai_prov.ota_url[0] != '\0') {
            set_state(AI_PROV_OTA, "请求激活");
            err = ai_ota_fetch(ws_url, sizeof(ws_url),
                               token, sizeof(token),
                               activation, sizeof(activation));
            if (s_stop) {
                break;
            }
            if (err == ESP_OK && activation[0] != '\0' && ws_url[0] == '\0') {
                set_state(AI_PROV_ACTIVATING, activation);
                if (g_ai_prov.cbs && g_ai_prov.cbs->on_activation) {
                    g_ai_prov.cbs->on_activation(activation, "请在 XiaoZhi 控制台激活", g_ai_prov.ctx);
                }
                /* Official v2.6.0: poll the dedicated activation endpoint
                 * after showing the code. Servers with only the simplified
                 * flow answer 404, and we fall back to re-querying OTA on
                 * the next iteration until a websocket config is returned. */
                for (int i = 0; i < 20 && !s_stop; i++) {
                    vTaskDelay(pdMS_TO_TICKS(3000));
                    if (s_stop) {
                        break;
                    }
                    int status = ai_ota_activate();
                    if (status == 200) {
                        break;  /* bound: re-query OTA to fetch websocket config */
                    }
                    if (status == 404 || status < 0) {
                        break;  /* endpoint unsupported/unreachable: use re-OTA */
                    }
                    /* 202 pending (or other): keep polling */
                }
                continue;
            }
            if (err != ESP_OK || ws_url[0] == '\0') {
                ESP_LOGW(TAG, "OTA failed: %s", esp_err_to_name(err));
                set_state(AI_PROV_ERROR, "OTA 失败");
                vTaskDelay(pdMS_TO_TICKS(backoff));
                backoff = backoff < 30000 ? backoff * 2 : 30000;
                continue;
            }
        } else {
            strncpy(ws_url, g_ai_prov.ws_url, sizeof(ws_url) - 1);
            strncpy(token, g_ai_prov.token, sizeof(token) - 1);
            if (ws_url[0] == '\0') {
                set_state(AI_PROV_ERROR, "未配置服务地址");
                vTaskDelay(pdMS_TO_TICKS(5000));
                continue;
            }
        }

        backoff = 1000;
        set_state(AI_PROV_WS_CONNECTING, "连接服务");
        err = ai_ws_start(ws_url, token, g_ai_prov.tls_skip);
        if (err == ESP_OK) {
            uint32_t waited = 0;
            while (!s_stop && !ai_ws_connected() &&
                   waited < AI_WS_CONNECT_TIMEOUT_MS) {
                vTaskDelay(pdMS_TO_TICKS(100));
                waited += 100;
            }
            if (ai_ws_connected()) {
                set_state(AI_PROV_READY, "就绪");
                while (!s_stop && ai_ws_connected()) {
                    vTaskDelay(pdMS_TO_TICKS(200));
                }
            } else {
                ESP_LOGW(TAG, "WebSocket connect timeout");
            }
            ai_ws_stop();
        } else {
            ESP_LOGW(TAG, "ws start failed: %s", esp_err_to_name(err));
        }

        if (!s_stop) {
            set_state(AI_PROV_WS_CONNECTING, "重连中");
            vTaskDelay(pdMS_TO_TICKS(backoff));
            backoff = backoff < 30000 ? backoff * 2 : 30000;
        }
    }

    ai_ws_stop();
    s_started = false;
    s_task = NULL;
    set_state(AI_PROV_OFFLINE, NULL);
    vTaskDelete(NULL);
}

esp_err_t ai_provider_init(const ai_provider_cbs_t *cbs,
                           const ai_provider_cfg_t *cfg, void *ctx)
{
    memset(&g_ai_prov, 0, sizeof(g_ai_prov));

    if (cfg != NULL) {
        g_ai_prov.tls_skip = cfg->tls_skip;
        if (cfg->mac != NULL) {
            strncpy(g_ai_prov.mac, cfg->mac, sizeof(g_ai_prov.mac) - 1);
        }
        if (cfg->client_id != NULL) {
            strncpy(g_ai_prov.client_id, cfg->client_id,
                    sizeof(g_ai_prov.client_id) - 1);
        }
    }
    if (g_ai_prov.mac[0] == '\0') {
        format_mac(g_ai_prov.mac, sizeof(g_ai_prov.mac));
    }
    if (g_ai_prov.client_id[0] == '\0') {
        snprintf(g_ai_prov.client_id, sizeof(g_ai_prov.client_id),
                 "%08x-0000-4000-8000-%012llx",
                 (unsigned)esp_random(),
                 (unsigned long long)(((uint64_t)esp_random() << 32) | esp_random()));
    }

    strncpy(g_ai_prov.ota_url, AI_XIAOZHI_OTA_URL, sizeof(g_ai_prov.ota_url) - 1);
    strncpy(g_ai_prov.ws_url, AI_XIAOZHI_WS_URL, sizeof(g_ai_prov.ws_url) - 1);
    strncpy(g_ai_prov.token, AI_XIAOZHI_TOKEN, sizeof(g_ai_prov.token) - 1);
    strncpy(g_ai_prov.board, AI_DEVICE_BOARD, sizeof(g_ai_prov.board) - 1);
    strncpy(g_ai_prov.app_version, AI_APP_VERSION, sizeof(g_ai_prov.app_version) - 1);
    g_ai_prov.cbs = cbs;
    g_ai_prov.ctx = ctx;

    ESP_LOGI(TAG, "mac=%s tls_skip=%d ota=%s",
             g_ai_prov.mac, g_ai_prov.tls_skip,
             g_ai_prov.ota_url[0] ? "set" : "empty");
    return ESP_OK;
}

esp_err_t ai_provider_start(void)
{
    if (s_started) {
        return ESP_OK;
    }
    s_stop = false;
    s_started = true;
    if (xTaskCreate(prov_task, "ai_prov", 12288, NULL, 4, &s_task) != pdPASS) {
        s_started = false;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

esp_err_t ai_provider_stop(void)
{
    if (!s_started) {
        return ESP_OK;
    }
    s_stop = true;
    for (int i = 0; i < 50 && s_task != NULL; i++) {
        vTaskDelay(pdMS_TO_TICKS(100));
    }
    ai_ws_stop();
    s_state = AI_PROV_OFFLINE;
    return ESP_OK;
}

ai_prov_state_t ai_provider_state(void)
{
    return s_state;
}

bool ai_provider_ready(void)
{
    return s_state == AI_PROV_READY && ai_ws_connected();
}

esp_err_t ai_provider_listen_start(void)
{
    if (!ai_provider_ready()) {
        return ESP_ERR_INVALID_STATE;
    }
    return ai_xz_send_listen(true);
}

esp_err_t ai_provider_listen_stop(void)
{
    if (!ai_ws_connected()) {
        return ESP_ERR_INVALID_STATE;
    }
    return ai_xz_send_listen(false);
}

esp_err_t ai_provider_abort(void)
{
    if (!ai_ws_connected()) {
        return ESP_ERR_INVALID_STATE;
    }
    return ai_xz_send_abort();
}

esp_err_t ai_provider_send_audio(const void *data, size_t len)
{
    if (!ai_ws_connected()) {
        return ESP_ERR_INVALID_STATE;
    }
    return ai_ws_send_bin(data, len);
}

void ai_prov_on_ws_connected(void)
{
    ai_xz_on_connected();
}

void ai_prov_on_ws_disconnected(void)
{
    if (s_state == AI_PROV_READY) {
        s_state = AI_PROV_WS_CONNECTING;
    }
}
