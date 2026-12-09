#include "ai_ui.h"

#include "ai_pet.h"
#include "lvgl.h"
#include "ui_core.h"
#include "esp_log.h"

#include <stdio.h>
#include <string.h>

#define TAG "ai_ui"

/* Built-in 16px CJK font (CONFIG_LV_FONT_SIMSUN_16_CJK). It also carries
 * ASCII, so it is used for every label on this screen. */
#define AI_FONT (&lv_font_simsun_16_cjk)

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
#define SUBTITLE_W     216
#define SUBTITLE_MAX_CP 10   /* body codepoints after the 3-codepoint prefix */
#define PET_CX         120
#define PET_CY         132
#define PET_R          60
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

static char s_pet_buf[SUBTITLE_BUF];    /* body only, without the prefix */
static char s_user_buf[SUBTITLE_BUF];

/* ---- UTF-8 helpers ---------------------------------------------------- */

static size_t utf8_cp_count(const char *s)
{
    size_t n = 0;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if ((*p & 0xC0) != 0x80) {
            n++;
        }
    }
    return n;
}

/* Advance cps codepoints, always landing on a codepoint boundary. */
static const char *utf8_skip_cp(const char *s, size_t cps)
{
    while (cps-- > 0 && *s != '\0') {
        s++;
        while (*s != '\0' && ((unsigned char)*s & 0xC0) == 0x80) {
            s++;
        }
    }
    return s;
}

/* Render "prefix + body". When the body exceeds max_cp codepoints, keep the
 * tail (most recent text) and prefix it with an ellipsis, per docs/09 §5.2. */
static void set_subtitle(lv_obj_t *lbl, const char *prefix, const char *text,
                         size_t max_cp)
{
    size_t total = utf8_cp_count(text);
    const char *shown = text;

    if (total > max_cp) {
        shown = utf8_skip_cp(text, total - (max_cp - 1));
        lv_label_set_text_fmt(lbl, "%s…%s", prefix, shown);
    } else {
        lv_label_set_text_fmt(lbl, "%s%s", prefix, text);
    }
}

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
    ui_lock();
    s_screen = lv_scr_act();
    lv_obj_set_style_bg_color(s_screen, C_BG, 0);
    lv_obj_set_style_bg_opa(s_screen, LV_OPA_COVER, 0);

    /* ---- status row: Wi-Fi / AI / REC ---- */
    s_dot_wifi = make_dot(s_screen, C_GREY);
    lv_obj_align(s_dot_wifi, LV_ALIGN_TOP_LEFT, 16, 10);
    lv_obj_t *lbl = make_label(s_screen, C_TEXT, AI_FONT);
    lv_label_set_text(lbl, "Wi-Fi");
    lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 34, 8);

    s_dot_ai = make_dot(s_screen, C_GREY);
    lv_obj_align(s_dot_ai, LV_ALIGN_TOP_LEFT, 108, 10);
    lbl = make_label(s_screen, C_TEXT, AI_FONT);
    lv_label_set_text(lbl, "AI");
    lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 126, 8);

    s_dot_rec = make_dot(s_screen, C_GREY);
    lv_obj_align(s_dot_rec, LV_ALIGN_TOP_LEFT, 176, 10);
    lbl = make_label(s_screen, C_TEXT, AI_FONT);
    lv_label_set_text(lbl, "REC");
    lv_obj_align(lbl, LV_ALIGN_TOP_LEFT, 194, 8);

    /* ---- programmatic pet (docs/09 §6 / §10.2) ---- */
    esp_err_t err = ai_pet_init(s_screen, PET_CX, PET_CY, PET_R);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "pet init failed: %s", esp_err_to_name(err));
        ui_unlock();
        return err;
    }

    /* ---- subtitles ---- */
    s_label_user = make_label(s_screen, C_ACCENT, AI_FONT);
    lv_label_set_long_mode(s_label_user, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(s_label_user, SUBTITLE_W);
    lv_label_set_text(s_label_user, "用户：");
    lv_obj_align(s_label_user, LV_ALIGN_TOP_LEFT, 12, 198);

    s_label_pet = make_label(s_screen, C_ON_ACCENT, AI_FONT);
    lv_label_set_long_mode(s_label_pet, LV_LABEL_LONG_CLIP);
    lv_obj_set_width(s_label_pet, SUBTITLE_W);
    lv_label_set_text(s_label_pet, "宠物：");
    lv_obj_align(s_label_pet, LV_ALIGN_TOP_LEFT, 12, 222);

    /* ---- operation hint ---- */
    lv_obj_t *hint = make_label(s_screen, C_GREY, AI_FONT);
    lv_label_set_text(hint, "长按 A 说话   B 打断");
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

    s_overlay_label = make_label(s_overlay, C_TEXT, AI_FONT);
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
    ui_unlock();
    return ESP_OK;
}

