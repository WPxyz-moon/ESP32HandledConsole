#include "net_service.h"
#include "net_internal.h"

#include "event_bus.h"
#include "settings.h"

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_sntp.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <string.h>
#include <time.h>

#define TAG "net_service"

#define NET_CONNECT_TIMEOUT_MS 15000
#define NET_SNTP_TIMEOUT_MS    15000
#define NET_RETRY_MIN_MS       1000
#define NET_RETRY_MAX_MS       30000

static bool s_ready;
static bool s_started;
static bool s_provisioning;
static volatile bool s_time_synced;

static net_state_t s_state = NET_STATE_IDLE;
static int s_last_err;

static char s_ssid[33];
static char s_pass[65];
static char s_ip[16];

static uint32_t s_retry_delay_ms;
static esp_timer_handle_t s_reconnect_timer;
static esp_timer_handle_t s_connect_timer;
static esp_timer_handle_t s_sntp_timer;
static esp_netif_t *s_sta_netif;
static esp_netif_t *s_ap_netif;

static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;

static const char *state_name(net_state_t st)
{
    switch (st) {
    case NET_STATE_IDLE:         return "idle";
    case NET_STATE_CONNECTING:   return "connecting";
    case NET_STATE_CONNECTED:    return "connected";
    case NET_STATE_ONLINE:       return "online";
    case NET_STATE_PROVISIONING: return "provisioning";
    case NET_STATE_ERROR:        return "error";
    default:                     return "unknown";
    }
}

static void post_net_event(net_state_t st, int code)
{
    app_event_t ev = {0};
    ev.type = EVT_NET;
    ev.timestamp_ms = (uint32_t)(esp_timer_get_time() / 1000);
    ev.u.net.state = (uint8_t)st;
    ev.u.net.code = code;
    (void)event_bus_post(&ev, 0);
}

static void set_state(net_state_t st, int code)
{
    bool changed;

    taskENTER_CRITICAL(&s_lock);
    changed = (s_state != st) || (s_last_err != code);
    s_state = st;
    s_last_err = code;
    taskEXIT_CRITICAL(&s_lock);

    if (changed) {
        ESP_LOGI(TAG, "state %s (code=%d)", state_name(st), code);
        post_net_event(st, code);
    }
}

static bool get_started(void)
{
    bool v;
    taskENTER_CRITICAL(&s_lock);
    v = s_started;
    taskEXIT_CRITICAL(&s_lock);
    return v;
}

static bool get_provisioning(void)
{
    bool v;
    taskENTER_CRITICAL(&s_lock);
    v = s_provisioning;
    taskEXIT_CRITICAL(&s_lock);
    return v;
}

static bool take_provisioning(void)
{
    bool was;
    taskENTER_CRITICAL(&s_lock);
    was = s_provisioning;
    s_provisioning = false;
    taskEXIT_CRITICAL(&s_lock);
    return was;
}

static bool have_credentials(void)
{
    bool v;
    taskENTER_CRITICAL(&s_lock);
    v = s_ssid[0] != '\0';
    taskEXIT_CRITICAL(&s_lock);
    return v;
}

static void copy_credentials(char *ssid, size_t ssid_cap,
                             char *pass, size_t pass_cap)
{
    taskENTER_CRITICAL(&s_lock);
    strncpy(ssid, s_ssid, ssid_cap - 1);
    ssid[ssid_cap - 1] = '\0';
    strncpy(pass, s_pass, pass_cap - 1);
    pass[pass_cap - 1] = '\0';
    taskEXIT_CRITICAL(&s_lock);
}

static bool load_credentials(void)
{
    char ssid[33] = {0};
    char pass[65] = {0};
    size_t len = sizeof(ssid);

    if (settings_get_str(NET_KEY_SSID, ssid, &len) != ESP_OK) {
        ssid[0] = '\0';
    }
    len = sizeof(pass);
    if (settings_get_str(NET_KEY_PASS, pass, &len) != ESP_OK) {
        pass[0] = '\0';
    }

    taskENTER_CRITICAL(&s_lock);
    strncpy(s_ssid, ssid, sizeof(s_ssid) - 1);
    s_ssid[sizeof(s_ssid) - 1] = '\0';
    strncpy(s_pass, pass, sizeof(s_pass) - 1);
    s_pass[sizeof(s_pass) - 1] = '\0';
    taskEXIT_CRITICAL(&s_lock);

    return ssid[0] != '\0';
}

