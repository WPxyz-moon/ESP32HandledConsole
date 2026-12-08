#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Implemented by net_provision.c. */
esp_err_t net_provision_start(void);
esp_err_t net_provision_stop(void);
bool net_provision_active(void);

/* Called from provisioning completion/timeout paths, implemented by
 * net_service.c. */
void net_service_on_provision_done(void);
void net_service_on_provision_timeout(void);

#ifdef __cplusplus
}
#endif
