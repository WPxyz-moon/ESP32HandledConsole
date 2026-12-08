#include "net_internal.h"
#include "net_service.h"

#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include <stdio.h>
#include <string.h>

#define TAG "net_provision"

#define PROVISION_HTTP_PORT  80
#define PROVISION_TIMEOUT_US (5ULL * 60ULL * 1000ULL * 1000ULL)

static httpd_handle_t s_server;
static esp_timer_handle_t s_timeout_timer;
static char s_ap_ssid[33];

static const char s_page[] =
    "<!doctype html><html><head><meta charset=\"utf-8\">"
    "<meta name=\"viewport\" content=\"width=device-width,initial-scale=1\">"
    "<title>ESP32 Handheld Wi-Fi</title>"
    "<style>"
    "body{font-family:system-ui,sans-serif;margin:24px;background:#111;color:#eee}"
    "h1{font-size:20px}label{display:block;margin-top:16px;color:#aaa}"
    "input{width:100%;box-sizing:border-box;padding:10px;margin-top:6px;"
    "border:1px solid #444;border-radius:8px;background:#1c1c1c;color:#fff}"
    "button{width:100%;margin-top:24px;padding:12px;border:0;border-radius:8px;"
    "background:#2f81f7;color:#fff;font-size:16px}"
    "p{color:#888;font-size:13px;line-height:1.6}"
    "</style></head><body>"
    "<h1>ESP32 掌机配网</h1>"
    "<p>输入要连接的 2.4GHz Wi-Fi。保存后设备会关闭热点并尝试连接。</p>"
    "<form method=\"POST\" action=\"/save\">"
    "<label>Wi-Fi 名称 (SSID)</label>"
    "<input name=\"ssid\" maxlength=\"32\" required autocomplete=\"off\">"
    "<label>密码（开放网络留空）</label>"
    "<input name=\"pass\" type=\"password\" maxlength=\"64\">"
    "<button type=\"submit\">保存并连接</button>"
    "</form>"
    "<p>若页面打不开，请确认手机仍连接着 ESP32-Handheld-XXXX 热点，"
    "然后访问 http://192.168.4.1 。</p>"
    "</body></html>";

static void provision_finish_task(void *arg)
{
    (void)arg;
    /* Give the HTTP response time to flush before stopping the server. */
    vTaskDelay(pdMS_TO_TICKS(300));
    net_service_on_provision_done();
    vTaskDelete(NULL);
}

static void provision_timeout_task(void *arg)
{
    (void)arg;
    ESP_LOGW(TAG, "provisioning timed out");
    net_service_on_provision_timeout();
    vTaskDelete(NULL);
}

static void timeout_timer_cb(void *arg)
{
    (void)arg;
    if (xTaskCreate(provision_timeout_task, "prov_timeout", 4096, NULL, 5,
                    NULL) != pdPASS) {
        ESP_LOGE(TAG, "timeout task create failed");
    }
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

static void url_decode(const char *src, char *dst, size_t cap)
{
    size_t out = 0;

    for (size_t i = 0; src[i] != '\0' && out + 1 < cap; ++i) {
        char c = src[i];
        if (c == '+') {
            c = ' ';
        } else if (c == '%' && src[i + 1] != '\0' && src[i + 2] != '\0') {
            int hi = hex_value(src[i + 1]);
            int lo = hex_value(src[i + 2]);
            if (hi >= 0 && lo >= 0) {
                c = (char)((hi << 4) | lo);
                i += 2;
            }
        }
        dst[out++] = c;
    }
    dst[out] = '\0';
}

static int form_get(const char *body, const char *key, char *out, size_t cap)
{
    size_t key_len = strlen(key);
    const char *p = body;

    while (p != NULL && *p != '\0') {
        const char *amp = strchr(p, '&');
        size_t pair_len = amp != NULL ? (size_t)(amp - p) : strlen(p);
        const char *eq = memchr(p, '=', pair_len);

        if (eq != NULL) {
            size_t name_len = (size_t)(eq - p);
            if (name_len == key_len && strncmp(p, key, key_len) == 0) {
                char raw[96];
                size_t value_len = pair_len - name_len - 1;
                if (value_len >= sizeof(raw)) {
                    value_len = sizeof(raw) - 1;
                }
                memcpy(raw, eq + 1, value_len);
                raw[value_len] = '\0';
                url_decode(raw, out, cap);
                return 0;
            }
        }
        p = amp != NULL ? amp + 1 : NULL;
    }
    return -1;
}

static esp_err_t root_handler(httpd_req_t *req)
{
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, s_page, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t save_handler(httpd_req_t *req)
{
    char body[192];
    char ssid[33];
    char pass[65];
    size_t total = req->content_len;
    size_t got = 0;

    if (total == 0 || total >= sizeof(body)) {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST,
                                   "invalid body length");
    }

    while (got < total) {
        int r = httpd_req_recv(req, body + got, total - got);
        if (r == HTTPD_SOCK_ERR_TIMEOUT) {
            continue;
        }
        if (r <= 0) {
            return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST,
                                       "receive failed");
        }
        got += (size_t)r;
    }
    body[got] = '\0';

    if (form_get(body, "ssid", ssid, sizeof(ssid)) != 0 ||
        ssid[0] == '\0') {
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST,
                                   "ssid is required");
    }
    if (form_get(body, "pass", pass, sizeof(pass)) != 0) {
        pass[0] = '\0';
    }

    esp_err_t err = net_service_set_credentials(ssid, pass);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "credentials rejected: %s", esp_err_to_name(err));
        return httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST,
                                   "invalid ssid or password");
    }

    if (s_timeout_timer != NULL) {
        esp_timer_stop(s_timeout_timer);
    }

    const char *ok =
        "<!doctype html><meta charset=\"utf-8\">"
        "<body style=\"font-family:sans-serif;background:#111;color:#eee;"
        "margin:24px\"><h2>已保存，正在连接…</h2>"
        "<p>可以关闭这个页面，回到掌机屏幕查看网络状态。</p></body>";
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    httpd_resp_send(req, ok, HTTPD_RESP_USE_STRLEN);

    if (xTaskCreate(provision_finish_task, "prov_done", 4096, NULL, 5,
                    NULL) != pdPASS) {
        ESP_LOGE(TAG, "finish task create failed");
    }
    return ESP_OK;
}

