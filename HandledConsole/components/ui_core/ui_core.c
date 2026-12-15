#include "ui_core.h"

#include "bsp_display.h"
#include "bsp_input.h"

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define TAG "ui_core"

/* Two partial draw buffers in internal RAM. 32 lines = 15,360 bytes, which
 * fits in one 16KB DMA bounce buffer (one SPI transaction per flush). */
#define UI_BUF_LINES  32
#define UI_TASK_STACK 12288
#define UI_TASK_PRIO  4

static lv_disp_draw_buf_t s_draw_buf;
static lv_disp_drv_t s_disp_drv;
static lv_indev_drv_t s_indev_drv;
static lv_disp_t *s_disp;
static lv_indev_t *s_indev;
static lv_color_t *s_buf1;
static lv_color_t *s_buf2;
static esp_timer_handle_t s_tick_timer;
static SemaphoreHandle_t s_lock;

void ui_lock(void)
{
    if (s_lock != NULL) {
        xSemaphoreTake(s_lock, portMAX_DELAY);
    }
}

void ui_unlock(void)
{
    if (s_lock != NULL) {
        xSemaphoreGive(s_lock);
    }
}

/* Flush is synchronous (blocks until DMA done) and does the ST7789 byte swap
 * internally, so LVGL buffers stay little-endian RGB565. */
static void display_flush_cb(lv_disp_drv_t *drv, const lv_area_t *area,
                             lv_color_t *color_p)
{
    /* LVGL areas are inclusive; bsp_display_flush is exclusive on x_end/y_end. */
    esp_err_t err = bsp_display_flush(area->x1, area->y1,
                                      area->x2 + 1, area->y2 + 1, color_p);
    if (err != ESP_OK) {
        /* Hot path: no logging, per docs/06 §5.2. */
    }
    lv_disp_flush_ready(drv);
}

static lv_key_t key_of(uint32_t state)
{
    if (state & (1u << BSP_KEY_UP))    return LV_KEY_UP;
    if (state & (1u << BSP_KEY_DOWN))  return LV_KEY_DOWN;
    if (state & (1u << BSP_KEY_LEFT))  return LV_KEY_LEFT;
    if (state & (1u << BSP_KEY_RIGHT)) return LV_KEY_RIGHT;
    if (state & (1u << BSP_KEY_A))     return LV_KEY_ENTER;
    if (state & (1u << BSP_KEY_B))     return LV_KEY_ESC;
    if (state & (1u << BSP_KEY_START)) return LV_KEY_HOME;
    if (state & (1u << BSP_KEY_CTRL))  return LV_KEY_NEXT;
    return 0;
}

static void input_read_cb(lv_indev_drv_t *drv, lv_indev_data_t *data)
{
    static lv_key_t last_key = 0;
    uint32_t state = bsp_input_state();
    lv_key_t key = key_of(state);

    if (key != 0) {
        last_key = key;
        data->key = key;
        data->state = LV_INDEV_STATE_PR;
    } else {
        data->key = last_key;
        data->state = LV_INDEV_STATE_REL;
        last_key = 0;
    }
}

static void tick_timer_cb(void *arg)
{
    (void)arg;
    lv_tick_inc(5);
}

static void lvgl_task(void *arg)
{
    (void)arg;
    while (true) {
        ui_lock();
        uint32_t delay = lv_timer_handler();
        ui_unlock();
        vTaskDelay(pdMS_TO_TICKS(delay > 0 ? delay : 5));
    }
}

esp_err_t ui_init(void)
{
    if (s_lock == NULL) {
        s_lock = xSemaphoreCreateMutex();
        if (s_lock == NULL) {
            ESP_LOGE(TAG, "lock create failed");
            return ESP_ERR_NO_MEM;
        }
    }

    lv_init();

    size_t px = (size_t)bsp_display_width() * UI_BUF_LINES;
    s_buf1 = heap_caps_malloc(px * sizeof(lv_color_t), MALLOC_CAP_INTERNAL);
    s_buf2 = heap_caps_malloc(px * sizeof(lv_color_t), MALLOC_CAP_INTERNAL);
    if (s_buf1 == NULL || s_buf2 == NULL) {
        ESP_LOGE(TAG, "draw buffer alloc failed");
        return ESP_ERR_NO_MEM;
    }
    lv_disp_draw_buf_init(&s_draw_buf, s_buf1, s_buf2, px);

    lv_disp_drv_init(&s_disp_drv);
    s_disp_drv.hor_res = bsp_display_width();
    s_disp_drv.ver_res = bsp_display_height();
    s_disp_drv.flush_cb = display_flush_cb;
    s_disp_drv.draw_buf = &s_draw_buf;
    s_disp = lv_disp_drv_register(&s_disp_drv);

    lv_indev_drv_init(&s_indev_drv);
    s_indev_drv.type = LV_INDEV_TYPE_KEYPAD;
    s_indev_drv.read_cb = input_read_cb;
    s_indev = lv_indev_drv_register(&s_indev_drv);

    esp_timer_create_args_t tick_args = {
        .callback = tick_timer_cb,
        .name = "lvgl_tick",
    };
    esp_err_t err = esp_timer_create(&tick_args, &s_tick_timer);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "tick timer create failed");
        return err;
    }
    esp_timer_start_periodic(s_tick_timer, 5000); /* 5 ms */

    if (xTaskCreate(lvgl_task, "lvgl", UI_TASK_STACK, NULL, UI_TASK_PRIO,
                    NULL) != pdPASS) {
        ESP_LOGE(TAG, "lvgl task create failed");
        return ESP_ERR_NO_MEM;
    }

    ESP_LOGI(TAG, "lvgl ready %dx%d", bsp_display_width(),
             bsp_display_height());
    return ESP_OK;
}

lv_disp_t *ui_display(void)
{
    return s_disp;
}

lv_indev_t *ui_indev(void)
{
    return s_indev;
}
