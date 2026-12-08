#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Shared network service (framework layer).
 *
 * Owns Wi-Fi STA lifecycle, credentials in the shared hcfg namespace,
 * SoftAP provisioning, SNTP and EVT_NET notifications. Firmware code calls
 * this header only; it must not include esp_wifi.h / esp_netif.h itself.
 *
 * NVS and settings must be initialized before net_service_init():
 *   bsp_storage_nvs_init();
 *   settings_init();
 */

typedef enum {
    NET_STATE_IDLE = 0,     /* not started, or no credentials */
    NET_STATE_CONNECTING,   /* STA connecting / retrying */
    NET_STATE_CONNECTED,    /* got IP, SNTP may still be running */
    NET_STATE_ONLINE,       /* got IP and network is usable */
    NET_STATE_PROVISIONING, /* SoftAP provisioning active */
    NET_STATE_ERROR,
} net_state_t;

/* NVS keys owned by this service. */
#define NET_KEY_SSID "net.ssid"
#define NET_KEY_PASS "net.pass"

esp_err_t net_service_init(void);
esp_err_t net_service_start(void);
esp_err_t net_service_stop(void);

net_state_t net_service_state(void);
bool net_service_is_connected(void);
bool net_service_online(void);
bool net_service_time_synced(void);
const char *net_service_ip(void);
int net_service_last_error(void);

/* Persist credentials, then reconnect if the service is already running.
 * ssid: 1..32 bytes; pass: empty (open) or 8..64 bytes. */
esp_err_t net_service_set_credentials(const char *ssid, const char *pass);
esp_err_t net_service_clear_credentials(void);

/* SoftAP provisioning. Starts AP "ESP32-Handheld-XXXX" and an HTTP server
 * at http://192.168.4.1. Completion is reported by net_service_state()
 * transitioning to CONNECTING, and by EVT_NET. Times out after 5 minutes. */
esp_err_t net_service_provision_start(void);
esp_err_t net_service_provision_stop(void);
bool net_service_provisioning(void);

#ifdef __cplusplus
}
#endif
