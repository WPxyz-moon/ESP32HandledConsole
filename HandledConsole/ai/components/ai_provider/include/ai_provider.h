#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    AI_PROV_OFFLINE = 0,
    AI_PROV_OTA,
    AI_PROV_ACTIVATING,
    AI_PROV_WS_CONNECTING,
    AI_PROV_READY,
    AI_PROV_ERROR,
} ai_prov_state_t;

typedef struct {
    bool tls_skip;
    const char *mac;        /* "aa:bb:cc:dd:ee:ff" */
    const char *client_id;  /* UUID string */
} ai_provider_cfg_t;

typedef struct {
    void (*on_state)(ai_prov_state_t state, const char *detail, void *ctx);
    void (*on_activation)(const char *code, const char *message, void *ctx);
    void (*on_stt)(const char *text, void *ctx);
    void (*on_llm)(const char *emotion, const char *text, void *ctx);
    void (*on_tts_text)(const char *text, void *ctx);
    void (*on_tts_start)(void *ctx);
    void (*on_tts_stop)(void *ctx);
    void (*on_audio)(const uint8_t *data, size_t len, void *ctx);
    void (*on_sample_rate)(uint32_t sample_rate, void *ctx);
} ai_provider_cbs_t;

esp_err_t ai_provider_init(const ai_provider_cbs_t *cbs,
                           const ai_provider_cfg_t *cfg, void *ctx);
esp_err_t ai_provider_start(void);
esp_err_t ai_provider_stop(void);

ai_prov_state_t ai_provider_state(void);
bool ai_provider_ready(void);

esp_err_t ai_provider_listen_start(void);
esp_err_t ai_provider_listen_stop(void);
esp_err_t ai_provider_abort(void);
esp_err_t ai_provider_send_audio(const void *data, size_t len);

#ifdef __cplusplus
}
#endif
