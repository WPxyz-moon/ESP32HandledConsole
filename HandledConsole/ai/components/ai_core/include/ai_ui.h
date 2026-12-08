#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "esp_err.h"
#include "lvgl.h"

#include "ai_pet.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * AI firmware single-screen UI (docs/09 §5).
 *
 * One LVGL screen, no page stack, no navigation group. Layout:
 *   - top status row: Wi-Fi / AI / REC corner indicators
 *   - center pet placeholder (replaced by programmatic pet in P1)
 *   - two subtitle lines (user / pet)
 *   - bottom operation hint
 *   - centered transient overlay (activation code / error)
 *   - top transient volume bar
 *
 * This module depends only on LVGL; it does not include svc_net. The app
 * layer maps net_state_t / app state into the enums below.
 */

/* Wi-Fi corner indicator: user-facing three states. */
typedef enum {
    AI_WIFI_OFFLINE = 0,   /* grey: IDLE / ERROR */
    AI_WIFI_CONNECTING,    /* blink: CONNECTING / PROVISIONING */
    AI_WIFI_ONLINE,        /* green: CONNECTED / ONLINE */
} ai_wifi_state_t;

/* AI service corner indicator. */
typedef enum {
    AI_SVC_IDLE = 0,       /* grey */
    AI_SVC_OTA,            /* blue blink: activation in progress */
    AI_SVC_HANDSHAKE,      /* yellow: wss handshake */
    AI_SVC_SESSION,        /* green: session active */
    AI_SVC_ERROR,          /* red */
} ai_svc_state_t;

/* Create and show the single screen. Call after ui_init(). */
esp_err_t ai_ui_init(void);

/* Corner indicators. */
void ai_ui_set_wifi(ai_wifi_state_t st);
void ai_ui_set_ai(ai_svc_state_t st);
void ai_ui_set_recording(bool on);

/* Subtitles (two lines, fixed "用户："/"宠物：" prefixes). */
void ai_ui_set_user_text(const char *text);
void ai_ui_set_pet_text(const char *text);
void ai_ui_append_pet_text(const char *text);

/* Pet expression (rendered by ai_pet). */
void ai_ui_set_pet_expr(ai_pet_expr_t expr);

/* Transient overlay / volume feedback. */
void ai_ui_show_activation(const char *code);
void ai_ui_show_error(const char *msg);
void ai_ui_show_volume(uint8_t percent);
void ai_ui_hide_overlay(void);

#ifdef __cplusplus
}
#endif