void ai_ui_set_wifi(ai_wifi_state_t st)
{
    ui_lock();
    s_wifi = st;
    set_dot(s_dot_wifi, wifi_color(st));
    ui_unlock();
}

void ai_ui_set_ai(ai_svc_state_t st)
{
    ui_lock();
    s_ai = st;
    set_dot(s_dot_ai, ai_color(st));
    ui_unlock();
}

void ai_ui_set_recording(bool on)
{
    ui_lock();
    set_dot(s_dot_rec, on ? C_RED : C_GREY);
    ui_unlock();
}

void ai_ui_set_user_text(const char *text)
{
    ui_lock();
    snprintf(s_user_buf, sizeof(s_user_buf), "%s", text ? text : "");
    set_subtitle(s_label_user, "用户：", s_user_buf, SUBTITLE_MAX_CP);
    ui_unlock();
}

void ai_ui_set_pet_text(const char *text)
{
    ui_lock();
    snprintf(s_pet_buf, sizeof(s_pet_buf), "%s", text ? text : "");
    set_subtitle(s_label_pet, "宠物：", s_pet_buf, SUBTITLE_MAX_CP);
    ui_unlock();
}

void ai_ui_append_pet_text(const char *text)
{
    if (text == NULL) {
        return;
    }
    ui_lock();
    size_t n = strlen(s_pet_buf);
    if (n < sizeof(s_pet_buf) - 1) {
        snprintf(s_pet_buf + n, sizeof(s_pet_buf) - n, "%s", text);
    }
    set_subtitle(s_label_pet, "宠物：", s_pet_buf, SUBTITLE_MAX_CP);
    ui_unlock();
}

void ai_ui_set_pet_expr(ai_pet_expr_t expr)
{
    ui_lock();
    ai_pet_set_expr(expr);
    ui_unlock();
}

void ai_ui_show_activation(const char *code)
{
    char buf[64];
    ui_lock();
    snprintf(buf, sizeof(buf), "激活码\n%s", code ? code : "");
    overlay_show(buf, 0);   /* stays until ai_ui_hide_overlay() */
    ui_unlock();
}

void ai_ui_show_error(const char *msg)
{
    ui_lock();
    overlay_show(msg, OVERLAY_ERR_MS);
    ui_unlock();
}

void ai_ui_show_volume(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }
    ui_lock();
    lv_obj_set_size(s_vol_fill, (lv_coord_t)(240 * percent / 100), 6);
    lv_obj_clear_flag(s_vol_bar, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(s_vol_bar);

    if (s_vol_timer) {
        lv_timer_del(s_vol_timer);
        s_vol_timer = NULL;
    }
    s_vol_timer = lv_timer_create(vol_hide_cb, 1500, NULL);
    ui_unlock();
}

void ai_ui_hide_overlay(void)
{
    ui_lock();
    lv_obj_add_flag(s_overlay, LV_OBJ_FLAG_HIDDEN);
    if (s_overlay_timer) {
        lv_timer_del(s_overlay_timer);
        s_overlay_timer = NULL;
    }
    ui_unlock();
}
