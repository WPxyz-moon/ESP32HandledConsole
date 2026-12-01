#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "bsp_input.h"

#ifdef __cplusplus
extern "C" {
#endif

/* NES controller bits. */
#define NES_BTN_A      0x01
#define NES_BTN_B      0x02
#define NES_BTN_SELECT 0x04
#define NES_BTN_START  0x08
#define NES_BTN_UP     0x10
#define NES_BTN_DOWN   0x20
#define NES_BTN_LEFT   0x40
#define NES_BTN_RIGHT  0x80

void game_input_init(void);
void game_input_update(void);

bool game_input_held(bsp_key_id_t id);
bool game_input_take_edge(bsp_key_id_t id);

uint8_t game_input_nes_buttons(void);

/* One-shot events, cleared when consumed. */
bool game_input_take_start_long(void);
bool game_input_take_exit_combo(void);

#ifdef __cplusplus
}
#endif