static const httpd_uri_t s_uri_root = {
    .uri = "/",
    .method = HTTP_GET,
    .handler = root_handler,
    .user_ctx = NULL,
};

static const httpd_uri_t s_uri_save = {
    .uri = "/save",
    .method = HTTP_POST,
    .handler = save_handler,
    .user_ctx = NULL,
};

esp_err_t net_provision_start(void)
{
    if (s_server != NULL) {
        return ESP_OK;
    }

    uint8_t mac[6] = {0};
    esp_read_mac(mac, ESP_MAC_WIFI_SOFTAP);
    snprintf(s_ap_ssid, sizeof(s_ap_ssid), "ESP32-Handheld-%02X%02X",
             mac[4], mac[5]);

    wifi_config_t ap = {0};
    strncpy((char *)ap.ap.ssid, s_ap_ssid, sizeof(ap.ap.ssid));
    ap.ap.ssid_len = (uint8_t)strlen(s_ap_ssid);
    ap.ap.channel = 1;
    ap.ap.max_connection = 4;
    ap.ap.authmode = WIFI_AUTH_OPEN;
    ap.ap.password[0] = '\0';

    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_AP);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set AP mode: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_wifi_set_config(WIFI_IF_AP, &ap);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "set AP config: %s", esp_err_to_name(err));
        return err;
    }

    err = esp_wifi_start();
    if (err != ESP_OK && err != ESP_ERR_WIFI_STATE) {
        ESP_LOGE(TAG, "start AP: %s", esp_err_to_name(err));
        return err;
    }

    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = PROVISION_HTTP_PORT;
    config.max_uri_handlers = 4;
    config.lru_purge_enable = true;

    err = httpd_start(&s_server, &config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "httpd start: %s", esp_err_to_name(err));
        s_server = NULL;
        return err;
    }

    httpd_register_uri_handler(s_server, &s_uri_root);
    httpd_register_uri_handler(s_server, &s_uri_save);

    esp_timer_create_args_t args = {
        .callback = timeout_timer_cb,
        .name = "prov_timeout",
    };
    if (esp_timer_create(&args, &s_timeout_timer) == ESP_OK) {
        esp_timer_start_once(s_timeout_timer, PROVISION_TIMEOUT_US);
    } else {
        s_timeout_timer = NULL;
        ESP_LOGW(TAG, "timeout timer create failed");
    }

    ESP_LOGI(TAG, "SoftAP '%s' ready, open http://192.168.4.1", s_ap_ssid);
    return ESP_OK;
}

esp_err_t net_provision_stop(void)
{
    if (s_timeout_timer != NULL) {
        esp_timer_stop(s_timeout_timer);
        esp_timer_delete(s_timeout_timer);
        s_timeout_timer = NULL;
    }

    if (s_server != NULL) {
        httpd_stop(s_server);
        s_server = NULL;
    }

    esp_err_t err = esp_wifi_set_mode(WIFI_MODE_STA);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "set STA mode: %s", esp_err_to_name(err));
    }
    ESP_LOGI(TAG, "provisioning stopped");
    return err;
}

bool net_provision_active(void)
{
    return s_server != NULL;
}
