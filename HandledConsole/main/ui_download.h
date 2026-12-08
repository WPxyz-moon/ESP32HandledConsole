#pragma once

#include <stdbool.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Game download page (docs/09 §13.3).
 *
 * This file owns the UI only. The actual downloader is a separate service
 * that implements the two backend hooks below (weak symbols defined here)
 * and reports progress through ui_download_report()/ui_download_finished().
 * Both report functions must be called from the LVGL task context.
 */
void ui_download_show(void);

void ui_download_report(int percent, const char *msg);
void ui_download_finished(esp_err_t err);

/* ---- backend hooks (strong definitions override the weak defaults) ---- */
esp_err_t ui_download_backend_start(const char *url);
void ui_download_backend_cancel(void);

#ifdef __cplusplus
}
#endif