static void time_sync_cb(struct timeval *tv)
{
    (void)tv;
    s_time_synced = true;

    if (net_service_state() == NET_STATE_CONNECTED) {
        set_state(NET_STATE_ONLINE, 0);
    }
    ESP_LOGI(TAG, "SNTP synchronized");
}

static void sntp_timeout_cb(void *arg)
{
    (void)arg;
    if (net_service_state() == NET_STATE_CONNECTED) {
        /* Some networks block NTP; HTTP still works, HTTPS may not. */
        ESP_LOGW(TAG, "SNTP timeout, continuing without time sync");
        set_state(NET_STATE_ONLINE, 0);
    }
}

static void start_sntp(void)
{
    static bool s_sntp_started;

    if (s_sntp_started) {
        return;
    }

    esp_sntp_setoperatingmode(ESP_SNTP_OPMODE_POLL);
    esp_sntp_setservername(0, "ntp.aliyun.com");
    esp_sntp_setservername(1, "pool.ntp.org");
    esp_sntp_set_time_sync_notification_cb(time_sync_cb);
    esp_sntp_init();
    s_sntp_started = true;
    ESP_LOGI(TAG, "SNTP started");
}

static void connect_sta(void)
{
    char ssid[33];
    char pass[65];

    if (!get_started() || get_provisioning()) {
        return;
    }

    copy_credentials(ssid, sizeof(ssid), pass, sizeof(pass));
    if (ssid[0] == '\0') {
        set_state(NET_STATE_IDLE, 0);
        return;
    }

    wifi_config_t cfg = {0};
    strncpy((char *)cfg.sta.ssid, ssid, sizeof(cfg.sta.ssid));
    strncpy((char *)cfg.sta.password, pass, sizeof(cfg.sta.password));
    cfg.sta.threshold.authmode =
        pass[0] != '\0' ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    if (pass[0] != '\0') {
        cfg.sta.pmf_cfg.capable = true;
        cfg.sta.pmf_cfg.required = false;
    }

    set_state(NET_STATE_CONNECTING, 0);

    esp_err_t err = esp_wifi_set_config(WIFI_IF_STA, &cfg);
    if (err == ESP_OK) {
        err = esp_wifi_connect();
        if (err == ESP_ERR_WIFI_CONN) {
            err = ESP_OK;
        }
    }
    if (err == ESP_OK) {
        esp_timer_stop(s_connect_timer);
        esp_timer_start_once(s_connect_timer,
                             (uint64_t)NET_CONNECT_TIMEOUT_MS * 1000ULL);
    } else {
        ESP_LOGW(TAG, "connect failed: %s", esp_err_to_name(err));
        set_state(NET_STATE_CONNECTING, err);
    }
}

static void connect_timer_cb(void *arg)
{
    (void)arg;
    if (!get_started() || get_provisioning()) {
        return;
    }
    if (net_service_state() == NET_STATE_CONNECTING) {
        ESP_LOGW(TAG, "connect timeout after %d ms", NET_CONNECT_TIMEOUT_MS);
        /* The disconnect event schedules a backoff reconnect. */
        esp_wifi_disconnect();
    }
}

static void schedule_reconnect(void)
{
    uint32_t delay;

    if (!get_started() || get_provisioning()) {
        return;
    }

    if (s_retry_delay_ms == 0) {
        delay = NET_RETRY_MIN_MS;
    } else {
        delay = s_retry_delay_ms * 2;
        if (delay > NET_RETRY_MAX_MS) {
            delay = NET_RETRY_MAX_MS;
        }
    }
    s_retry_delay_ms = delay;

    esp_timer_stop(s_reconnect_timer);
    esp_err_t err = esp_timer_start_once(s_reconnect_timer,
                                         (uint64_t)delay * 1000ULL);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "reconnect timer failed: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "reconnect in %u ms", (unsigned)delay);
    }
}

