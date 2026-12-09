#include "ai_app.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "ai_config.h"
#include "ai_pet.h"
#include "ai_provider.h"
#include "ai_settings.h"
#include "ai_ui.h"
#include "ai_voice.h"
#include "bsp_display.h"
#include "bsp_imu.h"
#include "bsp_input.h"
#include "esp_log.h"
#include "event_bus.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "net_service.h"
#include "ota_manager.h"
#include "settings.h"
#include "system.h"

#define TAG "ai_app"

#define PTT_HOLD_MS      300
#define EXIT_HOLD_MS     1500
#define IDLE_SLEEP_MS    60000
#define APP_QUEUE_LEN    16

typedef enum {
    AI_GESTURE_SHAKE = 0,
    AI_GESTURE_TILT_LEFT,
    AI_GESTURE_TILT_RIGHT,
    AI_GESTURE_FACE_DOWN,
} ai_gesture_t;

typedef enum {
    APP_EVT_NET = 0,
    APP_EVT_GESTURE,
} app_evt_type_t;

typedef struct {
    uint8_t type;
    uint8_t value;
} app_evt_t;

static QueueHandle_t s_queue;
static volatile bool s_ptt;
static uint32_t s_last_activity;
static bool s_a_prev;
static bool s_b_prev;
static bool s_up_prev;
static bool s_down_prev;
static bool s_exit_hold;
static uint32_t s_exit_ms;
static uint32_t s_a_down_ms;
static bool s_a_started_ptt;
static bool s_provider_started;

static uint32_t now_ms(void)
{
    return (uint32_t)(xTaskGetTickCount() * portTICK_PERIOD_MS);
}

static void post_evt(app_evt_type_t type, uint8_t value)
{
    app_evt_t evt = { .type = (uint8_t)type, .value = value };
    xQueueSend(s_queue, &evt, 0);
}

static ai_wifi_state_t wifi_state_from_net(net_state_t st)
{
    switch (st) {
    case NET_STATE_CONNECTED:
    case NET_STATE_ONLINE:
        return AI_WIFI_ONLINE;
    case NET_STATE_CONNECTING:
    case NET_STATE_PROVISIONING:
        return AI_WIFI_CONNECTING;
    default:
        return AI_WIFI_OFFLINE;
    }
}

static ai_svc_state_t svc_state_from_prov(ai_prov_state_t st)
{
    switch (st) {
    case AI_PROV_OTA:
    case AI_PROV_ACTIVATING:
        return AI_SVC_OTA;
    case AI_PROV_WS_CONNECTING:
        return AI_SVC_HANDSHAKE;
    case AI_PROV_READY:
        return AI_SVC_SESSION;
    case AI_PROV_ERROR:
        return AI_SVC_ERROR;
    case AI_PROV_OFFLINE:
    default:
        return AI_SVC_IDLE;
    }
}

static void pet_emotion(const char *emotion)
{
    ai_pet_expr_t expr = AI_PET_SPEAKING;

    if (emotion == NULL || emotion[0] == '\0') {
        return;
    }
    if (strcmp(emotion, "happy") == 0 ||
        strcmp(emotion, "excited") == 0 ||
        strcmp(emotion, "laughing") == 0) {
        expr = AI_PET_HAPPY;
    } else if (strcmp(emotion, "sad") == 0 ||
               strcmp(emotion, "fearful") == 0) {
        expr = AI_PET_ERROR;
    } else if (strcmp(emotion, "angry") == 0) {
        expr = AI_PET_DIZZY;
    } else if (strcmp(emotion, "sleepy") == 0) {
        expr = AI_PET_SLEEP;
    }
    ai_ui_set_pet_expr(expr);
}

static void on_net_event(const app_event_t *ev, void *ctx)
{
    (void)ctx;
    ai_ui_set_wifi(wifi_state_from_net((net_state_t)ev->u.net.state));
    post_evt(APP_EVT_NET, ev->u.net.state);
}

static void on_imu(const bsp_imu_sample_t *sample, void *ctx)
{
    static uint32_t last_gesture;
    uint32_t now = now_ms();
    (void)ctx;

    if (sample == NULL || now - last_gesture < 800) {
        return;
    }

    float mag2 = sample->ax_g * sample->ax_g +
                 sample->ay_g * sample->ay_g +
                 sample->az_g * sample->az_g;
    float delta = fabsf(sqrtf(mag2) - 1.0f);

    if (delta > 0.9f) {
        last_gesture = now;
        post_evt(APP_EVT_GESTURE, AI_GESTURE_SHAKE);
    } else if (sample->ax_g > 0.65f) {
        last_gesture = now;
        post_evt(APP_EVT_GESTURE, AI_GESTURE_TILT_RIGHT);
    } else if (sample->ax_g < -0.65f) {
        last_gesture = now;
        post_evt(APP_EVT_GESTURE, AI_GESTURE_TILT_LEFT);
    } else if (sample->az_g < -0.75f) {
        last_gesture = now;
        post_evt(APP_EVT_GESTURE, AI_GESTURE_FACE_DOWN);
    }
}

