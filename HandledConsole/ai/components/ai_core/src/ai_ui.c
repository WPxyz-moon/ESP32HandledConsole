#include "ai_ui.h"

#include "lvgl.h"
#include "esp_log.h"

#include <stdio.h>
#include <string.h>

#define TAG "ai_ui"

/* Dark palette (docs/09 §5.2 / §13.5). */
#define C_BG         lv_color_hex(0x101418)
#define C_TEXT       lv_color_hex(0xE8E8E8)
#define C_ACCENT     lv_color_hex(0x3AA0FF)
#define C_ON_ACCENT  lv_color_hex(0xFFFFFF)
#define C_GREY       lv_color_hex(0x5A5F66)
#define C_BLUE       lv_color_hex(0x3498DB)
#define C_YELLOW     lv_color_hex(0xF1C40F)
#define C_GREEN      lv_color_hex(0x2ECC71)
#define C_RED        lv_color_hex(0xE74C3C)

#define DOT_SIZE       12
#define SUBTITLE_BUF   128
#define OVERLAY_ERR_MS 3000

static lv_obj_t *s_screen;
static lv_obj_t *s_dot_wifi;
static lv_obj_t *s_dot_ai;
static lv_obj_t *s_dot_rec;
static lv_obj_t *s_label_user;
static lv_obj_t *s_label_pet;
static lv_obj_t *s_overlay;
static lv_obj_t *s_overlay_label;
static lv_obj_t *s_vol_bar;
static lv_obj_t *s_vol_fill;

static lv_timer_t *s_blink_timer;
static lv_timer_t *s_vol_timer;
static lv_timer_t *s_overlay_timer;

static ai_wifi_state_t s_wifi = AI_WIFI_OFFLINE;
static ai_svc_state_t s_ai = AI_SVC_IDLE;

static char s_pet_buf[SUBTITLE_BUF];

static lv_color_t wifi_color(ai_wifi_state_t st)
{
    switch (st) {
    case AI_WIFI_ONLINE:     return C_GREEN;
    case AI_WIFI_CONNECTING: return C_BLUE;
    default:                 return C_GREY;
    }
}

static lv_color_t ai_color(ai_svc_state_t st)
{
    switch (st) {
    case AI_SVC_OTA:       return C_BLUE;
    case AI_SVC_HANDSHAKE: return C_YELLOW;
    case AI_SVC_SESSION:   return C_GREEN;
    case AI_SVC_ERROR:     return C_RED;
    default:               return C_GREY;
    }
}

static void set_dot(lv_obj_t *dot, lv_color_t color)
{
    lv_obj_set_style_bg_color(dot, color, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
}

static lv_obj_t *make_dot(lv_obj_t *parent, lv_color_t color)
{
    lv_obj_t *dot = lv_obj_create(parent);
    lv_obj_set_size(dot, DOT_SIZE, DOT_SIZE);
    lv_obj_set_style_radius(dot, DOT_SIZE / 2, 0);
    lv_obj_set_style_bg_color(dot, color, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(dot, 0, 0);
    lv_obj_set_style_pad_all(dot, 0, 0);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_SCROLLABLE);
    return dot;
}

static lv_obj_t *make_label(lv_obj_t *parent, lv_color_t color,
                            const lv_font_t *font)
{
    lv_obj_t *lbl = lv_label_create(parent);
    lv_obj_set_style_text_color(lbl, color, 0);
    lv_obj_set_style_text_font(lbl, font, 0);
    return lbl;
}

static void vol_hide_cb(lv_timer_t *t)
{
    lv_obj_add_flag(s_vol_bar, LV_OBJ_FLAG_HIDDEN);
    lv_timer_del(t);
    s_vol_timer = NULL;
}

static void overlay_hide_cb(lv_timer_t *t)
{
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    lv_timer_del(t);
    s_overlay_timer = NULL;
}

static void blink_cb(lv_timer_t *t)
{
    (void)t;
    static bool phase = false;
    phase = !phase;
    if (s_wifi == AI_WIFI_CONNECTING) {
        lv_obj_set_style_bg_opa(s_dot_wifi,
                                phase ? LV_OPA_COVER : LV_OPA_20, 0);
    }
    if (s_ai == AI_SVC_OTA) {
        lv_obj_set_style_bg_opa(s_dot_ai,
                                phase ? LV_OPA_COVER : LV_OPA_20, 0);
    }
}

static void overlay_show(const char *text, uint32_t autohide_ms)
{
    lv_label_set_text(s_overlay_label, text ? text : "");
    lv_obj_clear_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_overlay);

    if (s_overlay_timer) {
        lv_timer_del(s_overlay_timer);
        s_overlay_timer = NULL;
    }
    if (autohide_ms > 0) {
        s_overlay_timer = lv_timer_create(overlay_hide_cb, autohide_ms, NULL);
    }
}