static void reconnect_timer_cb(void *arg)
{
    (void)arg;
    connect_sta();
}

static void wifi_event_handler(void *arg, esp_event_base_t base,
                               int32_t id, void *data)
{
    (void)arg;

    if (base != WIFI_EVENT) {
        return;
    }

    switch (id) {
    case WIFI_EVENT_STA_START:
        ESP_LOGI(TAG, "STA started");
        break;

    case WIFI_EVENT_STA_DISCONNECTED: {
        wifi_event_sta_disconnected_t *ev = data;
        int reason = ev != NULL ? ev->reason : 0;

        if (get_provisioning() || !get_started()) {
            break;
        }
        esp_timer_stop(s_connect_timer);
        esp_timer_stop(s_sntp_timer);
        ESP_LOGW(TAG, "STA disconnected, reason=%d", reason);
        set_state(NET_STATE_CONNECTING, reason);
        schedule_reconnect();
        break;
    }

    case WIFI_EVENT_AP_START:
        ESP_LOGI(TAG, "SoftAP started");
        break;

    case WIFI_EVENT_AP_STOP:
        ESP_LOGI(TAG, "SoftAP stopped");
        break;

    default:
        break;
    }
}

static void ip_event_handler(void *arg, esp_event_base_t base,
                             int32_t id, void *data)
{
    (void)arg;

    if (base != IP_EVENT) {
        return;
    }

    if (id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *ev = data;
        char ip[16] = {0};

        if (ev != NULL) {
            esp_ip4addr_ntoa(&ev->ip_info.ip, ip, sizeof(ip));
        }

        esp_timer_stop(s_connect_timer);

        taskENTER_CRITICAL(&s_lock);
        strncpy(s_ip, ip, sizeof(s_ip) - 1);
        s_ip[sizeof(s_ip) - 1] = '\0';
        s_retry_delay_ms = 0;
        taskEXIT_CRITICAL(&s_lock);

        ESP_LOGI(TAG, "got IP %s", s_ip);
        set_state(NET_STATE_CONNECTED, 0);
        start_sntp();
        if (net_service_time_synced()) {
            set_state(NET_STATE_ONLINE, 0);
        } else {
            esp_timer_stop(s_sntp_timer);
            esp_timer_start_once(s_sntp_timer,
                                 (uint64_t)NET_SNTP_TIMEOUT_MS * 1000ULL);
        }
    } else if (id == IP_EVENT_STA_LOST_IP) {
        esp_timer_stop(s_sntp_timer);
        taskENTER_CRITICAL(&s_lock);
        s_ip[0] = '\0';
        taskEXIT_CRITICAL(&s_lock);
        set_state(NET_STATE_CONNECTING, 0);
    }
}

