#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "ai_provider.h"
#include "esp_err.h"

typedef struct {
    bool tls_skip;
    char mac[18];
    char client_id[40];
    char ota_url[192];
    char ws_url[256];
    char token[256];
    char board[64];
    char app_version[24];
    const ai_provider_cbs_t *cbs;
    void *ctx;
} ai_prov_ctx_t;

extern ai_prov_ctx_t g_ai_prov;

/* ai_http.c */
esp_err_t ai_ota_fetch(char *ws_url, size_t ws_url_cap,
                       char *token, size_t token_cap,
                       char *activation, size_t activation_cap);
int ai_ota_activate(void);

/* ai_ws.c */
esp_err_t ai_ws_start(const char *url, const char *token, bool tls_skip);
esp_err_t ai_ws_stop(void);
bool ai_ws_connected(void);
bool ai_ws_wait_connected(uint32_t timeout_ms);
esp_err_t ai_ws_send_text(const char *text);
esp_err_t ai_ws_send_bin(const void *data, size_t len);

/* ai_xz.c */
void ai_xz_on_connected(void);
void ai_xz_on_text(const char *data, size_t len);
void ai_xz_on_binary(const uint8_t *data, size_t len);
esp_err_t ai_xz_send_listen(bool start);
esp_err_t ai_xz_send_abort(void);

/* ai_ws.c -> provider state */
void ai_prov_on_ws_connected(void);
void ai_prov_on_ws_disconnected(void);

static inline void ai_prov_state_cb(ai_prov_state_t st, const char *detail)
{
    if (g_ai_prov.cbs && g_ai_prov.cbs->on_state) {
        g_ai_prov.cbs->on_state(st, detail, g_ai_prov.ctx);
    }
}
