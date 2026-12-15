#include "ai_provider_internal.h"
#include "ai_config.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"

#define TAG "ai_http"

typedef struct {
    char *buf;
    size_t cap;
    size_t len;
} resp_buf_t;

static esp_err_t http_event_handler(esp_http_client_event_t *evt)
{
    resp_buf_t *resp = (resp_buf_t *)evt->user_data;

    if (evt->event_id == HTTP_EVENT_ON_DATA && resp != NULL &&
        evt->data != NULL && evt->data_len > 0) {
        size_t room = resp->cap - resp->len - 1;
        size_t n = (size_t)evt->data_len < room ? (size_t)evt->data_len : room;
        memcpy(resp->buf + resp->len, evt->data, n);
        resp->len += n;
        resp->buf[resp->len] = '\0';
    }
    return ESP_OK;
}

static void copy_json_string(const cJSON *obj, const char *key,
                             char *out, size_t cap)
{
    const cJSON *item = cJSON_GetObjectItemCaseSensitive(obj, key);
    if (cJSON_IsString(item) && item->valuestring != NULL) {
        strncpy(out, item->valuestring, cap - 1);
        out[cap - 1] = '\0';
    }
}

esp_err_t ai_ota_fetch(char *ws_url, size_t ws_url_cap,
                       char *token, size_t token_cap,
                       char *activation, size_t activation_cap)
{
    char body_json[512];
    char resp_buf[4096] = {0};
    resp_buf_t resp = { .buf = resp_buf, .cap = sizeof(resp_buf), .len = 0 };

    if (g_ai_prov.ota_url[0] == '\0') {
        return ESP_ERR_INVALID_STATE;
    }

    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return ESP_ERR_NO_MEM;
    }
    cJSON *app = cJSON_AddObjectToObject(root, "application");
    cJSON_AddStringToObject(app, "version", g_ai_prov.app_version);
    cJSON *board = cJSON_AddObjectToObject(root, "board");
    cJSON_AddStringToObject(board, "type", g_ai_prov.board);
    cJSON_AddStringToObject(board, "name", AI_DEVICE_NAME);
    cJSON_AddStringToObject(root, "mac_address", g_ai_prov.mac);
    cJSON_AddStringToObject(root, "chip", "esp32s3");

    char *printed = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (printed == NULL) {
        return ESP_ERR_NO_MEM;
    }
    strncpy(body_json, printed, sizeof(body_json) - 1);
    body_json[sizeof(body_json) - 1] = '\0';
    cJSON_free(printed);

    esp_http_client_config_t cfg = {
        .url = g_ai_prov.ota_url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = AI_OTA_TIMEOUT_MS,
        .event_handler = http_event_handler,
        .user_data = &resp,
        .skip_cert_common_name_check = g_ai_prov.tls_skip,
        .crt_bundle_attach = g_ai_prov.tls_skip ? NULL : esp_crt_bundle_attach,
        .buffer_size = 2048,
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (client == NULL) {
        return ESP_ERR_NO_MEM;
    }

    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "Device-Id", g_ai_prov.mac);
    esp_http_client_set_header(client, "Client-Id", g_ai_prov.client_id);
    esp_http_client_set_header(client, "User-Agent", AI_DEVICE_NAME "/" AI_APP_VERSION);
    esp_http_client_set_header(client, "Activation-Version", "1");
    esp_http_client_set_post_field(client, body_json, (int)strlen(body_json));

    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "OTA request failed: %s", esp_err_to_name(err));
        return err;
    }
    if (status != 200) {
        ESP_LOGW(TAG, "OTA HTTP status %d", status);
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "OTA response: %s", resp_buf);

    cJSON *resp_root = cJSON_Parse(resp_buf);
    if (resp_root == NULL) {
        ESP_LOGW(TAG, "OTA JSON parse failed");
        return ESP_ERR_INVALID_RESPONSE;
    }

    const cJSON *ws = cJSON_GetObjectItemCaseSensitive(resp_root, "websocket");
    if (cJSON_IsObject(ws)) {
        copy_json_string(ws, "url", ws_url, ws_url_cap);
        copy_json_string(ws, "token", token, token_cap);
    }

    const cJSON *act = cJSON_GetObjectItemCaseSensitive(resp_root, "activation");
    if (cJSON_IsObject(act)) {
        copy_json_string(act, "code", activation, activation_cap);
    }

    cJSON_Delete(resp_root);

    if (ws_url[0] == '\0' && activation[0] == '\0') {
        return ESP_ERR_NOT_FOUND;
    }
    return ESP_OK;
}

/*
 * Official XiaoZhi v2.6.0 activation polling endpoint.
 *
 *   POST {ota_url}activate     Activation-Version: 1     body {}
 *
 *   200 = device bound -> caller must re-query OTA for the websocket config
 *   202 = still waiting for the user to enter the code in the console
 *
 * Servers that only implement the simplified flow (e.g. self-hosted
 * xiaozhi-esp32-server) answer 404; the caller then falls back to simply
 * re-querying the OTA endpoint until a websocket config comes back.
 *
 * Returns the HTTP status, or -1 on transport error / missing config.
 */
int ai_ota_activate(void)
{
    char url[256];
    size_t n;

    if (g_ai_prov.ota_url[0] == '\0') {
        return -1;
    }

    n = strlen(g_ai_prov.ota_url);
    if (g_ai_prov.ota_url[n - 1] == '/') {
        snprintf(url, sizeof(url), "%sactivate", g_ai_prov.ota_url);
    } else {
        snprintf(url, sizeof(url), "%s/activate", g_ai_prov.ota_url);
    }

    esp_http_client_config_t cfg = {
        .url = url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = AI_OTA_TIMEOUT_MS,
        .skip_cert_common_name_check = g_ai_prov.tls_skip,
        .crt_bundle_attach = g_ai_prov.tls_skip ? NULL : esp_crt_bundle_attach,
        .buffer_size = 1024,
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (client == NULL) {
        return -1;
    }

    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "Device-Id", g_ai_prov.mac);
    esp_http_client_set_header(client, "Client-Id", g_ai_prov.client_id);
    esp_http_client_set_header(client, "Activation-Version", "1");
    esp_http_client_set_post_field(client, "{}", 2);

    esp_err_t err = esp_http_client_perform(client);
    int status = esp_http_client_get_status_code(client);
    esp_http_client_cleanup(client);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "activate request failed: %s", esp_err_to_name(err));
        return -1;
    }
    ESP_LOGI(TAG, "activate HTTP status %d", status);
    return status;
}