esp_err_t net_service_init(void)
{
    if (s_ready) {
        return ESP_OK;
    }

    esp_err_t err = settings_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "settings init failed: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "esp_netif_init: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "event loop: %s", esp_err_to_name(err));
        return err;
    }

    s_sta_netif = esp_netif_create_default_wifi_sta();
    s_ap_netif = esp_netif_create_default_wifi_ap();
    if (s_sta_netif == NULL || s_ap_netif == NULL) {
        ESP_LOGE(TAG, "netif create failed");
        return ESP_ERR_NO_MEM;
    }

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_init: %s", esp_err_to_name(err));
        return err;
    }

    /* One source of truth: hcfg, not the Wi-Fi driver's nvs.net80211. */
    esp_wifi_set_storage(WIFI_STORAGE_RAM);

    esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                               wifi_event_handler, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                               ip_event_handler, NULL);
    esp_event_handler_register(IP_EVENT, IP_EVENT_STA_LOST_IP,
                               ip_event_handler, NULL);

    err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set mode: %s", esp_err_to_name(err));
        return err;
    }
    err = esp_wifi_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "wifi start: %s", esp_err_to_name(err));
        return err;
    }

    esp_timer_create_args_t timer_args = {
        .callback = reconnect_timer_cb,
        .name = "net_reconnect",
    };
    err = esp_timer_create(&timer_args, &s_reconnect_timer);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "reconnect timer: %s", esp_err_to_name(err));
        return err;
    }

    esp_timer_create_args_t connect_args = {
        .callback = connect_timer_cb,
        .name = "net_connect",
    };
    err = esp_timer_create(&connect_args, &s_connect_timer);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "connect timer: %s", esp_err_to_name(err));
        return err;
    }

    esp_timer_create_args_t sntp_args = {
        .callback = sntp_timeout_cb,
        .name = "net_sntp",
    };
    err = esp_timer_create(&sntp_args, &s_sntp_timer);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "sntp timer: %s", esp_err_to_name(err));
        return err;
    }

    load_credentials();
    s_ready = true;
    ESP_LOGI(TAG, "ready (ssid=%s)", s_ssid[0] != '\0' ? s_ssid : "<none>");
    return ESP_OK;
}

esp_err_t net_service_start(void)
{
    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if (get_started()) {
        return ESP_OK;
    }
    if (!have_credentials()) {
        set_state(NET_STATE_IDLE, 0);
        return ESP_ERR_NOT_FOUND;
    }

    taskENTER_CRITICAL(&s_lock);
    s_started = true;
    s_retry_delay_ms = 0;
    taskEXIT_CRITICAL(&s_lock);

    connect_sta();
    return ESP_OK;
}

esp_err_t net_service_stop(void)
{
    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }

    taskENTER_CRITICAL(&s_lock);
    s_started = false;
    s_ip[0] = '\0';
    taskEXIT_CRITICAL(&s_lock);

    esp_timer_stop(s_reconnect_timer);
    esp_timer_stop(s_connect_timer);
    esp_timer_stop(s_sntp_timer);
    if (take_provisioning()) {
        net_provision_stop();
    }
    esp_wifi_disconnect();
    set_state(NET_STATE_IDLE, 0);
    return ESP_OK;
}

net_state_t net_service_state(void)
{
    net_state_t v;
    taskENTER_CRITICAL(&s_lock);
    v = s_state;
    taskEXIT_CRITICAL(&s_lock);
    return v;
}

bool net_service_is_connected(void)
{
    net_state_t st = net_service_state();
    return st == NET_STATE_CONNECTED || st == NET_STATE_ONLINE;
}

bool net_service_online(void)
{
    return net_service_state() == NET_STATE_ONLINE;
}

bool net_service_time_synced(void)
{
    /* SNTP updates the system clock; before sync it is at the 1970 epoch. */
    return s_time_synced || time(NULL) > 1700000000;
}

const char *net_service_ip(void)
{
    return s_ip;
}

int net_service_last_error(void)
{
    int v;
    taskENTER_CRITICAL(&s_lock);
    v = s_last_err;
    taskEXIT_CRITICAL(&s_lock);
    return v;
}

