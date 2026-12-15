#include "ui_status_bar.h"

#include "ui_nav.h"
#include "ui_theme.h"

#include "bsp_storage.h"
#include "net_service.h"

#include "esp_log.h"

#include <string.h>

#define TAG "status_bar"

#define C_GREY    lv_color_hex(0x8A8F96)
#define C_BLUE    lv_color_hex(0x3498DB)
#define C_GREEN   lv_color_hex(0x2ECC71)
#define C_RED     lv_color_hex(0xE74C3C)
#define C_YELLOW  lv_color_hex(0xF1C40F)

typedef struct {
    lv_obj_t *box;
    lv_obj_t *wifi_dot;
    lv_obj_t *wifi_lbl;
    lv_obj_t *sd_dot;
    lv_obj_t *sd_lbl;
    lv_timer_t *timer;
} status_bar_t;

/* Only one factory screen is active at a time; the active bar can refresh
 * its theme colors in place (used by the theme preview page). */
static status_bar_t *s_active;

static lv_obj_t *make_dot(lv_obj_t *parent, lv_color_t color)
{
    lv_obj_t *dot = lv_obj_create(parent);
    lv_obj_set_size(dot, 8, 8);
    lv_obj_set_style_radius(dot, 4, 0);
    lv_obj_set_style_bg_color(dot, color, 0);
    lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(dot, 0, 0);
    lv_obj_set_style_pad_all(dot, 0, 0);
    lv_obj_clear_flag(dot, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    return dot;
}

static lv_obj_t *make_label(lv_obj_t *parent, const char *text)
{
    lv_obj_t *lbl = lv_label_create(parent);
    lv_label_set_text(lbl, text);
    lv_obj_set_style_text_font(lbl, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(lbl, ui_theme_text(), 0);
    return lbl;
}

static void bar_update(status_bar_t *sb)
{
    net_state_t st = net_service_state();
    const char *wifi_text;
    lv_color_t wifi_color;

    switch (st) {
    case NET_STATE_ONLINE:
        wifi_text = "在线";
        wifi_color = C_GREEN;
        break;
    case NET_STATE_CONNECTED:
        wifi_text = "已连接";
        wifi_color = C_GREEN;
        break;
    case NET_STATE_CONNECTING:
        wifi_text = "连接中";
        wifi_color = C_BLUE;
        break;
    case NET_STATE_PROVISIONING:
        wifi_text = "配网中";
        wifi_color = C_YELLOW;
        break;
    case NET_STATE_ERROR:
        wifi_text = "网络错误";
        wifi_color = C_RED;
        break;
    default:
        wifi_text = "离线";
        wifi_color = C_GREY;
        break;
    }

    lv_label_set_text(sb->wifi_lbl, wifi_text);
    lv_obj_set_style_bg_color(sb->wifi_dot, wifi_color, 0);

    bool sd = bsp_storage_sd_ready();
    lv_label_set_text(sb->sd_lbl, sd ? "SD" : "无卡");
    lv_obj_set_style_bg_color(sb->sd_dot, sd ? C_GREEN : C_GREY, 0);
}

static void bar_timer_cb(lv_timer_t *t)
{
    status_bar_t *sb = (status_bar_t *)t->user_data;
    if (sb != NULL) {
        bar_update(sb);
    }
}

static void bar_delete_cb(lv_event_t *e)
{
    status_bar_t *sb = (status_bar_t *)lv_event_get_user_data(e);
    if (sb == NULL) {
        return;
    }
    if (sb->timer != NULL) {
        lv_timer_del(sb->timer);
        sb->timer = NULL;
    }
    if (s_active == sb) {
        s_active = NULL;
    }
    lv_mem_free(sb);
}

void ui_status_bar_create(lv_obj_t *parent)
{
    status_bar_t *sb = lv_mem_alloc(sizeof(*sb));
    if (sb == NULL) {
        ESP_LOGE(TAG, "no memory for status bar");
        return;
    }
    memset(sb, 0, sizeof(*sb));

    sb->box = lv_obj_create(parent);
    lv_obj_set_size(sb->box, 240, UI_STATUS_BAR_H);
    lv_obj_set_pos(sb->box, 0, 0);
    lv_obj_set_style_bg_color(sb->box, ui_theme_bg(), 0);
    lv_obj_set_style_bg_opa(sb->box, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(sb->box, 0, 0);
    lv_obj_set_style_pad_all(sb->box, 0, 0);
    lv_obj_set_style_border_side(sb->box, LV_BORDER_SIDE_BOTTOM, 0);
    lv_obj_set_style_border_width(sb->box, 1, 0);
    lv_obj_set_style_border_color(sb->box, ui_theme_accent(), 0);
    lv_obj_clear_flag(sb->box, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);

    /* Wi-Fi on the left */
    sb->wifi_dot = make_dot(sb->box, C_GREY);
    lv_obj_align(sb->wifi_dot, LV_ALIGN_LEFT_MID, 10, 0);
    sb->wifi_lbl = make_label(sb->box, "离线");
    lv_obj_align(sb->wifi_lbl, LV_ALIGN_LEFT_MID, 24, 0);

    /* SD on the right */
    sb->sd_lbl = make_label(sb->box, "无卡");
    lv_obj_align(sb->sd_lbl, LV_ALIGN_RIGHT_MID, -22, 0);
    sb->sd_dot = make_dot(sb->box, C_GREY);
    lv_obj_align(sb->sd_dot, LV_ALIGN_RIGHT_MID, -10, 0);

    lv_obj_add_event_cb(sb->box, bar_delete_cb, LV_EVENT_DELETE, sb);

    sb->timer = lv_timer_create(bar_timer_cb, 1000, sb);
    s_active = sb;
    bar_update(sb);
}

void ui_status_bar_refresh_theme(void)
{
    status_bar_t *sb = s_active;
    if (sb == NULL) {
        return;
    }
    lv_obj_set_style_bg_color(sb->box, ui_theme_bg(), 0);
    lv_obj_set_style_border_color(sb->box, ui_theme_accent(), 0);
    lv_obj_set_style_text_color(sb->wifi_lbl, ui_theme_text(), 0);
    lv_obj_set_style_text_color(sb->sd_lbl, ui_theme_text(), 0);
}