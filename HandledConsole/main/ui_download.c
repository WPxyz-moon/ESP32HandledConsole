#include "ui_download.h"

#include "ui_input.h"
#include "ui_nav.h"
#include "ui_status_bar.h"
#include "ui_system.h"
#include "ui_theme.h"

#include "bsp_storage.h"
#include "settings.h"

#include "esp_log.h"
#include "esp_system.h"

#include <stdio.h>
#include <string.h>

#define TAG "ui_download"

#define KEY_URL      "dl.url"
#define URL_MAX_LEN  120
#define URL_DEFAULT  ""

/* UI constants. */
typedef struct {
    lv_obj_t *scr;
    lv_obj_t *url_lbl;
    lv_obj_t *bar;
    lv_obj_t *status_lbl;
    lv_obj_t *start_btn;
    lv_timer_t *timer;
    char url[URL_MAX_LEN + 1];
    bool busy;
} dl_page_t;

static dl_page_t *s_page;

/* ---- backend defaults -------------------------------------------------- */

__attribute__((weak)) esp_err_t ui_download_backend_start(const char *url)
{
    (void)url;
    return ESP_ERR_NOT_SUPPORTED;
}

__attribute__((weak)) void ui_download_backend_cancel(void)
{
}

/* ---- helpers ----------------------------------------------------------- */

static void load_url(dl_page_t *pg)
{
    size_t len = sizeof(pg->url);
    pg->url[0] = '\0';
    if (settings_get_str(KEY_URL, pg->url, &len) != ESP_OK || pg->url[0] == '\0') {
        snprintf(pg->url, sizeof(pg->url), "%s", URL_DEFAULT);
    }
}

static void refresh(dl_page_t *pg)
{
    if (pg->url_lbl != NULL) {
        lv_label_set_text_fmt(pg->url_lbl, "地址：%s",
                              pg->url[0] != '\0' ? pg->url : "（未设置）");
    }
    if (pg->start_btn != NULL) {
        lv_obj_t *lbl = lv_obj_get_child(pg->start_btn, 0);
        if (lbl != NULL) {
            lv_label_set_text(lbl, pg->busy ? "下载中…" : "开始下载");
        }
    }
}

static void set_status(dl_page_t *pg, const char *text)
{
    if (pg->status_lbl != NULL) {
        lv_label_set_text(pg->status_lbl, text);
    }
}

/* ---- page lifetime ----------------------------------------------------- */

static void page_timer_cb(lv_timer_t *t)
{
    dl_page_t *pg = (dl_page_t *)t->user_data;
    if (pg == NULL) {
        return;
    }
    /* Only warn while idle; never overwrite a download result message. */
    if (!pg->busy && !bsp_storage_sd_ready()) {
        set_status(pg, "SD 卡未挂载，无法保存 ROM");
    }
}

static void page_delete_cb(lv_event_t *e)
{
    dl_page_t *pg = (dl_page_t *)lv_event_get_user_data(e);
    if (pg == NULL) {
        return;
    }
    if (s_page == pg) {
        s_page = NULL;
    }
    if (pg->timer != NULL) {
        lv_timer_del(pg->timer);
        pg->timer = NULL;
    }
    lv_mem_free(pg);
}

/* ---- button handlers --------------------------------------------------- */

static void on_url_done(const char *text, bool accepted, void *ctx)
{
    (void)ctx;
    if (!accepted) {
        ui_download_show();
        return;
    }
    settings_set_str(KEY_URL, text != NULL ? text : "");
    ui_download_show();
}

static void on_edit_url(lv_event_t *e)
{
    dl_page_t *pg = (dl_page_t *)lv_event_get_user_data(e);
    ui_input_show("下载地址", pg->url, URL_MAX_LEN, on_url_done, NULL);
}

static void on_start(lv_event_t *e)
{
    dl_page_t *pg = (dl_page_t *)lv_event_get_user_data(e);

    if (pg->busy) {
        return;
    }
    if (pg->url[0] == '\0') {
        set_status(pg, "请先编辑下载地址");
        return;
    }
    if (!bsp_storage_sd_ready()) {
        set_status(pg, "SD 卡未挂载");
        return;
    }

    esp_err_t err = ui_download_backend_start(pg->url);
    if (err == ESP_ERR_NOT_SUPPORTED) {
        set_status(pg, "下载服务未接入（P4）");
        return;
    }
    if (err != ESP_OK) {
        set_status(pg, "启动下载失败");
        return;
    }

    pg->busy = true;
    lv_bar_set_value(pg->bar, 0, LV_ANIM_OFF);
    set_status(pg, "正在下载…");
    refresh(pg);
}

