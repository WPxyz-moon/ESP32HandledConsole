#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* Network settings: Wi-Fi status, SoftAP provisioning, reconnect, clear,
 * and the AI TLS verification switch (docs/09 §13.1 / §13.2). */
void ui_wifi_show(void);

#ifdef __cplusplus
}
#endif