esp_err_t net_service_set_credentials(const char *ssid, const char *pass)
{
    size_t ssid_len;
    size_t pass_len;

    if (ssid == NULL || pass == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    ssid_len = strlen(ssid);
    pass_len = strlen(pass);
    if (ssid_len == 0 || ssid_len > 32 || pass_len > 64 ||
        (pass_len > 0 && pass_len < 8)) {
        return ESP_ERR_INVALID_ARG;
    }

    esp_err_t err = settings_set_str(NET_KEY_SSID, ssid);
    if (err != ESP_OK) {
        return err;
    }
    err = settings_set_str(NET_KEY_PASS, pass);
    if (err != ESP_OK) {
        return err;
    }

    taskENTER_CRITICAL(&s_lock);
    strncpy(s_ssid, ssid, sizeof(s_ssid) - 1);
    s_ssid[sizeof(s_ssid) - 1] = '\0';
    strncpy(s_pass, pass, sizeof(s_pass) - 1);
    s_pass[sizeof(s_pass) - 1] = '\0';
    taskEXIT_CRITICAL(&s_lock);

    if (get_started() && !get_provisioning()) {
        esp_timer_stop(s_reconnect_timer);
        esp_timer_stop(s_connect_timer);
        esp_timer_stop(s_sntp_timer);
        taskENTER_CRITICAL(&s_lock);
        s_retry_delay_ms = 0;
        taskEXIT_CRITICAL(&s_lock);
        /* The disconnect event schedules a reconnect with the new config.
         * If we were not connected (disconnect returns an error), reconnect
         * immediately so a credential change never leaves us stuck. */
        if (esp_wifi_disconnect() != ESP_OK) {
            connect_sta();
        }
    }

    return ESP_OK;
}

esp_err_t net_service_clear_credentials(void)
{
    esp_err_t err = settings_set_str(NET_KEY_SSID, "");
    if (err == ESP_OK) {
        err = settings_set_str(NET_KEY_PASS, "");
    }

    taskENTER_CRITICAL(&s_lock);
    s_ssid[0] = '\0';
    s_pass[0] = '\0';
    s_started = false;
    s_ip[0] = '\0';
    taskEXIT_CRITICAL(&s_lock);

    esp_timer_stop(s_reconnect_timer);
    esp_timer_stop(s_connect_timer);
    esp_timer_stop(s_sntp_timer);
    if (s_ready) {
        esp_wifi_disconnect();
    }
    set_state(NET_STATE_IDLE, 0);
    return err;
}

esp_err_t net_service_provision_start(void)
{
    if (!s_ready) {
        return ESP_ERR_INVALID_STATE;
    }
    if (get_provisioning()) {
        return ESP_OK;
    }

    taskENTER_CRITICAL(&s_lock);
    s_provisioning = true;
    s_started = false;
    taskEXIT_CRITICAL(&s_lock);

    esp_timer_stop(s_reconnect_timer);
    esp_timer_stop(s_connect_timer);
    esp_timer_stop(s_sntp_timer);
    esp_wifi_disconnect();
    set_state(NET_STATE_PROVISIONING, 0);

    esp_err_t err = net_provision_start();
    if (err != ESP_OK) {
        taskENTER_CRITICAL(&s_lock);
        s_provisioning = false;
        taskEXIT_CRITICAL(&s_lock);
        set_state(NET_STATE_ERROR, err);

        /* Try to return to normal STA operation. */
        esp_wifi_set_mode(WIFI_MODE_STA);
        if (have_credentials()) {
            taskENTER_CRITICAL(&s_lock);
            s_started = true;
            s_retry_delay_ms = 0;
            taskEXIT_CRITICAL(&s_lock);
            connect_sta();
        }
    }
    return err;
}

esp_err_t net_service_provision_stop(void)
{
    if (!take_provisioning()) {
        return ESP_OK;
    }

    esp_err_t err = net_provision_stop();

    if (have_credentials()) {
        taskENTER_CRITICAL(&s_lock);
        s_started = true;
        s_retry_delay_ms = 0;
        taskEXIT_CRITICAL(&s_lock);
        connect_sta();
    } else {
        set_state(NET_STATE_IDLE, 0);
    }
    return err;
}

bool net_service_provisioning(void)
{
    return get_provisioning();
}

void net_service_on_provision_done(void)
{
    if (!take_provisioning()) {
        return;
    }

    net_provision_stop();

    if (have_credentials()) {
        taskENTER_CRITICAL(&s_lock);
        s_started = true;
        s_retry_delay_ms = 0;
        taskEXIT_CRITICAL(&s_lock);
        connect_sta();
    } else {
        set_state(NET_STATE_IDLE, 0);
    }
}

void net_service_on_provision_timeout(void)
{
    if (!take_provisioning()) {
        return;
    }

    net_provision_stop();
    set_state(NET_STATE_IDLE, ESP_ERR_TIMEOUT);
}