static void on_prov_state(ai_prov_state_t state, const char *detail, void *ctx)
{
    (void)ctx;
    ai_ui_set_ai(svc_state_from_prov(state));

    if (state == AI_PROV_READY) {
        ai_ui_hide_overlay();
        ai_ui_set_pet_expr(AI_PET_IDLE);
    } else if (state == AI_PROV_ERROR) {
        ai_ui_set_pet_expr(AI_PET_ERROR);
        if (detail != NULL) {
            ESP_LOGW(TAG, "provider: %s", detail);
            ai_ui_show_error(detail);
        }
    }
}

static void on_activation(const char *code, const char *message, void *ctx)
{
    (void)message;
    (void)ctx;
    ai_ui_show_activation(code);
    ai_ui_set_pet_text("请先在 XiaoZhi 控制台激活设备");
}

static void on_stt(const char *text, void *ctx)
{
    (void)ctx;
    s_last_activity = now_ms();
    ai_ui_set_user_text(text);
    ai_ui_set_pet_expr(AI_PET_THINKING);
}

static void on_llm(const char *emotion, const char *text, void *ctx)
{
    (void)ctx;
    s_last_activity = now_ms();
    pet_emotion(emotion);
    if (text != NULL && text[0] != '\0') {
        ai_ui_set_pet_text(text);
    }
}

static void on_tts_text(const char *text, void *ctx)
{
    (void)ctx;
    s_last_activity = now_ms();
    ai_ui_set_pet_text(text);
    ai_ui_set_pet_expr(AI_PET_SPEAKING);
}

static void on_tts_start(void *ctx)
{
    (void)ctx;
    ai_ui_set_pet_expr(AI_PET_SPEAKING);
}

static void on_tts_stop(void *ctx)
{
    (void)ctx;
    ai_ui_set_pet_expr(AI_PET_IDLE);
}

static void on_audio(const uint8_t *data, size_t len, void *ctx)
{
    (void)ctx;
    ai_voice_push_opus(data, len);
}

static void on_sample_rate(uint32_t sample_rate, void *ctx)
{
    (void)ctx;
    ai_voice_set_sample_rate(sample_rate);
}

static void do_exit(void)
{
    uint8_t pet = (uint8_t)ai_pet_expr();
    ai_settings_save_pet(&pet, sizeof(pet));

    ai_voice_abort();
    ai_provider_stop();
    net_service_stop();
    system_prepare_switch();
    bsp_display_set_backlight(0);
    ota_manager_boot_factory();

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}

static void handle_gesture(ai_gesture_t gesture)
{
    switch (gesture) {
    case AI_GESTURE_SHAKE:
        ai_ui_set_pet_expr(AI_PET_DIZZY);
        break;
    case AI_GESTURE_TILT_LEFT:
    case AI_GESTURE_TILT_RIGHT:
        ai_ui_set_pet_expr(AI_PET_HAPPY);
        break;
    case AI_GESTURE_FACE_DOWN:
        ai_ui_set_pet_expr(AI_PET_SLEEP);
        break;
    default:
        break;
    }
    s_last_activity = now_ms();
}

static void poll_input(uint32_t now)
{
    uint32_t state = bsp_input_state();
    bool a = (state & (1u << BSP_KEY_A)) != 0;
    bool b = (state & (1u << BSP_KEY_B)) != 0;
    bool up = (state & (1u << BSP_KEY_UP)) != 0;
    bool down = (state & (1u << BSP_KEY_DOWN)) != 0;
    bool start = (state & (1u << BSP_KEY_START)) != 0;

    if (a && !s_a_prev) {
        s_a_down_ms = now;
        s_a_started_ptt = false;
        s_last_activity = now;
    }
    if (a && !s_a_started_ptt && now - s_a_down_ms >= PTT_HOLD_MS) {
        s_a_started_ptt = true;
        if (ai_voice_start_ptt() == ESP_OK) {
            s_ptt = true;
            ai_ui_set_recording(true);
            ai_ui_set_pet_expr(AI_PET_LISTENING);
        } else {
            ai_ui_show_error("网络未就绪，无法语音");
            ai_ui_set_pet_expr(AI_PET_ERROR);
        }
    }
    if (!a && s_a_prev) {
        if (s_ptt) {
            ai_voice_stop_ptt();
            s_ptt = false;
            ai_ui_set_recording(false);
            ai_ui_set_pet_expr(AI_PET_THINKING);
        } else if (!s_a_started_ptt && now - s_a_down_ms < PTT_HOLD_MS) {
            ai_ui_set_pet_expr(AI_PET_HAPPY);
        }
        s_last_activity = now;
    }
    s_a_prev = a;

    if (b && !s_b_prev) {
        ai_voice_abort();
        s_ptt = false;
        ai_ui_set_recording(false);
        ai_ui_set_pet_expr(AI_PET_IDLE);
        s_last_activity = now;
    }
    s_b_prev = b;

    if (up && !s_up_prev) {
        uint8_t volume = ai_settings_volume() + 5;
        if (volume > 100) {
            volume = 100;
        }
        ai_settings_set_volume(volume);
        ai_voice_set_volume(volume);
        ai_ui_show_volume(volume);
        s_last_activity = now;
    }
    s_up_prev = up;

    if (down && !s_down_prev) {
        int volume = (int)ai_settings_volume() - 5;
        if (volume < 0) {
            volume = 0;
        }
        ai_settings_set_volume((uint8_t)volume);
        ai_voice_set_volume((uint8_t)volume);
        ai_ui_show_volume((uint8_t)volume);
        s_last_activity = now;
    }
    s_down_prev = down;

    if (start && b) {
        if (!s_exit_hold) {
            s_exit_hold = true;
            s_exit_ms = now;
        } else if (now - s_exit_ms >= EXIT_HOLD_MS) {
            do_exit();
        }
    } else {
        s_exit_hold = false;
    }
}