static void on_cancel(lv_event_t *e)
{
    dl_page_t *pg = (dl_page_t *)lv_event_get_user_data(e);
    if (!pg->busy) {
        set_status(pg, "当前没有下载任务");
        return;
    }
    ui_download_backend_cancel();
    pg->busy = false;
    set_status(pg, "已取消");
    refresh(pg);
}

static void on_back(lv_event_t *e)
{
    (void)e;
    ui_system_show();
}

/* ---- report API used by the downloader -------------------------------- */

void ui_download_report(int percent, const char *msg)
{
    if (s_page == NULL) {
        return;
    }
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    lv_bar_set_value(s_page->bar, percent, LV_ANIM_OFF);
    if (msg != NULL) {
        set_status(s_page, msg);
    }
}

void ui_download_finished(esp_err_t err)
{
    if (s_page == NULL) {
        return;
    }
    s_page->busy = false;
    if (err == ESP_OK) {
        lv_bar_set_value(s_page->bar, 100, LV_ANIM_OFF);
        set_status(s_page, "下载完成，可切换到游戏固件");
    } else {
        set_status(s_page, "下载失败，请重试");
    }
    refresh(s_page);
}

/* ---- page -------------------------------------------------------------- */

void ui_download_show(void)
{
    lv_obj_t *scr = ui_screen_new();

    dl_page_t *pg = lv_mem_alloc(sizeof(*pg));
    if (pg == NULL) {
        ESP_LOGE(TAG, "no memory for download page");
        return;
    }
    memset(pg, 0, sizeof(*pg));
    pg->scr = scr;
    s_page = pg;
    lv_obj_add_event_cb(scr, page_delete_cb, LV_EVENT_DELETE, pg);

    load_url(pg);

    ui_status_bar_create(scr);
    ui_title_create(scr, "游戏下载");

    pg->url_lbl = lv_label_create(scr);
    lv_obj_set_style_text_font(pg->url_lbl, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(pg->url_lbl, ui_theme_text(), 0);
    lv_obj_set_width(pg->url_lbl, 200);
    lv_label_set_long_mode(pg->url_lbl, LV_LABEL_LONG_WRAP);
    lv_obj_align(pg->url_lbl, LV_ALIGN_TOP_LEFT, 22, UI_STATUS_BAR_H + 40);

    pg->bar = lv_bar_create(scr);
    lv_bar_set_range(pg->bar, 0, 100);
    lv_bar_set_value(pg->bar, 0, LV_ANIM_OFF);
    lv_obj_set_size(pg->bar, 196, 12);
    lv_obj_align(pg->bar, LV_ALIGN_TOP_MID, 0, UI_STATUS_BAR_H + 84);

    pg->status_lbl = lv_label_create(scr);
    lv_label_set_text(pg->status_lbl, "目标目录：/roms/nes");
    lv_obj_set_style_text_font(pg->status_lbl, UI_FONT_CN, 0);
    lv_obj_set_style_text_color(pg->status_lbl, ui_theme_text(), 0);
    lv_obj_set_width(pg->status_lbl, 200);
    lv_obj_align(pg->status_lbl, LV_ALIGN_TOP_LEFT, 22, UI_STATUS_BAR_H + 104);

    lv_obj_t *list = ui_list_create(scr, UI_STATUS_BAR_H + 126, 122);

    pg->start_btn = ui_btn_create(list, "开始下载");
    lv_obj_set_size(pg->start_btn, 200, 34);
    lv_obj_add_event_cb(pg->start_btn, on_start, LV_EVENT_CLICKED, pg);
    ui_list_add(list, pg->start_btn);

    lv_obj_t *cancel = ui_btn_create(list, "取消");
    lv_obj_set_size(cancel, 200, 34);
    lv_obj_add_event_cb(cancel, on_cancel, LV_EVENT_CLICKED, pg);
    ui_list_add(list, cancel);

    lv_obj_t *edit = ui_btn_create(list, "编辑地址");
    lv_obj_set_size(edit, 200, 34);
    lv_obj_add_event_cb(edit, on_edit_url, LV_EVENT_CLICKED, pg);
    ui_list_add(list, edit);

    lv_obj_t *back = ui_btn_create(list, "返回");
    lv_obj_set_size(back, 200, 34);
    lv_obj_add_event_cb(back, on_back, LV_EVENT_CLICKED, NULL);
    ui_list_add(list, back);

    refresh(pg);
    pg->timer = lv_timer_create(page_timer_cb, 2000, pg);

    ui_screen_load(scr);
    ESP_LOGI(TAG, "download page shown");
}