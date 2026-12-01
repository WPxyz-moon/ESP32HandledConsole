#pragma once

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    ROM_BROWSER_SELECTED = 0,
    ROM_BROWSER_EXIT,
    ROM_BROWSER_ERROR,
} rom_browser_result_t;

rom_browser_result_t rom_browser_run(char *selected_path, size_t path_len);

#ifdef __cplusplus
}
#endif