static void app_task(void *arg)
{
    (void)arg;
    uint32_t last_net_poll = 0;

    while (true) {
        uint32_t now = now_ms();
        app_evt_t evt;

        while (xQueueReceive(s_queue, &evt, 0) == pdTRUE) {
            if (evt.type == APP_EVT_GESTURE) {
                handle_gesture((ai_gesture_t)evt.value);
            }
        }

        poll_input(now);

        if (now - last_net_poll >= 1000) {
            last_net_poll = now;
            net_state_t net = net_service_state();
            bool online = net == NET_STATE_ONLINE;

            ai_ui_set_wifi(wifi_state_from_net(net));
            ai_ui_set_ai(svc_state_from_prov(ai_provider_state()));
            ai_ui_set_recording(s_ptt);

            if (online && !s_provider_started) {
                if (ai_provider_start() == ESP_OK) {
                    s_provider_started = true;
                }
            } else if (!online && s_provider_started) {
                ai_provider_stop();
                s_provider_started = false;
            }
        }

        if (!s_ptt && ai_pet_expr() != AI_PET_SLEEP &&
            now - s_last_activity > IDLE_SLEEP_MS) {
            ai_ui_set_pet_expr(AI_PET_SLEEP);
        }

        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

void ai_app_run(void)
{
    s_queue = xQueueCreate(APP_QUEUE_LEN, sizeof(app_evt_t));
    if (s_queue == NULL) {
        ESP_LOGE(TAG, "queue create failed");
        return;
    }

    ai_settings_init();
    if (ai_ui_init() != ESP_OK) {
        ESP_LOGE(TAG, "ui init failed");
    }
    if (ai_voice_init() != ESP_OK) {
        ESP_LOGE(TAG, "voice init failed");
    }
    ai_voice_set_volume(ai_settings_volume());
    bsp_display_set_backlight(ai_settings_brightness());

    char client_id[40] = {0};
    ai_settings_client_id(client_id, sizeof(client_id));

    static const ai_provider_cbs_t cbs = {
        .on_state = on_prov_state,
        .on_activation = on_activation,
        .on_stt = on_stt,
        .on_llm = on_llm,
        .on_tts_text = on_tts_text,
        .on_tts_start = on_tts_start,
        .on_tts_stop = on_tts_stop,
        .on_audio = on_audio,
        .on_sample_rate = on_sample_rate,
    };
    ai_provider_cfg_t cfg = {
        .tls_skip = ai_settings_tls_skip(),
        .mac = NULL,
        .client_id = client_id,
    };
    ai_provider_init(&cbs, &cfg, NULL);

    event_bus_subscribe(EVT_NET, on_net_event, NULL);
    bsp_imu_set_callback(on_imu, NULL);

    s_last_activity = now_ms();
    ai_ui_set_wifi(AI_WIFI_OFFLINE);
    ai_ui_set_ai(AI_SVC_IDLE);
    ai_ui_set_recording(false);
    ai_ui_set_pet_text("长按 A 跟我说话");

    esp_err_t err = net_service_init();
    if (err == ESP_OK) {
        /* Debug-only fallback: fill AI_WIFI_SSID/PASS in ai_config.h to test
         * the AI firmware without the factory provisioning UI. */
        if (AI_WIFI_SSID[0] != '\0') {
            char ssid[33] = {0};
            size_t len = sizeof(ssid);
            if (settings_get_str("net.ssid", ssid, &len) != ESP_OK ||
                ssid[0] == '\0') {
                net_service_set_credentials(AI_WIFI_SSID, AI_WIFI_PASS);
            }
        }

        err = net_service_start();
        if (err == ESP_ERR_NOT_FOUND) {
            ai_ui_set_wifi(AI_WIFI_OFFLINE);
            ai_ui_set_pet_text("未连接 Wi-Fi，请回主系统配网");
        }
    } else {
        ai_ui_set_wifi(AI_WIFI_OFFLINE);
        ESP_LOGW(TAG, "net init failed: %s", esp_err_to_name(err));
    }

    xTaskCreate(app_task, "ai_app", 8192, NULL, 5, NULL);
}
