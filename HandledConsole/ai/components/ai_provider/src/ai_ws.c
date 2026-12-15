#include "ai_provider_internal.h"

#include <stdio.h>
#include <string.h>

#include "esp_crt_bundle.h"
#include "esp_log.h"
#include "esp_websocket_client.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"

#define TAG "ai_ws"
#define WS_CONNECTED_BIT BIT0

static esp_websocket_client_handle_t s_client;
static EventGroupHandle_t s_events;
static char s_headers[512];
static uint8_t s_rx[8192];
static size_t s_rx_len;
static uint8_t s_rx_op;

static void ws_event_handler(void *arg, esp_event_base_t base,
                             int32_t event_id, void *event_data)
{
    esp_websocket_event_data_t *data = (esp_websocket_event_data_t *)event_data;
    (void)arg;
    (void)base;

    switch (event_id) {
    case WEBSOCKET_EVENT_CONNECTED:
        ESP_LOGI(TAG, "connected");
        xEventGroupSetBits(s_events, WS_CONNECTED_BIT);
        ai_prov_on_ws_connected();
        break;

    case WEBSOCKET_EVENT_DISCONNECTED:
    case WEBSOCKET_EVENT_CLOSED:
    case WEBSOCKET_EVENT_ERROR:
        ESP_LOGW(TAG, "disconnected/error event=%d", (int)event_id);
        xEventGroupClearBits(s_events, WS_CONNECTED_BIT);
        ai_prov_on_ws_disconnected();
        break;

    case WEBSOCKET_EVENT_DATA:
        if (data == NULL || data->data_ptr == NULL || data->data_len <= 0) {
            break;
        }
        if (data->payload_offset == 0) {
            s_rx_op = data->op_code;
            s_rx_len = 0;
        }
        if (s_rx_len + (size_t)data->data_len <= sizeof(s_rx)) {
            memcpy(s_rx + s_rx_len, data->data_ptr, (size_t)data->data_len);
            s_rx_len += (size_t)data->data_len;
        }
        if (data->payload_offset + data->data_len < data->payload_len) {
            break;  /* wait for the rest of the fragmented message */
        }
        if (s_rx_op == 0x01) {
            s_rx[s_rx_len < sizeof(s_rx) ? s_rx_len : sizeof(s_rx) - 1] = '\0';
            ai_xz_on_text((const char *)s_rx, s_rx_len);
        } else if (s_rx_op == 0x02) {
            ai_xz_on_binary(s_rx, s_rx_len);
        }
        s_rx_len = 0;
        break;

    default:
        break;
    }
}

esp_err_t ai_ws_start(const char *url, const char *token, bool tls_skip)
{
    if (url == NULL || url[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }

    ai_ws_stop();

    if (s_events == NULL) {
        s_events = xEventGroupCreate();
        if (s_events == NULL) {
            return ESP_ERR_NO_MEM;
        }
    }
    xEventGroupClearBits(s_events, WS_CONNECTED_BIT);

    /* Per XiaoZhi protocol: only add the "Bearer " prefix for a non-empty
     * token that has no scheme yet (i.e. contains no space). An empty token
     * means no Authorization header at all. */
    if (token != NULL && token[0] != '\0' && strchr(token, ' ') == NULL) {
        snprintf(s_headers, sizeof(s_headers),
                 "Authorization: Bearer %s\r\n"
                 "Device-Id: %s\r\n"
                 "Client-Id: %s\r\n"
                 "Protocol-Version: 1\r\n",
                 token, g_ai_prov.mac, g_ai_prov.client_id);
    } else if (token != NULL && token[0] != '\0') {
        snprintf(s_headers, sizeof(s_headers),
                 "Authorization: %s\r\n"
                 "Device-Id: %s\r\n"
                 "Client-Id: %s\r\n"
                 "Protocol-Version: 1\r\n",
                 token, g_ai_prov.mac, g_ai_prov.client_id);
    } else {
        snprintf(s_headers, sizeof(s_headers),
                 "Device-Id: %s\r\n"
                 "Client-Id: %s\r\n"
                 "Protocol-Version: 1\r\n",
                 g_ai_prov.mac, g_ai_prov.client_id);
    }

    esp_websocket_client_config_t cfg = {
        .uri = url,
        .headers = s_headers,
        .buffer_size = 4096,
        .task_stack = 6144,
        .task_prio = 5,
        .network_timeout_ms = 10000,
        .reconnect_timeout_ms = 0,
        .disable_auto_reconnect = true,
        .skip_cert_common_name_check = tls_skip,
        .crt_bundle_attach = tls_skip ? NULL : esp_crt_bundle_attach,
    };

    s_client = esp_websocket_client_init(&cfg);
    if (s_client == NULL) {
        ESP_LOGE(TAG, "client init failed");
        return ESP_ERR_NO_MEM;
    }

    esp_websocket_register_events(s_client, WEBSOCKET_EVENT_ANY,
                                  ws_event_handler, NULL);
    esp_err_t err = esp_websocket_client_start(s_client);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "start failed: %s", esp_err_to_name(err));
        esp_websocket_client_destroy(s_client);
        s_client = NULL;
        return err;
    }
    ESP_LOGI(TAG, "connecting %s", url);
    return ESP_OK;
}

esp_err_t ai_ws_stop(void)
{
    if (s_client != NULL) {
        esp_websocket_client_stop(s_client);
        esp_websocket_client_destroy(s_client);
        s_client = NULL;
    }
    if (s_events != NULL) {
        xEventGroupClearBits(s_events, WS_CONNECTED_BIT);
    }
    return ESP_OK;
}

bool ai_ws_connected(void)
{
    if (s_client == NULL || s_events == NULL) {
        return false;
    }
    return (xEventGroupGetBits(s_events) & WS_CONNECTED_BIT) != 0 &&
           esp_websocket_client_is_connected(s_client);
}

bool ai_ws_wait_connected(uint32_t timeout_ms)
{
    if (s_events == NULL) {
        return false;
    }
    EventBits_t bits = xEventGroupWaitBits(s_events, WS_CONNECTED_BIT,
                                           pdFALSE, pdTRUE,
                                           pdMS_TO_TICKS(timeout_ms));
    return (bits & WS_CONNECTED_BIT) != 0;
}

esp_err_t ai_ws_send_text(const char *text)
{
    if (!ai_ws_connected()) {
        return ESP_ERR_INVALID_STATE;
    }
    int ret = esp_websocket_client_send_text(s_client, text, (int)strlen(text),
                                             pdMS_TO_TICKS(2000));
    return ret >= 0 ? ESP_OK : ESP_FAIL;
}

esp_err_t ai_ws_send_bin(const void *data, size_t len)
{
    if (!ai_ws_connected() || data == NULL || len == 0) {
        return ESP_ERR_INVALID_STATE;
    }
    int ret = esp_websocket_client_send_bin(s_client, data, (int)len,
                                            pdMS_TO_TICKS(2000));
    return ret >= 0 ? ESP_OK : ESP_FAIL;
}
