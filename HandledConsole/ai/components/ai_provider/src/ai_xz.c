#include "ai_provider_internal.h"
#include "ai_config.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"
#include "esp_log.h"

#define TAG "ai_xz"

static char s_send_buf[768];

static void send_json(cJSON *root)
{
    char *printed = cJSON_PrintUnformatted(root);
    cJSON_Delete(root);
    if (printed == NULL) {
        return;
    }
    strncpy(s_send_buf, printed, sizeof(s_send_buf) - 1);
    s_send_buf[sizeof(s_send_buf) - 1] = '\0';
    cJSON_free(printed);
    ai_ws_send_text(s_send_buf);
}

void ai_xz_on_connected(void)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return;
    }
    cJSON_AddStringToObject(root, "type", "hello");
    cJSON_AddNumberToObject(root, "version", 1);
    cJSON_AddStringToObject(root, "transport", "websocket");
    cJSON *audio = cJSON_AddObjectToObject(root, "audio_params");
    cJSON_AddStringToObject(audio, "format", "opus");
    cJSON_AddNumberToObject(audio, "sample_rate", AI_AUDIO_SAMPLE_RATE);
    cJSON_AddNumberToObject(audio, "channels", 1);
    cJSON_AddNumberToObject(audio, "frame_duration", AI_OPUS_FRAME_MS);
    send_json(root);
    ESP_LOGI(TAG, "hello sent");
}

static void handle_hello(const cJSON *root)
{
    const cJSON *audio = cJSON_GetObjectItemCaseSensitive(root, "audio_params");
    if (cJSON_IsObject(audio)) {
        const cJSON *rate = cJSON_GetObjectItemCaseSensitive(audio, "sample_rate");
        if (cJSON_IsNumber(rate) && rate->valueint > 0) {
            if (g_ai_prov.cbs && g_ai_prov.cbs->on_sample_rate) {
                g_ai_prov.cbs->on_sample_rate((uint32_t)rate->valueint, g_ai_prov.ctx);
            }
            if (g_ai_prov.cbs && g_ai_prov.cbs->on_state) {
                g_ai_prov.cbs->on_state(AI_PROV_READY, "会话已建立", g_ai_prov.ctx);
            }
            ESP_LOGI(TAG, "server rate=%d", rate->valueint);
        }
    }
}

void ai_xz_on_text(const char *data, size_t len)
{
    char text[2048];
    size_t n = len < sizeof(text) - 1 ? len : sizeof(text) - 1;
    memcpy(text, data, n);
    text[n] = '\0';

    cJSON *root = cJSON_Parse(text);
    if (root == NULL) {
        ESP_LOGW(TAG, "bad json: %s", text);
        return;
    }

    const cJSON *type = cJSON_GetObjectItemCaseSensitive(root, "type");
    if (!cJSON_IsString(type)) {
        cJSON_Delete(root);
        return;
    }

    if (strcmp(type->valuestring, "hello") == 0) {
        handle_hello(root);
    } else if (strcmp(type->valuestring, "stt") == 0) {
        const cJSON *t = cJSON_GetObjectItemCaseSensitive(root, "text");
        if (cJSON_IsString(t) && g_ai_prov.cbs && g_ai_prov.cbs->on_stt) {
            g_ai_prov.cbs->on_stt(t->valuestring, g_ai_prov.ctx);
        }
    } else if (strcmp(type->valuestring, "llm") == 0) {
        const cJSON *emotion = cJSON_GetObjectItemCaseSensitive(root, "emotion");
        const cJSON *t = cJSON_GetObjectItemCaseSensitive(root, "text");
        if (g_ai_prov.cbs && g_ai_prov.cbs->on_llm) {
            g_ai_prov.cbs->on_llm(cJSON_IsString(emotion) ? emotion->valuestring : "",
                                  cJSON_IsString(t) ? t->valuestring : "",
                                  g_ai_prov.ctx);
        }
    } else if (strcmp(type->valuestring, "tts") == 0) {
        const cJSON *state = cJSON_GetObjectItemCaseSensitive(root, "state");
        const cJSON *t = cJSON_GetObjectItemCaseSensitive(root, "text");
        if (cJSON_IsString(state)) {
            if (strcmp(state->valuestring, "start") == 0) {
                if (g_ai_prov.cbs && g_ai_prov.cbs->on_tts_start) {
                    g_ai_prov.cbs->on_tts_start(g_ai_prov.ctx);
                }
            } else if (strcmp(state->valuestring, "sentence_start") == 0) {
                if (cJSON_IsString(t) && g_ai_prov.cbs && g_ai_prov.cbs->on_tts_text) {
                    g_ai_prov.cbs->on_tts_text(t->valuestring, g_ai_prov.ctx);
                }
            } else if (strcmp(state->valuestring, "stop") == 0) {
                if (g_ai_prov.cbs && g_ai_prov.cbs->on_tts_stop) {
                    g_ai_prov.cbs->on_tts_stop(g_ai_prov.ctx);
                }
            }
        }
    } else if (strcmp(type->valuestring, "error") == 0) {
        const cJSON *msg = cJSON_GetObjectItemCaseSensitive(root, "message");
        ESP_LOGW(TAG, "server error: %s",
                 cJSON_IsString(msg) ? msg->valuestring : "?");
    } else if (strcmp(type->valuestring, "abort") == 0) {
        if (g_ai_prov.cbs && g_ai_prov.cbs->on_tts_stop) {
            g_ai_prov.cbs->on_tts_stop(g_ai_prov.ctx);
        }
    }

    cJSON_Delete(root);
}

void ai_xz_on_binary(const uint8_t *data, size_t len)
{
    if (g_ai_prov.cbs && g_ai_prov.cbs->on_audio) {
        g_ai_prov.cbs->on_audio(data, len, g_ai_prov.ctx);
    }
}

esp_err_t ai_xz_send_listen(bool start)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return ESP_ERR_NO_MEM;
    }
    cJSON_AddStringToObject(root, "type", "listen");
    cJSON_AddStringToObject(root, "state", start ? "start" : "stop");
    if (start) {
        cJSON_AddStringToObject(root, "mode", "manual");
    }
    send_json(root);
    return ESP_OK;
}

esp_err_t ai_xz_send_abort(void)
{
    cJSON *root = cJSON_CreateObject();
    if (root == NULL) {
        return ESP_ERR_NO_MEM;
    }
    cJSON_AddStringToObject(root, "type", "abort");
    send_json(root);
    return ESP_OK;
}