esp_err_t ai_ui_init(void)
{
    s_screen = lv_scr_act();
    lv_obj_set_style_bg_color(s_screen, C_BG, 0);
    lv_obj_set_style_bg_opa(s_screen, LV_OPA_COVER, 0);

    /* ---- status row: Wi-Fi / AI / REC ---- */
    s_dot_wifi = make_dot(s_screen, C_GREY);
    lv_obj_align(s_dot_wifi, LV_ALIGN_TOP_LEFT, 16, 10);
    lv_obj_t *lbl = make_label(s_screen, C_TEXT, &lv_font_montserrat_14);
    lv_label_set_text(lbl, "Wi-Fi");
    lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 34, 8);

    s_dot_ai = make_dot(s_screen, C_GREY);
    lv_obj_align(s_dot_ai, LV_ALIGN_TOP_LEFT, 108, 10);
    lbl = make_label(s_screen, C_TEXT, &lv_font_montserrat_14);
    lv_label_set_text(lbl, "AI");
    lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 126, 8);

    s_dot_rec = make_dot(s_screen, C_GREY);
    lv_obj_align(s_dot_rec, LV_ALIGN_TOP_LEFT, 176, 10);
    lbl = make_label(s_screen, C_TEXT, &lv_font_montserrat_14);
    lv_label_set_text(lbl, "REC");
    lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 194, 8);

    /* ---- pet placeholder (circle + two eyes; replaced in P1) ---- */
    lv_obj_t *pet = lv_obj_create(s_screen);
    lv_obj_set_size(pet, 120, 120);
    lv_obj_set_style_radius(pet, 60, 0);
    lv_obj_set_style_bg_color(pet, C_ACCENT, 0);
    lv_obj_set_style_bg_opa(pet, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(pet, 0, 0);
    lv_obj_set_style_pad_all(pet, 0, 0);
    lv_obj_align(pet, LV_ALIGN_TOP_MID, 0, 60);
    lv_obj_clear_flag(pet, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *eye = make_dot(pet, C_ON_ACCENT);
    lv_obj_set_pos(eye, 34, 50);
    eye = make_dot(pet, C_ON_ACCENT);
    lv_obj_set_pos(eye, 72, 50);

    /* ---- subtitles ---- */
    s_label_user = make_label(s_screen, C_ACCENT, &lv_font_montserrat_14);
    lv_label_set_long_mode(s_label_user, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_label_user, 216);
    lv_label_set_text(s_label_user, "User: ");
    lv_obj_align(s_label_user, LV_ALIGN_TOP_LEFT, 12, 200);

    s_label_pet = make_label(s_screen, C_ON_ACCENT, &lv_font_montserrat_14);
    lv_label_set_long_mode(s_label_pet, LV_LABEL_LONG_DOT);
    lv_obj_set_width(s_label_pet, 216);
    lv_label_set_text(s_label_pet, "Pet: ");
    lv_obj_align(s_label_pet, LV_ALIGN_TOP_LEFT, 12, 222);

    /* ---- operation hint ---- */
    lv_obj_t *hint = make_label(s_screen, C_GREY, &lv_font_montserrat_14);
    lv_label_set_text(hint, "Hold A: talk   B: stop");
    lv_obj_align(hint, LV_ALIGN_BOTTOM_MID, 0, -6);

    /* ---- overlay (hidden) ---- */
    s_overlay = lv_obj_create(s_screen);
    lv_obj_set_size(s_overlay, 200, 80);
    lv_obj_set_style_bg_color(s_overlay, lv_color_hex(0x1E2328), 0);
    lv_obj_set_style_bg_opa(s_overlay, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_overlay, 10, 0);
    lv_obj_set_style_border_color(s_overlay, C_ACCENT, 0);
    lv_obj_set_style_border_width(s_overlay, 1, 0);
    lv_obj_set_style_pad_all(s_overlay, 8, 0);
    lv_obj_center(s_overlay);
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);

    s_overlay_label = make_label(s_overlay, C_TEXT, &lv_font_montserrat_14);
    lv_label_set_long_mode(s_overlay_label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(s_overlay_label, 176);
    lv_obj_center(s_overlay_label);

    /* ---- volume bar (hidden) ---- */
    s_vol_bar = lv_obj_create(s_screen);
    lv_obj_set_size(s_vol_bar, 240, 6);
    lv_obj_set_style_bg_color(s_vol_bar, C_GREY, 0);
    lv_obj_set_style_bg_opa(s_vol_bar, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_vol_bar, 0, 0);
    lv_obj_set_style_pad_all(s_vol_bar, 0, 0);
    lv_obj_set_style_border_width(s_vol_bar, 0, 0);
    lv_obj_align(s_vol_bar, LV_ALIGN_TOP_MID, 0, 0);
    lv_obj_add_flag(s_vol_bar, LV_OBJ_FLAG_HIDDEN);

    s_vol_fill = lv_obj_create(s_vol_bar);
    lv_obj_set_size(s_vol_fill, 0, 6);
    lv_obj_set_style_bg_color(s_vol_fill, C_ACCENT, 0);
    lv_obj_set_style_bg_opa(s_vol_fill, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(s_vol_fill, 0, 0);
    lv_obj_set_style_pad_all(s_vol_fill, 0, 0);
    lv_obj_set_style_border_width(s_vol_fill, 0, 0);
    lv_obj_align(s_vol_fill, LV_ALIGN_LEFT_MID, 0, 0);

    /* blink timer for CONNECTING / OTA states */
    s_blink_timer = lv_timer_create(blink_cb, 250, NULL);

    ESP_LOGI(TAG, "single screen ready");
    return ESP_OK;
}

void ai_ui_set_wifi(ai_wifi_state_t st)
{
    s_wifi = st;
    set_dot(s_dot_wifi, wifi_color(st));
}

void ai_ui_set_ai(ai_svc_state_t st)
{
    s_ai = st;
    set_dot(s_dot_ai, ai_color(st));
}

void ai_ui_set_recording(bool on)
{
    set_dot(s_dot_rec, on ? C_RED : C_GREY);
}

void ai_ui_set_user_text(const char *text)
{
    lv_label_set_text_fmt(s_label_user, "User: %s", text ? text : "");
}

void ai_ui_set_pet_text(const char *text)
{
    snprintf(s_pet_buf, sizeof(s_pet_buf), "Pet: %s", text ? text : "");
    lv_label_set_text(s_label_pet, s_pet_buf);
}

void ai_ui_append_pet_text(const char *text)
{
    if (text == NULL) {
        return;
    }
    size_t n = strlen(s_pet_buf);
    if (n < sizeof(s_pet_buf)) {
        snprintf(s_pet_buf + n, sizeof(s_pet_buf) - n, "%s", text);
    }
    lv_label_set_text(s_label_pet, s_pet_buf);
}

void ai_ui_show_activation(const char *code)
{
    char buf[64];
    snprintf(buf, sizeof(buf), "Activation code\n%s", code ? code : "");
    overlay_show(buf, 0);   /* stays until ai_ui_hide_overlay() */
}

void ai_ui_show_error(const char *msg)
{
    overlay_show(msg, OVERLAY_ERR_MS);
}

void ai_ui_show_volume(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }
    lv_obj_set_size(s_vol_fill, (lv_coord_t)(240 * percent / 100), 6);
    lv_obj_clear_flag(s_vol_bar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_vol_bar);

    if (s_vol_timer) {
        lv_timer_del(s_vol_timer);
        s_vol_timer = NULL;
    }
    s_vol_timer = lv_timer_create(vol_hide_cb, 1500, NULL);
}

void ai_ui_hide_overlay(void)
{
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    if (s_overlay_timer) {
        lv_timer_del(s_overlay_timer);
        s_overlay_timer = NULL;
    }
}
